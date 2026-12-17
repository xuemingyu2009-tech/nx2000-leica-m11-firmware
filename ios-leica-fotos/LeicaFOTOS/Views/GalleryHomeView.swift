import SwiftUI

enum GalleryTab: String, CaseIterable, Identifiable {
    case local = "Your Gallery"
    case camera = "Camera SD"
    case rolls = "Film Rolls"
    var id: String { rawValue }
}

struct GalleryHomeView: View {
    @EnvironmentObject var sync: BackgroundSyncManager

    @State private var activeTab: GalleryTab = .local
    @State private var cameraExpanded: Bool = true
    @State private var showLooksLibrary: Bool = false
    @State private var showSettings: Bool = false
    @State private var selectedRoll: FilmRollSummary? = nil

    // Multi-select state for Camera SD batch silent download
    @State private var isSelecting: Bool = false
    @State private var selectedRemoteIDs: Set<String> = []

    // Detail viewer navigation
    @State private var viewingLocalIdx: Int? = nil
    @State private var viewingRemotePhoto: CameraPhoto? = nil

    private let gridCols = [
        GridItem(.flexible(), spacing: 2),
        GridItem(.flexible(), spacing: 2),
        GridItem(.flexible(), spacing: 2)
    ]

    var body: some View {
        NavigationStack {
            ZStack(alignment: .bottom) {
                Color.black.ignoresSafeArea()

                ScrollView {
                    VStack(spacing: 14) {
                        topBrandHeader
                        cameraDashboardCard
                        gallerySectionHeader
                        galleryBody
                    }
                    .padding(.bottom, isSelecting ? 100 : 32)
                }
                .refreshable {
                    await sync.refreshAll(manual: true)
                }

                if isSelecting && activeTab == .camera {
                    multiSelectDock
                }

                if let msg = sync.statusToast {
                    Text(msg)
                        .font(.system(size: 13, weight: .medium))
                        .foregroundColor(.white)
                        .padding(.horizontal, 16)
                        .padding(.vertical, 10)
                        .background(Color(hex: "1E222B").opacity(0.96), in: Capsule())
                        .overlay(Capsule().stroke(Color.white.opacity(0.14), lineWidth: 0.8))
                        .padding(.bottom, isSelecting ? 84 : 24)
                        .transition(.opacity.combined(with: .move(edge: .bottom)))
                }
            }
            .animation(.easeInOut(duration: 0.22), value: sync.statusToast)
            .animation(.spring(response: 0.34, dampingFraction: 0.86), value: cameraExpanded)
            .sheet(isPresented: $showLooksLibrary) {
                LooksLibraryView()
                    .environmentObject(sync)
            }
            .sheet(isPresented: $showSettings) {
                SettingsView()
                    .environmentObject(sync)
            }
            .fullScreenCover(isPresented: Binding(
                get: { viewingLocalIdx != nil },
                set: { if !$0 { viewingLocalIdx = nil } }
            )) {
                if let idx = viewingLocalIdx {
                    PhotoDetailView(photos: sync.localPhotos, initialIndex: idx)
                        .environmentObject(sync)
                }
            }
            .fullScreenCover(item: $viewingRemotePhoto) { photo in
                RemotePhotoDetailView(photo: photo)
                    .environmentObject(sync)
            }
        }
        .preferredColorScheme(.dark)
    }

    // MARK: - Authentic Leica FOTOS Top Bar (1_图库首页.jpg)
    private var topBrandHeader: some View {
        HStack {
            Button { showLooksLibrary = true } label: {
                Image(systemName: "camera.filters")
                    .font(.system(size: 18, weight: .medium))
                    .foregroundColor(.white)
                    .frame(width: 38, height: 38)
                    .background(Color.leicaCard, in: Circle())
                    .overlay(Circle().stroke(Color.leicaBorder, lineWidth: 0.8))
            }

            Spacer()
            LeicaRedDotLogo(size: 36)
            Spacer()

            Button { showSettings = true } label: {
                Image(systemName: "person.crop.circle")
                    .font(.system(size: 19, weight: .medium))
                    .foregroundColor(.white)
                    .frame(width: 38, height: 38)
                    .background(Color.leicaCard, in: Circle())
                    .overlay(Circle().stroke(Color.leicaBorder, lineWidth: 0.8))
            }
        }
        .padding(.horizontal, 18)
        .padding(.top, 6)
    }

    // MARK: - Expandable Leica M11-P Camera Card (1_图库首页.jpg & 3_传图.jpg)
    private var cameraDashboardCard: some View {
        VStack(spacing: 0) {
            // Live Transfer Progress Bar ("Downloading 8 of 24" — exact match to 3_传图.jpg)
            if sync.isTransferring {
                VStack(spacing: 8) {
                    HStack {
                        Text("Downloading \(min(sync.transferDoneCount + 1, max(1, sync.transferTotalCount))) of \(sync.transferTotalCount)")
                            .font(.system(size: 13, weight: .medium))
                            .foregroundColor(.white)
                        Spacer()
                        Button("Cancel") { sync.cancelAllTransfers() }
                            .font(.system(size: 13, weight: .medium))
                            .foregroundColor(.white.opacity(0.8))
                    }
                    GeometryReader { geo in
                        let frac = sync.transferTotalCount > 0
                            ? CGFloat(sync.transferDoneCount) / CGFloat(sync.transferTotalCount)
                            : 0.1
                        ZStack(alignment: .leading) {
                            Capsule().fill(Color.white.opacity(0.14))
                            Capsule().fill(Color.leicaRed)
                                .frame(width: max(12, geo.size.width * min(1, frac)))
                        }
                    }
                    .frame(height: 3)
                }
                .padding(.horizontal, 16)
                .padding(.top, 12)
                .padding(.bottom, 6)
            }

            if cameraExpanded {
                VStack(spacing: 12) {
                    HStack {
                        // Silent Background Sync Indicator Pill
                        HStack(spacing: 6) {
                            Circle()
                                .fill(sync.isConnected ? Color.green : Color.gray)
                                .frame(width: 7, height: 7)
                            Text(sync.isConnected ? (sync.autoSilentDownload ? "静默边拍边传中" : "已连接 NX2000-ESP32") : "未连接相机热点")
                                .font(.system(size: 11, weight: .medium))
                                .foregroundColor(sync.isConnected ? .white.opacity(0.9) : .gray)
                        }
                        .padding(.horizontal, 10)
                        .padding(.vertical, 5)
                        .background(Color.black.opacity(0.45), in: Capsule())

                        Spacer()

                        Button {
                            cameraExpanded.toggle()
                        } label: {
                            Image(systemName: "chevron.up")
                                .font(.system(size: 12, weight: .semibold))
                                .foregroundColor(.gray)
                                .frame(width: 28, height: 28)
                                .background(Color.white.opacity(0.08), in: Circle())
                        }
                    }

                    // Centered Leica M11-P Hero Body
                    LeicaM11PVectorIllustration(width: 158)
                        .padding(.top, 4)

                    VStack(spacing: 4) {
                        Text(sync.cameraInfo.camera)
                            .font(.system(size: 15, weight: .semibold))
                            .tracking(1.2)
                            .foregroundColor(.white)

                        if sync.isConnected {
                            HStack(spacing: 8) {
                                Text("\(sync.cameraInfo.battery)%")
                                    .font(.system(size: 12, weight: .medium))
                                    .foregroundColor(.gray)
                                Image(systemName: batteryIconName(sync.cameraInfo.battery))
                                    .font(.system(size: 12))
                                    .foregroundColor(sync.cameraInfo.battery > 20 ? .green : .leicaRed)
                                Text("·")
                                    .foregroundColor(.gray)
                                Text(sync.cameraInfo.lens)
                                    .font(.system(size: 12))
                                    .foregroundColor(.gray)
                                    .lineLimit(1)
                            }
                        } else {
                            Text("手机连接 Wi-Fi：NX2000-ESP32 即可边拍边传")
                                .font(.system(size: 12))
                                .foregroundColor(.gray)
                        }
                    }

                    // 3 Iconic Leica Action Tiles (exact match to 3_传图.jpg)
                    HStack(spacing: 10) {
                        cameraActionTile(
                            icon: "camera.filters",
                            title: "Leica Looks",
                            subtitle: "\(sync.cameraLooks.filter(\.used).count)/6 已装",
                            accent: true
                        ) {
                            showLooksLibrary = true
                        }
                        cameraActionTile(
                            icon: "photo.on.rectangle.angled",
                            title: "相机图库",
                            subtitle: "\(sync.cameraPhotos.count) 张",
                            accent: activeTab == .camera
                        ) {
                            activeTab = .camera
                            Task { await sync.refreshAll(manual: true) }
                        }
                        cameraActionTile(
                            icon: sync.autoSilentDownload ? "arrow.down.circle.fill" : "arrow.down.circle",
                            title: "后台静默传",
                            subtitle: sync.autoSilentDownload ? "已开启" : "已暂停",
                            accent: sync.autoSilentDownload
                        ) {
                            sync.autoSilentDownload.toggle()
                            sync.showToast(sync.autoSilentDownload ? "已开启后台静默自动下载" : "已暂停后台自动下载")
                        }
                    }
                    .padding(.top, 2)
                }
                .padding(16)
            } else {
                // Compact Collapsed Leica M11 Card (1_图库首页.jpg)
                HStack(spacing: 14) {
                    LeicaM11PVectorIllustration(width: 68)
                    VStack(alignment: .leading, spacing: 3) {
                        Text(sync.cameraInfo.camera)
                            .font(.system(size: 15, weight: .semibold))
                            .foregroundColor(.white)
                        Text(sync.isConnected ? "Connected · \(sync.cameraInfo.battery)% · \(sync.cameraInfo.ssid)" : "Not connected · NX2000-ESP32")
                            .font(.system(size: 12))
                            .foregroundColor(sync.isConnected ? .green : .gray)
                            .lineLimit(1)
                    }
                    Spacer()
                    Image(systemName: "ellipsis")
                        .foregroundColor(.gray)
                }
                .padding(.horizontal, 16)
                .padding(.vertical, 14)
                .contentShape(Rectangle())
                .onTapGesture { cameraExpanded = true }
            }
        }
        .background(Color.leicaCard, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous).stroke(Color.leicaBorder, lineWidth: 0.8))
        .padding(.horizontal, 16)
    }

    private func cameraActionTile(icon: String, title: String, subtitle: String, accent: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            VStack(spacing: 5) {
                Image(systemName: icon)
                    .font(.system(size: 17, weight: .medium))
                    .foregroundColor(accent ? .white : .gray)
                Text(title)
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundColor(.white)
                    .lineLimit(1)
                Text(subtitle)
                    .font(.system(size: 10))
                    .foregroundColor(accent ? Color.leicaRed : .gray)
                    .lineLimit(1)
            }
            .frame(maxWidth: .infinity)
            .padding(.vertical, 10)
            .background(Color.leicaSurface, in: RoundedRectangle(cornerRadius: 11, style: .continuous))
            .overlay(
                RoundedRectangle(cornerRadius: 11, style: .continuous)
                    .stroke(accent ? Color.white.opacity(0.18) : Color.leicaBorder, lineWidth: 0.8)
            )
        }
    }

    // MARK: - Section Header & Tabs ("Your Gallery" / "Camera SD" / "Film Rolls")
    private var gallerySectionHeader: some View {
        VStack(spacing: 10) {
            HStack(alignment: .firstTextBaseline) {
                Text(activeTab.rawValue)
                    .font(.system(size: 22, weight: .semibold))
                    .foregroundColor(.white)
                Spacer()
                if activeTab == .camera {
                    Button {
                        isSelecting.toggle()
                        if !isSelecting { selectedRemoteIDs.removeAll() }
                    } label: {
                        Text(isSelecting ? "Done" : "Select")
                            .font(.system(size: 13, weight: .medium))
                            .foregroundColor(isSelecting ? .leicaRed : .white)
                            .padding(.horizontal, 12)
                            .padding(.vertical, 5)
                            .background(Color.leicaCard, in: Capsule())
                    }
                } else {
                    Text("\(sync.localPhotos.count) items")
                        .font(.system(size: 13))
                        .foregroundColor(.gray)
                }
            }
            .padding(.horizontal, 18)

            HStack(spacing: 8) {
                ForEach(GalleryTab.allCases) { tab in
                    let isOn = activeTab == tab
                    Button {
                        activeTab = tab
                        selectedRoll = nil
                        isSelecting = false
                        selectedRemoteIDs.removeAll()
                        if tab != .local && !sync.isConnected {
                            Task { await sync.refreshAll(manual: false) }
                        }
                    } label: {
                        Text(tabTitle(tab))
                            .font(.system(size: 12, weight: isOn ? .semibold : .medium))
                            .foregroundColor(isOn ? .black : .gray)
                            .padding(.horizontal, 13)
                            .padding(.vertical, 7)
                            .background(isOn ? Color.white : Color.leicaCard, in: Capsule())
                            .overlay(Capsule().stroke(isOn ? Color.clear : Color.leicaBorder, lineWidth: 0.7))
                    }
                }
                Spacer()
            }
            .padding(.horizontal, 18)
        }
    }

    private func tabTitle(_ t: GalleryTab) -> String {
        switch t {
        case .local: return "本地图库 (\(sync.localPhotos.count))"
        case .camera: return "相机 SD (\(sync.cameraPhotos.count))"
        case .rolls: return "胶卷 (\(sync.cameraRolls.count))"
        }
    }

    // MARK: - Main Grid Body
    @ViewBuilder
    private var galleryBody: some View {
        switch activeTab {
        case .local:
            if sync.localPhotos.isEmpty {
                emptyPlaceholder(title: "图库暂无照片", sub: "连接相机热点 NX2000-ESP32 后，新拍照片将自动静默下载到这里")
            } else {
                LazyVGrid(columns: gridCols, spacing: 2) {
                    ForEach(Array(sync.localPhotos.enumerated()), id: \.element.id) { idx, photo in
                        Button {
                            viewingLocalIdx = idx
                        } label: {
                            Color.clear
                                .aspectRatio(1, contentMode: .fit)
                                .overlay(LocalThumbnailImage(fileURL: sync.localFileURL(for: photo)))
                                .clipped()
                                .overlay(alignment: .bottomLeading) {
                                    HStack(spacing: 4) {
                                        if photo.roll > 0 {
                                            badgePill("R\(String(format: "%02d", photo.roll))", color: .orange)
                                        }
                                        if photo.isFavorite {
                                            Image(systemName: "star.fill")
                                                .font(.system(size: 9))
                                                .foregroundColor(.yellow)
                                        }
                                    }
                                    .padding(5)
                                }
                        }
                    }
                }
                .padding(.horizontal, 2)
            }

        case .camera:
            if !sync.isConnected && sync.cameraPhotos.isEmpty {
                emptyPlaceholder(title: "未连接到 NX2000 相机", sub: "请将 iPhone Wi-Fi 连接到 NX2000-ESP32（密码 NxEsp32-783264），然后下拉刷新")
            } else {
                LazyVGrid(columns: gridCols, spacing: 2) {
                    ForEach(sync.cameraPhotos) { photo in
                        let isSel = selectedRemoteIDs.contains(photo.id)
                        let downloaded = sync.isDownloaded(photo.id)
                        Button {
                            if isSelecting {
                                if isSel { selectedRemoteIDs.remove(photo.id) }
                                else { selectedRemoteIDs.insert(photo.id) }
                            } else {
                                viewingRemotePhoto = photo
                            }
                        } label: {
                            Color.clear
                                .aspectRatio(1, contentMode: .fit)
                                .overlay(CachedRemoteImage(url: sync.client.thumbnailURL(for: photo.id)))
                                .clipped()
                                .opacity(isSel ? 0.72 : 1.0)
                                .overlay {
                                    VStack {
                                        HStack {
                                            Spacer()
                                            if isSelecting {
                                                Image(systemName: isSel ? "checkmark.circle.fill" : "circle")
                                                    .font(.system(size: 20))
                                                    .foregroundColor(isSel ? .leicaRed : .white)
                                                    .padding(6)
                                            } else if downloaded {
                                                Image(systemName: "checkmark.circle.fill")
                                                    .font(.system(size: 14))
                                                    .foregroundColor(.green)
                                                    .padding(5)
                                            }
                                        }
                                        Spacer()
                                        HStack(spacing: 4) {
                                            if photo.roll > 0 {
                                                badgePill("R\(String(format: "%02d", photo.roll))", color: .orange)
                                            }
                                            if photo.hasRaw {
                                                badgePill("RAW", color: Color(hex: "9CC4FF"))
                                            }
                                            Spacer()
                                        }
                                        .padding(5)
                                    }
                                }
                        }
                    }
                }
                .padding(.horizontal, 2)
            }

        case .rolls:
            if let roll = selectedRoll {
                VStack(spacing: 10) {
                    HStack {
                        Button { selectedRoll = nil } label: {
                            Label("全部胶卷", systemImage: "chevron.left")
                                .font(.system(size: 13, weight: .medium))
                                .foregroundColor(.white)
                                .padding(.horizontal, 12)
                                .padding(.vertical, 6)
                                .background(Color.leicaCard, in: Capsule())
                        }
                        Spacer()
                        Text("ROLL #\(String(format: "%03d", roll.roll)) · \(roll.film)")
                            .font(.system(size: 13, weight: .semibold))
                            .foregroundColor(.orange)
                    }
                    .padding(.horizontal, 16)

                    let rollPhotos = sync.cameraPhotos.filter { $0.roll == roll.roll }
                    LazyVGrid(columns: gridCols, spacing: 2) {
                        ForEach(rollPhotos) { photo in
                            Button { viewingRemotePhoto = photo } label: {
                                Color.clear
                                    .aspectRatio(1, contentMode: .fit)
                                    .overlay(CachedRemoteImage(url: sync.client.thumbnailURL(for: photo.id)))
                                    .clipped()
                            }
                        }
                    }
                }
            } else if sync.cameraRolls.isEmpty {
                emptyPlaceholder(title: "暂无已冲洗胶卷", sub: "在 NX2000 胶片实验室冲洗胶卷后，将按卷同步显示在这里")
            } else {
                VStack(spacing: 12) {
                    ForEach(sync.cameraRolls) { roll in
                        Button { selectedRoll = roll } label: {
                            HStack(spacing: 14) {
                                CachedRemoteImage(url: sync.client.thumbnailURL(for: roll.cover))
                                    .frame(width: 82, height: 82)
                                    .clipShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
                                VStack(alignment: .leading, spacing: 4) {
                                    Text("ROLL #\(String(format: "%03d", roll.roll))")
                                        .font(.system(size: 11, weight: .bold))
                                        .tracking(1.1)
                                        .foregroundColor(.orange)
                                    Text(roll.film)
                                        .font(.system(size: 16, weight: .semibold))
                                        .foregroundColor(.white)
                                    Text("\(roll.date)\(roll.lens.isEmpty ? "" : " · \(roll.lens)")")
                                        .font(.system(size: 12))
                                        .foregroundColor(.gray)
                                        .lineLimit(1)
                                    Text("\(roll.count) 张底片")
                                        .font(.system(size: 11, weight: .medium))
                                        .foregroundColor(.white.opacity(0.85))
                                        .padding(.horizontal, 8)
                                        .padding(.vertical, 3)
                                        .background(Color.leicaSurface, in: Capsule())
                                }
                                Spacer()
                                Image(systemName: "chevron.right")
                                    .foregroundColor(.gray)
                            }
                            .padding(12)
                            .background(Color.leicaCard, in: RoundedRectangle(cornerRadius: 14, style: .continuous))
                            .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).stroke(Color.leicaBorder, lineWidth: 0.8))
                        }
                    }
                }
                .padding(.horizontal, 16)
            }
        }
    }

    // MARK: - Multi-Select Background Download Dock
    private var multiSelectDock: some View {
        HStack {
            Text("已选 \(selectedRemoteIDs.count) 张")
                .font(.system(size: 14, weight: .semibold))
                .foregroundColor(.white)
            Spacer()
            Button {
                let targets = sync.cameraPhotos.filter { selectedRemoteIDs.contains($0.id) }
                sync.enqueueBackgroundDownloads(targets)
                isSelecting = false
                selectedRemoteIDs.removeAll()
                cameraExpanded = true
            } label: {
                Label("后台静默下载", systemImage: "arrow.down.circle.fill")
                    .font(.system(size: 14, weight: .semibold))
                    .foregroundColor(.white)
                    .padding(.horizontal, 18)
                    .padding(.vertical, 10)
                    .background(selectedRemoteIDs.isEmpty ? Color.gray.opacity(0.4) : Color.leicaRed, in: Capsule())
            }
            .disabled(selectedRemoteIDs.isEmpty)
        }
        .padding(.horizontal, 18)
        .padding(.vertical, 14)
        .background(.ultraThinMaterial)
        .overlay(Divider(), alignment: .top)
    }

    private func badgePill(_ text: String, color: Color) -> some View {
        Text(text)
            .font(.system(size: 9, weight: .bold))
            .foregroundColor(color)
            .padding(.horizontal, 5)
            .padding(.vertical, 2)
            .background(Color.black.opacity(0.76), in: RoundedRectangle(cornerRadius: 4))
    }

    private func emptyPlaceholder(title: String, sub: String) -> some View {
        VStack(spacing: 8) {
            Image(systemName: "camera.aperture")
                .font(.system(size: 32, weight: .light))
                .foregroundColor(.gray)
            Text(title)
                .font(.system(size: 16, weight: .semibold))
                .foregroundColor(.white)
            Text(sub)
                .font(.system(size: 13))
                .foregroundColor(.gray)
                .multilineTextAlignment(.center)
                .padding(.horizontal, 28)
        }
        .padding(.vertical, 56)
    }

    private func batteryIconName(_ pct: Int) -> String {
        if pct >= 85 { return "battery.100" }
        if pct >= 60 { return "battery.75" }
        if pct >= 35 { return "battery.50" }
        return "battery.25"
    }
}
