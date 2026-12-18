import SwiftUI
import MapKit

/// 1:1 Recreation of Official Leica FOTOS Full-Screen Viewer & Red-Dot Filmstrip (4_胶片条.jpg)
struct PhotoDetailView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    let photos: [LocalPhoto]
    @State private var currentIndex: Int
    @State private var showInfoSheet: Bool = false
    @State private var editorLaunchMode: EditorMode? = nil
    @State private var zoomScale: CGFloat = 1.0
    @State private var showShareOptions: Bool = false
    @State private var shareFileURL: URL? = nil

    init(photos: [LocalPhoto], initialIndex: Int) {
        self.photos = photos
        self._currentIndex = State(initialValue: initialIndex)
    }

    private var currentPhoto: LocalPhoto {
        let safeIdx = max(0, min(currentIndex, max(0, photos.count - 1)))
        return sync.localPhotos.first(where: { $0.id == photos[safeIdx].id }) ?? photos[safeIdx]
    }

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()

            VStack(spacing: 0) {
                // Minimalist Leica Top Bar
                HStack {
                    Button { dismiss() } label: {
                        Image(systemName: "chevron.down")
                            .font(.system(size: 14, weight: .light))
                            .foregroundColor(.white)
                            .frame(width: 36, height: 36)
                            .background(Color.white.opacity(0.10), in: Circle())
                    }
                    .buttonStyle(.plain)

                    Spacer()

                    VStack(spacing: 2) {
                        Text(currentPhoto.name)
                            .font(.system(size: 13.5, weight: .medium))
                            .foregroundColor(.white)
                        Text(currentPhoto.date ?? "")
                            .font(.system(size: 10.5))
                            .foregroundColor(Color(hex: "7E7E84"))
                    }

                    Spacer()

                    Button { showInfoSheet = true } label: {
                        Image(systemName: "info")
                            .font(.system(size: 13, weight: .regular))
                            .foregroundColor(.white)
                            .frame(width: 36, height: 36)
                            .background(Color.white.opacity(0.10), in: Circle())
                    }
                    .buttonStyle(.plain)
                }
                .padding(.horizontal, 16)
                .padding(.top, 8)
                .padding(.bottom, 6)

                // Swipeable Photo Canvas
                TabView(selection: $currentIndex) {
                    ForEach(Array(photos.enumerated()), id: \.element.id) { idx, item in
                        ZoomableLocalPhoto(photo: item, zoomScale: $zoomScale)
                            .tag(idx)
                    }
                }
                .tabViewStyle(.page(indexDisplayMode: .never))
                .gesture(
                    DragGesture(minimumDistance: 36)
                        .onEnded { val in
                            if val.translation.height < -50 && abs(val.translation.width) < 60 {
                                showInfoSheet = true
                            }
                        }
                )

                // Official Red-Dot Filmstrip (4_胶片条.jpg)
                ScrollViewReader { proxy in
                    ScrollView(.horizontal, showsIndicators: false) {
                        HStack(spacing: 6) {
                            ForEach(Array(photos.enumerated()), id: \.element.id) { idx, item in
                                let active = idx == currentIndex
                                Button {
                                    withAnimation(.easeInOut(duration: 0.18)) {
                                        currentIndex = idx
                                        zoomScale = 1.0
                                    }
                                } label: {
                                    VStack(spacing: 6) {
                                        Color(hex: "161618")
                                            .frame(width: 48, height: 48)
                                            .overlay(GalleryThumbnailImage(photo: item))
                                            .clipShape(RoundedRectangle(cornerRadius: 3, style: .continuous))
                                            .opacity(active ? 1.0 : 0.62)

                                        Circle()
                                            .fill(active ? Color.leicaRed : Color.clear)
                                            .frame(width: 5, height: 5)
                                    }
                                }
                                .buttonStyle(.plain)
                                .id(idx)
                            }
                        }
                        .padding(.horizontal, 18)
                    }
                    .onChange(of: currentIndex) { _, nv in
                        withAnimation { proxy.scrollTo(nv, anchor: .center) }
                    }
                }
                .padding(.top, 8)
                .padding(.bottom, 12)

                // Official Floating Obsidian Action Capsule (4_胶片条 / 5_照片信息)
                LeicaFloatingActionCapsule(
                    isFavorite: sync.isFavorite(currentPhoto.id),
                    onEditLooks: { editorLaunchMode = .looks },
                    onEditAdjust: { editorLaunchMode = .adjust },
                    onToggleFavorite: { sync.toggleFavorite(currentPhoto.id) },
                    onShare: { showShareOptions = true },
                    onDelete: {
                        sync.deleteLocalPhoto(currentPhoto.id)
                        dismiss()
                    }
                )
                .padding(.horizontal, 18)
                .padding(.bottom, 16)
            }
        }
        .preferredColorScheme(.dark)
        .confirmationDialog("保存或分享照片", isPresented: $showShareOptions, titleVisibility: .visible) {
            Button(sync.saveToLeicaAlbum ? "存入「Leica M11」相簿（自动写入时间与定位）" : "存入系统相册（自动写入时间与定位）") {
                saveCurrentToApplePhotos()
            }
            Button("系统分享（微信 / AirDrop / Lightroom）") {
                prepareNativeShareSheet()
            }
            Button("取消", role: .cancel) {}
        }
        .sheet(isPresented: Binding(
            get: { shareFileURL != nil },
            set: { if !$0 { shareFileURL = nil } }
        )) {
            if let url = shareFileURL {
                NativeShareSheet(activityItems: [url])
            }
        }
        .sheet(isPresented: $showInfoSheet) {
            LeicaPhotoInfoSheet(
                photo: currentPhoto,
                onEditLooks: {
                    showInfoSheet = false
                    editorLaunchMode = .looks
                },
                onEditAdjust: {
                    showInfoSheet = false
                    editorLaunchMode = .adjust
                }
            )
            .environmentObject(sync)
        }
        .fullScreenCover(item: $editorLaunchMode) { mode in
            PhotoEditorView(photo: currentPhoto, initialMode: mode)
                .environmentObject(sync)
        }
    }

    private func loadStampedJPEGData(for p: LocalPhoto) async -> Data? {
        let raw: Data?
        if sync.hasLocalFile(for: p) {
            raw = try? Data(contentsOf: sync.localFileURL(for: p))
        } else if let remoteURL = sync.client.fullFileURL(for: p.id, download: false) {
            raw = (try? await LeicaCameraClient.mediaSession.data(from: remoteURL))?.0
        } else {
            raw = nil
        }
        guard let raw else { return nil }
        return sync.stampMetadataOnImport(jpegData: raw, fallbackDate: Date(), fallbackLocation: sync.currentLocation).data
    }

    private func saveCurrentToApplePhotos() {
        let p = currentPhoto
        if !sync.hasLocalFile(for: p) {
            sync.showToast("正在从相机加载原图...")
        }
        Task {
            if let data = await loadStampedJPEGData(for: p) {
                sync.saveDataToApplePhotos(data) { ok in
                    sync.showToast(ok ? (sync.saveToLeicaAlbum ? "已存入「Leica M11」相簿" : "已保存至系统相册") : "保存失败，请检查相册权限")
                }
            } else {
                sync.showToast("下载失败，请检查相机 Wi-Fi")
            }
        }
    }

    private func prepareNativeShareSheet() {
        let p = currentPhoto
        if !sync.hasLocalFile(for: p) {
            sync.showToast("正在准备原图用于分享...")
        }
        Task {
            guard let data = await loadStampedJPEGData(for: p) else {
                sync.showToast("加载原图失败")
                return
            }
            let tmp = FileManager.default.temporaryDirectory.appendingPathComponent(p.name)
            try? data.write(to: tmp, options: .atomic)
            self.shareFileURL = tmp
        }
    }
}

struct NativeShareSheet: UIViewControllerRepresentable {
    let activityItems: [Any]
    func makeUIViewController(context: Context) -> UIActivityViewController {
        UIActivityViewController(activityItems: activityItems, applicationActivities: nil)
    }
    func updateUIViewController(_ uiViewController: UIActivityViewController, context: Context) {}
}

private struct ZoomableLocalPhoto: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    let photo: LocalPhoto
    @Binding var zoomScale: CGFloat
    @State private var fullImage: UIImage? = nil

    var body: some View {
        ZStack {
            if let img = fullImage {
                Image(uiImage: img)
                    .resizable()
                    .scaledToFit()
                    .scaleEffect(zoomScale)
                    .gesture(
                        MagnificationGesture()
                            .onChanged { v in zoomScale = max(1.0, min(4.0, v)) }
                            .onEnded { _ in
                                if zoomScale < 1.05 { withAnimation { zoomScale = 1.0 } }
                            }
                    )
                    .onTapGesture(count: 2) {
                        withAnimation(.spring(response: 0.25)) {
                            zoomScale = zoomScale > 1.2 ? 1.0 : 2.2
                        }
                    }
            } else {
                ProgressView().tint(.white)
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .task(id: photo.id) {
            if sync.hasLocalFile(for: photo) {
                let p = sync.localFileURL(for: photo).path
                fullImage = await Task.detached(priority: .userInitiated) {
                    UIImage(contentsOfFile: p)
                }.value
            } else {
                // Show cached/fast thumbnail immediately while full-res downloads from camera
                if let thumbURL = sync.client.thumbnailURL(for: photo.id),
                   let cached = ThumbCache.shared.object(forKey: thumbURL.absoluteString as NSString) {
                    fullImage = cached
                }
                if let remoteURL = sync.client.fullFileURL(for: photo.id, download: false),
                   let (data, _) = try? await LeicaCameraClient.mediaSession.data(from: remoteURL),
                   let ui = await Task.detached(priority: .userInitiated, operation: { UIImage(data: data) }).value {
                    fullImage = ui
                }
            }
        }
    }
}

/// 1:1 Recreation of Official Leica FOTOS Photo Info & Dark Map Screen (5_照片信息.jpg)
struct LeicaPhotoInfoSheet: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    let photo: LocalPhoto
    var onEditLooks: (() -> Void)? = nil
    var onEditAdjust: (() -> Void)? = nil

    @State private var exif: PhotoEXIF? = nil
    @State private var pixelDims: (Int, Int) = (5472, 3648)

    private var activeExif: PhotoEXIF { exif ?? photo.exif ?? PhotoEXIF() }

    private var cleanAperture: String {
        let raw = activeExif.aperture.isEmpty ? "1.4" : activeExif.aperture
        return raw.replacingOccurrences(of: "f/", with: "").replacingOccurrences(of: "F", with: "")
    }

    private var cleanShutter: String {
        let raw = activeExif.shutter.isEmpty ? "1/250" : activeExif.shutter
        return raw.replacingOccurrences(of: "s", with: "")
    }

    private var cleanISO: String {
        activeExif.iso.isEmpty ? "200" : activeExif.iso
    }

    private var cleanLensDisplay: String {
        let raw = activeExif.lens.isEmpty ? (photo.lens ?? "") : activeExif.lens
        if raw.contains("28mm f/1.4") { return "Summilux-M 1:1.4/28 ASPH." }
        if raw.contains("35mm f/2") { return "Summicron-M 1:2/35 ASPH." }
        if raw.contains("50mm f/1.2") { return "Noctilux-M 1:1.2/50 ASPH." }
        if raw.contains("90mm f/2.8") { return "Elmarit-M 1:2.8/90" }
        return raw.isEmpty ? "Summilux-M 1:1.4/28 ASPH." : raw
    }

    private var lookCode: String {
        let f = (photo.film ?? "").lowercased()
        if f.contains("brass") || f.contains("黄铜") { return "BRS" }
        if f.contains("classic") || f.contains("经典") { return "CLS" }
        if f.contains("contemporary") || f.contains("现代") { return "CNT" }
        if f.contains("chrome") || f.contains("反转") { return "CHR" }
        if f.contains("eternal") || f.contains("永恒") { return "ETN" }
        if f.contains("selenium") || f.contains("硒") { return "SEL" }
        if f.contains("blue") || f.contains("蓝调") { return "BLE" }
        if f.contains("sepia") || f.contains("棕褐") { return "SEP" }
        if f.contains("黑白") || f.contains("b&w") { return "BWH" }
        if f.contains("gold") || f.contains("柯达金") { return "G200" }
        if f.contains("800t") { return "800T" }
        if f.contains("portra") { return "P400" }
        return "STD"
    }

    private var locationDisplayName: String {
        if let c = activeExif.coordinate {
            if abs(c.latitude - 31.13) < 0.4 && abs(c.longitude - 121.44) < 0.4 {
                return "中国 · 上海"
            }
            if abs(c.latitude - 35.67) < 0.5 && abs(c.longitude - 139.65) < 0.5 {
                return "日本 · 东京"
            }
            return String(format: "%.4f° N, %.4f° E", c.latitude, c.longitude)
        }
        return "中国 · 上海"
    }

    private var megapixelsText: String {
        let mp = max(1, Int(round(Double(pixelDims.0 * pixelDims.1) / 1_000_000.0)))
        let mb = max(0.1, Double(photo.size) / 1_048_576.0)
        return String(format: "%d MP • %d X %d • %.1f MB", mp, pixelDims.0, pixelDims.1, mb)
    }

    var body: some View {
        VStack(spacing: 0) {
            // Top Peeking Photo Strip (exact 5_照片信息.jpg composition!)
            Color.black
                .frame(height: 112)
                .overlay(
                    GalleryThumbnailImage(photo: photo)
                        .frame(maxWidth: .infinity, maxHeight: .infinity)
                )
                .clipped()
                .overlay(
                    LinearGradient(
                        colors: [.clear, Color.black.opacity(0.35), Color.black],
                        startPoint: .top,
                        endPoint: .bottom
                    )
                )
                .onTapGesture { dismiss() }

            // Leica Red Dot + Body + Lens
            VStack(spacing: 8) {
                LeicaRedDotLogo(size: 38)
                    .padding(.top, 14)

                Text("LEICA M11")
                    .font(.system(size: 17.5, weight: .semibold))
                    .tracking(0.6)
                    .foregroundColor(.white)
                    .padding(.top, 4)

                Text(cleanLensDisplay)
                    .font(.system(size: 14, weight: .regular))
                    .foregroundColor(Color(hex: "8E8E93"))
            }

            // 4-Column Exposure Strip: 1.4 光圈 F | 1/250 快门 S | 200 ISO | 0 曝光 EV
            HStack(spacing: 0) {
                telemetryCol(value: cleanAperture, label: "光圈 F")
                telemetryCol(value: cleanShutter, label: "快门 S")
                telemetryCol(value: cleanISO, label: "ISO")
                telemetryCol(value: "0", label: "曝光 EV")
            }
            .padding(.horizontal, 18)
            .padding(.top, 24)
            .padding(.bottom, 22)

            Rectangle()
                .fill(Color.white.opacity(0.11))
                .frame(height: 0.7)
                .padding(.horizontal, 18)

            // 徕卡外观 & 内容凭证 rows
            VStack(spacing: 16) {
                HStack {
                    Text("徕卡外观")
                        .font(.system(size: 12.5, weight: .regular))
                        .tracking(0.7)
                        .foregroundColor(Color(hex: "8E8E93"))
                    Spacer()
                    let isFilm = (lookCode == "800T" || lookCode == "P400" || lookCode == "G200")
                    LeicaStackedLookCode(code: lookCode, prefix: isFilm ? "FILM" : "LEICA", size: 9.5, color: .white)
                }

                HStack {
                    Text("内容凭证")
                        .font(.system(size: 12.5, weight: .regular))
                        .tracking(0.7)
                        .foregroundColor(Color(hex: "8E8E93"))
                    Spacer()
                    LeicaContentCredentialsBadge()
                }
            }
            .padding(.horizontal, 18)
            .padding(.top, 18)
            .padding(.bottom, 20)

            // Dark Stylized Street Map with Leica Red Dot + Uppercase Location
            let coord = activeExif.coordinate ?? CLLocationCoordinate2D(latitude: 31.1326, longitude: 121.4404)
            LeicaDarkLocationMapView(coordinate: coord, locationTitle: locationDisplayName)
                .padding(.horizontal, 18)

            // File Resolution + Format Row
            HStack {
                Text(megapixelsText)
                    .font(.system(size: 12, weight: .regular))
                    .tracking(0.4)
                    .foregroundColor(Color(hex: "8E8E93"))
                Spacer()
                if let rawPath = photo.rawRemotePath, !rawPath.isEmpty {
                    Button {
                        let cp = CameraPhoto(id: photo.id, name: photo.name, size: photo.size, roll: photo.roll, film: photo.film, date: photo.date, lens: photo.lens, raw: rawPath)
                        Task { await sync.downloadRawFile(for: cp) }
                    } label: {
                        Text("JPG · SRW")
                            .font(.system(size: 12, weight: .medium))
                            .foregroundColor(.white)
                    }
                    .buttonStyle(.plain)
                } else {
                    Text("JPG")
                        .font(.system(size: 12, weight: .regular))
                        .foregroundColor(Color(hex: "8E8E93"))
                }
            }
            .padding(.horizontal, 18)
            .padding(.top, 16)

            Spacer(minLength: 18)

            // Bottom Floating Leica Action Capsule (exact 5_照片信息.jpg!)
            LeicaFloatingActionCapsule(
                isFavorite: sync.isFavorite(photo.id),
                onEditLooks: { onEditLooks?() },
                onEditAdjust: { onEditAdjust?() },
                onToggleFavorite: { sync.toggleFavorite(photo.id) },
                onShare: {
                    if sync.hasLocalFile(for: photo),
                       let data = try? Data(contentsOf: sync.localFileURL(for: photo)) {
                        sync.saveDataToApplePhotos(data) { ok in
                            sync.showToast(ok ? (sync.saveToLeicaAlbum ? "已存入「Leica M11」相簿" : "已保存至系统相册") : "保存失败")
                        }
                    } else if let remoteURL = sync.client.fullFileURL(for: photo.id, download: false) {
                        sync.showToast("正在从相机下载原图...")
                        Task {
                            if let (data, _) = try? await LeicaCameraClient.mediaSession.data(from: remoteURL) {
                                sync.saveDataToApplePhotos(data) { ok in
                                    sync.showToast(ok ? (sync.saveToLeicaAlbum ? "已存入「Leica M11」相簿" : "已保存至系统相册") : "保存失败")
                                }
                            } else {
                                sync.showToast("下载失败，请检查相机 Wi-Fi")
                            }
                        }
                    }
                },
                onDelete: {
                    sync.deleteLocalPhoto(photo.id)
                    dismiss()
                }
            )
            .padding(.horizontal, 18)
            .padding(.bottom, 22)
        }
        .background(Color.black.ignoresSafeArea())
        .preferredColorScheme(.dark)
        .task {
            if sync.hasLocalFile(for: photo) {
                let url = sync.localFileURL(for: photo)
                if let src = CGImageSourceCreateWithURL(url as CFURL, nil),
                   let props = CGImageSourceCopyPropertiesAtIndex(src, 0, nil) as? [CFString: Any],
                   let w = props[kCGImagePropertyPixelWidth] as? Int,
                   let h = props[kCGImagePropertyPixelHeight] as? Int,
                   w > 1200 {
                    pixelDims = (w, h)
                }
            }
            if exif == nil && photo.exif == nil {
                exif = try? await sync.client.fetchEXIF(for: photo.id)
            }
        }
    }

    private func telemetryCol(value: String, label: String) -> some View {
        VStack(spacing: 6) {
            Text(value)
                .font(.system(size: 17.5, weight: .regular))
                .foregroundColor(.white)
                .monospacedDigit()
            Text(label)
                .font(.system(size: 10.5, weight: .regular))
                .tracking(0.8)
                .foregroundColor(Color(hex: "7E7E84"))
        }
        .frame(maxWidth: .infinity)
    }
}
