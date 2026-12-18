import Foundation
import UIKit
import Photos
import Combine

enum AutoSyncScope: String, CaseIterable, Identifiable {
    case allNew = "全部新拍照片"
    case filmOnly = "仅已冲洗胶卷"
    case cameraOnly = "仅相机直出 JPG"
    var id: String { rawValue }
}

/// Manages camera connection, true iOS Background URLSession silent transfers,
/// local Leica Gallery storage, Apple Photos auto-import, and Leica Looks installation.
@MainActor
final class BackgroundSyncManager: NSObject, ObservableObject {
    static let shared = BackgroundSyncManager()
    static let bgSessionID = "com.bitandgrain.leicafotos.bgtransfer"

    // MARK: - Published State
    @Published var cameraHost: String {
        didSet {
            UserDefaults.standard.set(cameraHost, forKey: "cameraHost")
            client.baseURLString = cameraHost
        }
    }
    @Published var isConnected: Bool = false
    @Published var isConnecting: Bool = false
    @Published var manualDisconnect: Bool = false
    @Published var cameraInfo: CameraInfo = CameraInfo()
    @Published var cameraPhotos: [CameraPhoto] = []
    @Published var cameraTotalCount: Int = 0
    @Published var hasMoreCameraPhotos: Bool = false
    @Published var isLoadingMorePhotos: Bool = false
    @Published var cameraRolls: [FilmRollSummary] = []
    @Published var cameraLooks: [CameraLookSlot] = []
    @Published var localPhotos: [LocalPhoto] = []

    // Silent Auto-Download Settings
    @Published var autoSilentDownload: Bool {
        didSet { UserDefaults.standard.set(autoSilentDownload, forKey: "autoSilentDownload") }
    }
    @Published var autoSaveToApplePhotos: Bool {
        didSet { UserDefaults.standard.set(autoSaveToApplePhotos, forKey: "autoSaveToApplePhotos") }
    }
    @Published var syncScope: AutoSyncScope {
        didSet { UserDefaults.standard.set(syncScope.rawValue, forKey: "syncScope") }
    }

    // Live Transfer Queue Progress (mirrors Leica FOTOS "Downloading 8 of 24")
    @Published var isTransferring: Bool = false
    @Published var transferDoneCount: Int = 0
    @Published var transferTotalCount: Int = 0
    @Published var currentTransferFile: String = ""
    @Published var statusToast: String? = nil

    let client: LeicaCameraClient
    private var bgSession: URLSession!
    private var bgCompletionHandler: (() -> Void)?
    private var pollTimer: Timer?
    private var activeTaskMap: [Int: CameraPhoto] = [:]
    private var knownRemoteIDs: Set<String> = []
    private var lastKnownLatestID: String?
    private var bgTaskID: UIBackgroundTaskIdentifier = .invalid
    private var isInitializedPoll = false
    private var isPolling = false
    private var hadDisconnect = false
    private var nextCameraOffset: Int = 0

    static let autoConnectInterval: TimeInterval = 5.0
    static let pageSize: Int = 240

    var connectionStatusText: String {
        if isConnected { return "已连接" }
        if manualDisconnect { return "已手动断开" }
        if isConnecting { return "正在连接..." }
        return "未连接 · 每5秒自动重试"
    }

    private let galleryDir: URL
    private let indexFile: URL

    override init() {
        let host = UserDefaults.standard.string(forKey: "cameraHost") ?? "http://192.168.0.1"
        self.cameraHost = host
        self.autoSilentDownload = UserDefaults.standard.object(forKey: "autoSilentDownload") as? Bool ?? true
        self.autoSaveToApplePhotos = UserDefaults.standard.object(forKey: "autoSaveToApplePhotos") as? Bool ?? true
        let rawScope = UserDefaults.standard.string(forKey: "syncScope") ?? AutoSyncScope.allNew.rawValue
        self.syncScope = AutoSyncScope(rawValue: rawScope) ?? .allNew
        self.client = LeicaCameraClient(baseURLString: host)

        let docs = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
        self.galleryDir = docs.appendingPathComponent("LeicaGallery", isDirectory: true)
        self.indexFile = docs.appendingPathComponent("gallery_index.json")
        try? FileManager.default.createDirectory(at: galleryDir, withIntermediateDirectories: true)

        super.init()

        let cfg = URLSessionConfiguration.background(withIdentifier: Self.bgSessionID)
        cfg.isDiscretionary = false
        cfg.sessionSendsLaunchEvents = true
        cfg.allowsExpensiveNetworkAccess = true
        cfg.timeoutIntervalForRequest = 15
        cfg.timeoutIntervalForResource = 300
        self.bgSession = URLSession(configuration: cfg, delegate: self, delegateQueue: nil)

        loadLocalIndex()
        seedBuiltInSamplesIfEmpty()
        startLivePolling()
    }

    func setBackgroundCompletionHandler(_ handler: @escaping () -> Void) {
        self.bgCompletionHandler = handler
    }

    // MARK: - Local Gallery Persistence
    func localFileURL(for photo: LocalPhoto) -> URL {
        galleryDir.appendingPathComponent(photo.localFilename)
    }

    func hasLocalFile(for photo: LocalPhoto) -> Bool {
        guard !photo.localFilename.isEmpty else { return false }
        return FileManager.default.fileExists(atPath: localFileURL(for: photo).path)
    }

    /// Unified gallery list (local synced copies + all live camera SD photos, deduplicated by id)
    var allDisplayPhotos: [LocalPhoto] {
        var seen = Set<String>()
        var result: [LocalPhoto] = []
        for p in localPhotos {
            if seen.insert(p.id).inserted {
                result.append(p)
            }
        }
        for cp in cameraPhotos {
            if seen.insert(cp.id).inserted {
                result.append(LocalPhoto(
                    id: cp.id,
                    name: cp.name,
                    localFilename: "",
                    size: cp.size,
                    roll: cp.roll,
                    film: cp.film,
                    date: cp.date,
                    lens: cp.lens,
                    rawRemotePath: cp.raw,
                    savedToApplePhotos: false,
                    isFavorite: false,
                    downloadedAt: Date.distantPast,
                    exif: nil
                ))
            }
        }
        return result
    }

    func isDownloaded(_ photoID: String) -> Bool {
        localPhotos.contains(where: { $0.id == photoID && !$0.localFilename.isEmpty })
    }

    private func loadLocalIndex() {
        guard let data = try? Data(contentsOf: indexFile),
              let items = try? JSONDecoder().decode([LocalPhoto].self, from: data) else { return }
        localPhotos = items.filter { FileManager.default.fileExists(atPath: localFileURL(for: $0).path) }
    }

    private func saveLocalIndex() {
        if let data = try? JSONEncoder().encode(localPhotos) {
            try? data.write(to: indexFile, options: .atomic)
        }
    }

    /// Ensures the Look preview studio & Gallery have crisp visual sample photos even before the first Wi-Fi connection.
    private func seedBuiltInSamplesIfEmpty() {
        if !localPhotos.isEmpty { return }
        let samples: [(String, String, String, String, String, String, Int, [UIColor])] = [
            ("DEMO/M11_0001.JPG", "M11_0001.JPG", "Leica Brass", "Summilux-M 28mm f/1.4", "1/500s", "31.2304 N, 121.4737 E", 0,
             [UIColor(red: 0.14, green: 0.22, blue: 0.34, alpha: 1), UIColor(red: 0.85, green: 0.56, blue: 0.28, alpha: 1), UIColor(red: 0.12, green: 0.10, blue: 0.09, alpha: 1)]),
            ("DEMO/M11_0002.JPG", "M11_0002.JPG", "Kodak Gold 200", "TTArtisan-M 35mm f/1.4", "1/250s", "31.1326 N, 121.4404 E", 18,
             [UIColor(red: 0.72, green: 0.76, blue: 0.78, alpha: 1), UIColor(red: 0.55, green: 0.30, blue: 0.20, alpha: 1), UIColor(red: 0.14, green: 0.18, blue: 0.14, alpha: 1)]),
            ("DEMO/M11_0003.JPG", "M11_0003.JPG", "CineStill 800T", "Noctilux-M 50mm f/1.2", "1/60s", "35.6762 N, 139.6503 E", 33,
             [UIColor(red: 0.05, green: 0.09, blue: 0.16, alpha: 1), UIColor(red: 0.88, green: 0.20, blue: 0.14, alpha: 1), UIColor(red: 0.03, green: 0.05, blue: 0.08, alpha: 1)])
        ]
        for (id, name, film, lens, ss, gps, roll, cols) in samples {
            let fn = "sample_\(name)"
            let url = galleryDir.appendingPathComponent(fn)
            if !FileManager.default.fileExists(atPath: url.path) {
                let renderer = UIGraphicsImageRenderer(size: CGSize(width: 900, height: 600))
                let img = renderer.image { ctx in
                    let cg = ctx.cgContext
                    let cs = CGColorSpaceCreateDeviceRGB()
                    let grad = CGGradient(colorsSpace: cs, colors: cols.map { $0.cgColor } as CFArray, locations: [0.0, 0.55, 1.0])!
                    cg.drawLinearGradient(grad, start: CGPoint(x: 0, y: 0), end: CGPoint(x: 900, y: 600), options: [])
                    // Minimal architectural silhouette for crisp Look comparison
                    UIColor.black.withAlphaComponent(0.32).setFill()
                    cg.fill(CGRect(x: 0, y: 390, width: 900, height: 210))
                    UIColor.white.withAlphaComponent(0.85).setFill()
                    cg.fillEllipse(in: CGRect(x: 610, y: 120, width: 110, height: 110))
                }
                if let jpg = img.jpegData(compressionQuality: 0.90) {
                    try? jpg.write(to: url)
                }
            }
            let sz = (try? FileManager.default.attributesOfItem(atPath: url.path)[.size] as? Int) ?? 48_000
            let ex = PhotoEXIF(shutter: ss, aperture: "f/1.4", iso: "400", focal: "35mm", lens: lens, date: "2026:12:17 18:30:00", gps: gps)
            localPhotos.append(LocalPhoto(id: id, name: name, localFilename: fn, size: sz, roll: roll, film: film, date: "2026-12-17 18:30", lens: lens, rawRemotePath: nil, savedToApplePhotos: false, isFavorite: false, downloadedAt: Date(), exif: ex))
        }
        saveLocalIndex()
    }

    // MARK: - Live Polling & Auto-Reconnect Every 5 Seconds
    func startLivePolling() {
        pollTimer?.invalidate()
        let timer = Timer(timeInterval: Self.autoConnectInterval, repeats: true) { [weak self] _ in
            Task { @MainActor in
                await self?.pollCameraTick()
            }
        }
        RunLoop.main.add(timer, forMode: .common)
        pollTimer = timer
        Task { await pollCameraTick() }
    }

    /// Called whenever the iOS app opens or returns to foreground: immediately attempts to connect
    /// and ensures the 5-second auto-reconnect timer is active.
    func handleAppBecameActive() {
        manualDisconnect = false
        if pollTimer == nil || !(pollTimer?.isValid ?? false) {
            startLivePolling()
        } else {
            Task { await pollCameraTick() }
        }
    }

    func disconnectManually() {
        cancelAllTransfers()
        manualDisconnect = true
        isConnected = false
        isConnecting = false
        showToast("已断开相机连接")
    }

    func connectManually() {
        manualDisconnect = false
        Task { await refreshAll(manual: true) }
    }

    func refreshAll(manual: Bool = true) async {
        if manual { manualDisconnect = false }
        if isPolling && !manual { return }
        isPolling = true
        isConnecting = !isConnected
        defer {
            isPolling = false
            isConnecting = false
        }
        do {
            async let infoReq = client.fetchInfo()
            async let photosReq = client.fetchPhotos(offset: 0, limit: Self.pageSize)
            async let looksReq = client.fetchCameraLooks()

            let (info, photosResp, looks) = try await (infoReq, photosReq, looksReq)
            let wasOffline = !isConnected
            self.cameraInfo = info
            self.cameraPhotos = photosResp.photos
            self.cameraTotalCount = photosResp.total ?? photosResp.photos.count
            self.hasMoreCameraPhotos = photosResp.has_more ?? false
            self.nextCameraOffset = photosResp.next_offset ?? photosResp.photos.count
            self.cameraRolls = photosResp.rolls
            self.cameraLooks = looks
            self.isConnected = true

            // Once real camera photos load, remove built-in DEMO placeholder entries
            if !photosResp.photos.isEmpty && localPhotos.contains(where: { $0.id.hasPrefix("DEMO/") }) {
                let demos = localPhotos.filter { $0.id.hasPrefix("DEMO/") }
                for d in demos { try? FileManager.default.removeItem(at: localFileURL(for: d)) }
                localPhotos.removeAll { $0.id.hasPrefix("DEMO/") }
                saveLocalIndex()
            }

            // Record baseline IDs on first connect so silent download only grabs newly captured shots
            if !isInitializedPoll {
                isInitializedPoll = true
                knownRemoteIDs = Set(photosResp.photos.map { $0.id })
                lastKnownLatestID = photosResp.photos.first?.id
            } else {
                checkAndEnqueueNewShots(photosResp.photos)
            }
            if manual {
                showToast("已同步相机 · 共 \(self.cameraTotalCount) 张照片")
            } else if wasOffline && hadDisconnect {
                showToast("已自动连接 LEICA M11 · 共 \(self.cameraTotalCount) 张")
            }
            hadDisconnect = false
        } catch {
            self.isConnected = false
            self.hadDisconnect = true
            if manual {
                showToast("未连接到相机热点 NX2000-ESP32")
            }
        }
    }

    private func pollCameraTick() async {
        guard !manualDisconnect, !isPolling else { return }
        if !isConnected || !isInitializedPoll {
            await refreshAll(manual: false)
            return
        }
        isPolling = true
        defer { isPolling = false }
        do {
            let info = try await client.fetchInfo()
            self.cameraInfo = info
            self.isConnected = true

            // Ultra-lightweight incremental check: only fetches shots newer than lastKnownLatestID
            let inc = try await client.fetchPhotos(since: lastKnownLatestID)
            if let tot = inc.total, tot > 0 {
                cameraTotalCount = max(tot, cameraPhotos.count)
            }
            if !inc.photos.isEmpty {
                // Prepend newly captured shots to live SD listing and advance nextCameraOffset
                let existingSet = Set(cameraPhotos.map { $0.id })
                let brandNew = inc.photos.filter { !existingSet.contains($0.id) }
                if !brandNew.isEmpty {
                    cameraPhotos.insert(contentsOf: brandNew, at: 0)
                    nextCameraOffset += brandNew.count
                    cameraTotalCount = max(cameraTotalCount, cameraPhotos.count)
                    if !inc.rolls.isEmpty { cameraRolls = inc.rolls }
                    lastKnownLatestID = cameraPhotos.first?.id
                    checkAndEnqueueNewShots(brandNew)
                }
            }
        } catch {
            self.isConnected = false
            self.hadDisconnect = true
        }
    }

    /// Loads the next page of camera photos seamlessly as the user scrolls down (supports unlimited SD capacity).
    func loadMoreCameraPhotos() async {
        guard isConnected, hasMoreCameraPhotos, !isLoadingMorePhotos else { return }
        isLoadingMorePhotos = true
        defer { isLoadingMorePhotos = false }
        do {
            let page = try await client.fetchPhotos(offset: nextCameraOffset, limit: Self.pageSize)
            if let tot = page.total { cameraTotalCount = max(tot, cameraPhotos.count) }
            let existing = Set(cameraPhotos.map { $0.id })
            let fresh = page.photos.filter { !existing.contains($0.id) }
            if !fresh.isEmpty {
                cameraPhotos.append(contentsOf: fresh)
                for p in fresh { knownRemoteIDs.insert(p.id) }
            }
            nextCameraOffset = page.next_offset ?? (nextCameraOffset + page.photos.count)
            hasMoreCameraPhotos = (page.has_more ?? false) && !page.photos.isEmpty
        } catch {
            // Silently ignore transient error; next scroll will retry
        }
    }

    private func checkAndEnqueueNewShots(_ candidates: [CameraPhoto]) {
        guard autoSilentDownload else { return }
        var toDownload: [CameraPhoto] = []
        for p in candidates {
            if knownRemoteIDs.contains(p.id) || isDownloaded(p.id) { continue }
            knownRemoteIDs.insert(p.id)
            switch syncScope {
            case .allNew: toDownload.append(p)
            case .filmOnly: if p.isFilmPrint { toDownload.append(p) }
            case .cameraOnly: if !p.isFilmPrint { toDownload.append(p) }
            }
        }
        if !toDownload.isEmpty {
            enqueueBackgroundDownloads(toDownload)
        }
    }

    // MARK: - Enqueue True Background URLSession Downloads
    func enqueueBackgroundDownloads(_ photos: [CameraPhoto]) {
        guard !photos.isEmpty else { return }
        beginBackgroundAssertion()
        if !isTransferring {
            transferDoneCount = 0
            transferTotalCount = 0
            isTransferring = true
        }
        for photo in photos {
            guard let url = client.fullFileURL(for: photo.id, download: false) else { continue }
            let task = bgSession.downloadTask(with: url)
            task.taskDescription = photo.id
            activeTaskMap[task.taskIdentifier] = photo
            transferTotalCount += 1
            currentTransferFile = photo.name
            task.resume()
        }
    }

    func downloadRawFile(for photo: CameraPhoto) async {
        guard let rawPath = photo.raw, let url = client.fullFileURL(for: rawPath, download: true) else { return }
        showToast("正在下载 RAW (\(photo.name.replacingOccurrences(of: ".JPG", with: ".SRW")))...")
        do {
            let (tempURL, _) = try await URLSession.shared.download(from: url)
            let dstName = rawPath.replacingOccurrences(of: "/", with: "_")
            let dst = galleryDir.appendingPathComponent(dstName)
            try? FileManager.default.removeItem(at: dst)
            try FileManager.default.moveItem(at: tempURL, to: dst)
            showToast("RAW 已保存到本地文稿：\(dstName)")
        } catch {
            showToast("RAW 下载失败")
        }
    }

    func cancelAllTransfers() {
        bgSession.getAllTasks { [weak self] tasks in
            tasks.forEach { $0.cancel() }
            Task { @MainActor in
                self?.activeTaskMap.removeAll()
                self?.isTransferring = false
                self?.transferDoneCount = 0
                self?.transferTotalCount = 0
                self?.currentTransferFile = ""
                self?.endBackgroundAssertion()
            }
        }
    }

    private func beginBackgroundAssertion() {
        if bgTaskID == .invalid {
            bgTaskID = UIApplication.shared.beginBackgroundTask(withName: "LeicaFOTOSBackgroundSync") { [weak self] in
                self?.endBackgroundAssertion()
            }
        }
    }

    private func endBackgroundAssertion() {
        if bgTaskID != .invalid {
            UIApplication.shared.endBackgroundTask(bgTaskID)
            bgTaskID = .invalid
        }
    }

    // MARK: - Save Directly to iPhone Photos ("Leica M11-P" Album)
    func saveDataToApplePhotos(_ jpegData: Data, completion: ((Bool) -> Void)? = nil) {
        PHPhotoLibrary.requestAuthorization(for: .addOnly) { status in
            guard status == .authorized || status == .limited else {
                DispatchQueue.main.async { completion?(false) }
                return
            }
            PHPhotoLibrary.shared().performChanges({
                let req = PHAssetCreationRequest.forAsset()
                req.addResource(with: .photo, data: jpegData, options: nil)
            }) { ok, _ in
                DispatchQueue.main.async { completion?(ok) }
            }
        }
    }

    func toggleFavorite(_ localID: String) {
        if let idx = localPhotos.firstIndex(where: { $0.id == localID }) {
            localPhotos[idx].isFavorite.toggle()
            saveLocalIndex()
        }
    }

    func deleteLocalPhoto(_ localID: String) {
        if let idx = localPhotos.firstIndex(where: { $0.id == localID }) {
            let item = localPhotos.remove(at: idx)
            try? FileManager.default.removeItem(at: localFileURL(for: item))
            saveLocalIndex()
        }
    }

    func saveEditedCopy(original: LocalPhoto, jpegData: Data, lookName: String?) {
        let ts = Int(Date().timeIntervalSince1970)
        let fn = "EDIT_\(ts)_\(original.name)"
        let dst = galleryDir.appendingPathComponent(fn)
        try? jpegData.write(to: dst, options: .atomic)
        let edited = LocalPhoto(
            id: "LOCAL/\(fn)",
            name: original.name,
            localFilename: fn,
            size: jpegData.count,
            roll: original.roll,
            film: lookName ?? original.film,
            date: original.date,
            lens: original.lens,
            rawRemotePath: original.rawRemotePath,
            savedToApplePhotos: true,
            isFavorite: false,
            downloadedAt: Date(),
            exif: original.exif
        )
        localPhotos.insert(edited, at: 0)
        saveLocalIndex()
        saveDataToApplePhotos(jpegData) { [weak self] ok in
            self?.showToast(ok ? "已保存调色成片至 iPhone 系统相册" : "已保存至 Leica 图库")
        }
    }

    // MARK: - Install / Remove Leica Looks on NX2000 Camera
    func installLookToCamera(_ preset: LeicaLookPreset, slot: Int) async -> Bool {
        do {
            try await client.installLook(preset, slot: slot)
            self.cameraLooks = try await client.fetchCameraLooks()
            showToast("已安装 \(preset.name) 到相机槽位 \(slot + 1)")
            return true
        } catch {
            showToast("安装失败：请确认已连接相机 Wi-Fi")
            return false
        }
    }

    func removeLookFromCamera(slot: Int) async {
        do {
            try await client.deleteLook(slot: slot)
            self.cameraLooks = try await client.fetchCameraLooks()
            showToast("已从相机移除槽位 \(slot + 1)")
        } catch {
            showToast("移除失败")
        }
    }

    func showToast(_ msg: String) {
        statusToast = msg
        Task {
            try? await Task.sleep(nanoseconds: 2_600_000_000)
            if statusToast == msg { statusToast = nil }
        }
    }
}

// MARK: - URLSessionDownloadDelegate (True iOS Background Transfer Handling)
extension BackgroundSyncManager: URLSessionDownloadDelegate {
    nonisolated func urlSession(_ session: URLSession, downloadTask: URLSessionDownloadTask, didFinishDownloadingTo location: URL) {
        // Must synchronously move file out of temporary directory before this delegate returns!
        let docs = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
        let dir = docs.appendingPathComponent("LeicaGallery", isDirectory: true)
        let remoteID = downloadTask.taskDescription ?? "IMG_\(downloadTask.taskIdentifier).JPG"
        let safeFN = remoteID.replacingOccurrences(of: "/", with: "_")
        let dst = dir.appendingPathComponent(safeFN)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        try? FileManager.default.removeItem(at: dst)
        let moved = (try? FileManager.default.moveItem(at: location, to: dst)) != nil
        let jpgData = moved ? (try? Data(contentsOf: dst)) : nil
        let tid = downloadTask.taskIdentifier

        Task { @MainActor in
            let meta = self.activeTaskMap.removeValue(forKey: tid)
            if moved, let data = jpgData {
                let id = meta?.id ?? remoteID
                let name = meta?.name ?? (remoteID.split(separator: "/").last.map(String.init) ?? safeFN)
                var exif: PhotoEXIF? = nil
                if let ex = try? await self.client.fetchEXIF(for: id) { exif = ex }

                let entry = LocalPhoto(
                    id: id, name: name, localFilename: safeFN, size: data.count,
                    roll: meta?.roll ?? 0, film: meta?.film, date: meta?.date ?? exif?.date,
                    lens: meta?.lens ?? exif?.lens, rawRemotePath: meta?.raw,
                    savedToApplePhotos: self.autoSaveToApplePhotos, isFavorite: false,
                    downloadedAt: Date(), exif: exif
                )
                self.localPhotos.removeAll(where: { $0.id == id })
                self.localPhotos.insert(entry, at: 0)
                self.saveLocalIndex()

                if self.autoSaveToApplePhotos {
                    self.saveDataToApplePhotos(data)
                }
            }
            self.transferDoneCount += 1
            if self.activeTaskMap.isEmpty {
                self.isTransferring = false
                self.currentTransferFile = ""
                self.endBackgroundAssertion()
                self.showToast("已静默下载 \(self.transferDoneCount) 张原图")
            }
        }
    }

    nonisolated func urlSession(_ session: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
        guard error != nil else { return }
        let tid = task.taskIdentifier
        Task { @MainActor in
            self.activeTaskMap.removeValue(forKey: tid)
            if self.activeTaskMap.isEmpty {
                self.isTransferring = false
                self.endBackgroundAssertion()
            }
        }
    }

    nonisolated func urlSessionDidFinishEvents(forBackgroundURLSession session: URLSession) {
        Task { @MainActor in
            self.bgCompletionHandler?()
            self.bgCompletionHandler = nil
        }
    }
}
