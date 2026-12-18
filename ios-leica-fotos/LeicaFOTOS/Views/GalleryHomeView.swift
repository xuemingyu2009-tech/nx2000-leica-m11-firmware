import SwiftUI

private struct DetailViewerPayload: Identifiable {
    let id = UUID()
    let photos: [LocalPhoto]
    let initialIndex: Int
}

/// 1:1 Recreation of Official Leica FOTOS Home Screen (1_图库首页.jpg)
/// + Film Roll Grouped View + Filter Bar + Connected Camera Transfer Sheet (3_传图.jpg)
struct GalleryHomeView: View {
    @EnvironmentObject var sync: BackgroundSyncManager

    @State private var showCameraSheet: Bool
    @State private var showLooksLibrary: Bool = false
    @State private var showSettings: Bool = false
    @State private var detailPayload: DetailViewerPayload? = nil
    @State private var selectedFilter: GalleryFilter = .all
    @State private var groupFilmByRoll: Bool = true
    @State private var activeRoll: FilmRollSummary? = nil

    init(initiallyExpandedCamera: Bool = false) {
        self._showCameraSheet = State(initialValue: initiallyExpandedCamera)
    }

    private let gridColumns = Array(repeating: GridItem(.flexible(), spacing: 2), count: 3)
    private let rollColumns = Array(repeating: GridItem(.flexible(), spacing: 10), count: 2)

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()

            if showCameraSheet {
                CameraTransferSheetView(
                    onCollapse: { withAnimation(.easeInOut(duration: 0.25)) { showCameraSheet = false } },
                    onOpenSettings: { showSettings = true },
                    onSelectPhoto: { photos, idx in
                        detailPayload = DetailViewerPayload(photos: photos, initialIndex: idx)
                    }
                )
                .transition(.move(edge: .bottom).combined(with: .opacity))
            } else {
                homeContent
                    .transition(.opacity)
            }
        }
        .overlay(alignment: .bottom) {
            if let toast = sync.statusToast {
                Text(toast)
                    .font(.system(size: 13, weight: .medium))
                    .foregroundColor(.white)
                    .padding(.horizontal, 18)
                    .padding(.vertical, 10)
                    .background(Color(hex: "1C1C1E").opacity(0.95), in: Capsule())
                    .overlay(Capsule().stroke(Color.white.opacity(0.18), lineWidth: 0.8))
                    .padding(.bottom, 26)
            }
        }
        .preferredColorScheme(.dark)
        .fullScreenCover(item: $detailPayload) { payload in
            if !payload.photos.isEmpty {
                PhotoDetailView(photos: payload.photos, initialIndex: min(payload.initialIndex, payload.photos.count - 1))
                    .environmentObject(sync)
            }
        }
        .sheet(item: $activeRoll) { roll in
            FilmRollDetailSheet(roll: roll)
                .environmentObject(sync)
        }
        .sheet(isPresented: $showLooksLibrary) {
            LooksLibraryView()
                .environmentObject(sync)
        }
        .sheet(isPresented: $showSettings) {
            SettingsView()
                .environmentObject(sync)
        }
    }

    // MARK: - 1:1 Home Screen (1_图库首页.jpg)
    private var homeContent: some View {
        ScrollView(showsIndicators: false) {
            VStack(alignment: .leading, spacing: 0) {
                // Top Bar: [Looks Rounded Square]   [Leica Red Script Dot]   [Profile Rounded Square]
                HStack {
                    LeicaTopSquareButton(size: 44) {
                        showLooksLibrary = true
                    } content: {
                        LeicaLooksIcon(size: 20, color: .white)
                    }

                    Spacer()

                    LeicaRedDotLogo(size: 44)

                    Spacer()

                    LeicaTopSquareButton(size: 44) {
                        showSettings = true
                    } content: {
                        Image(systemName: "person")
                            .font(.system(size: 18, weight: .light))
                            .foregroundColor(.white)
                    }
                }
                .padding(.horizontal, 18)
                .padding(.top, 10)
                .padding(.bottom, 22)

                // Horizontal Camera Card Strip (exact 1_图库首页.jpg proportions + right peek card)
                GeometryReader { geo in
                    let cardW = geo.size.width - 44
                    ScrollView(.horizontal, showsIndicators: false) {
                        HStack(spacing: 12) {
                            // Card 1: LEICA M11
                            Button {
                                withAnimation(.easeInOut(duration: 0.25)) {
                                    showCameraSheet = true
                                }
                            } label: {
                                HStack(spacing: 14) {
                                    LeicaM11HeroImage(width: 96)
                                        .padding(.leading, 4)

                                    VStack(alignment: .leading, spacing: 4) {
                                        Text("LEICA M11")
                                            .font(.system(size: 16.5, weight: .semibold))
                                            .tracking(0.4)
                                            .foregroundColor(.white)
                                        Text(sync.connectionStatusText)
                                            .font(.system(size: 13.5, weight: .regular))
                                            .foregroundColor(Color(hex: "7E7E84"))
                                            .lineLimit(1)
                                    }

                                    Spacer(minLength: 4)

                                    HStack(spacing: 12) {
                                        LeicaBatteryBarsIcon(
                                            percent: sync.isConnected ? sync.cameraInfo.battery : 82,
                                            activeColor: Color(hex: "7E7E84")
                                        )
                                        Image(systemName: "ellipsis")
                                            .font(.system(size: 15, weight: .semibold))
                                            .foregroundColor(.white)
                                    }
                                    .padding(.trailing, 4)
                                }
                                .padding(.horizontal, 14)
                                .frame(width: cardW, height: 108)
                                .background(Color(hex: "161618"), in: RoundedRectangle(cornerRadius: 18, style: .continuous))
                            }
                            .buttonStyle(.plain)

                            // Card 2: Phone Time & GPS Sync quick card (peeks cleanly on right edge)
                            Button {
                                Task { await sync.syncPhoneGeoToCamera(manual: true) }
                            } label: {
                                HStack(spacing: 14) {
                                    Image(systemName: "location.circle")
                                        .font(.system(size: 26, weight: .ultraLight))
                                        .foregroundColor(sync.isConnected ? .white : .white.opacity(0.65))
                                        .frame(width: 48)
                                    VStack(alignment: .leading, spacing: 4) {
                                        Text("时间与定位")
                                            .font(.system(size: 15, weight: .semibold))
                                            .foregroundColor(.white)
                                        Text(sync.lastGeoSyncSummary)
                                            .font(.system(size: 12.5))
                                            .foregroundColor(Color(hex: "7E7E84"))
                                            .lineLimit(1)
                                    }
                                    Spacer()
                                }
                                .padding(.horizontal, 16)
                                .frame(width: cardW, height: 108)
                                .background(Color(hex: "161618"), in: RoundedRectangle(cornerRadius: 18, style: .continuous))
                            }
                            .buttonStyle(.plain)
                        }
                        .padding(.horizontal, 16)
                    }
                }
                .frame(height: 108)

                // Exact Two-Dash Carousel Indicator (— —)
                HStack(spacing: 6) {
                    Capsule()
                        .fill(Color.white)
                        .frame(width: 11, height: 2.5)
                    Capsule()
                        .fill(Color.white.opacity(0.24))
                        .frame(width: 11, height: 2.5)
                }
                .frame(maxWidth: .infinity)
                .padding(.top, 14)
                .padding(.bottom, 18)

                // "我的图库" Title + Live Total Count
                let displayPhotos = sync.filteredPhotos(for: selectedFilter)
                let totalCount = selectedFilter == .all
                    ? max(displayPhotos.count, sync.cameraTotalCount)
                    : (selectedFilter == .film && groupFilmByRoll && !sync.cameraRolls.isEmpty
                       ? sync.cameraRolls.reduce(0) { $0 + $1.count }
                       : displayPhotos.count)

                HStack(alignment: .firstTextBaseline) {
                    Text("我的图库")
                        .font(.system(size: 27, weight: .light))
                        .foregroundColor(.white)
                    Spacer()
                    if selectedFilter == .film && !sync.cameraRolls.isEmpty {
                        Button {
                            withAnimation(.easeInOut(duration: 0.2)) { groupFilmByRoll.toggle() }
                        } label: {
                            Text(groupFilmByRoll ? "平铺单张" : "按卷分组")
                                .font(.system(size: 12, weight: .medium))
                                .foregroundColor(Color(hex: "B8BCC4"))
                                .padding(.horizontal, 10)
                                .padding(.vertical, 5)
                                .background(Color(hex: "181A1E"), in: Capsule())
                                .overlay(Capsule().stroke(Color.white.opacity(0.14), lineWidth: 0.8))
                        }
                        .buttonStyle(.plain)
                    } else if totalCount > 0 {
                        Text("\(totalCount) 张")
                            .font(.system(size: 13, weight: .regular))
                            .foregroundColor(Color(hex: "7E7E84"))
                    }
                }
                .padding(.horizontal, 16)
                .padding(.bottom, 12)

                // Minimalist Leica Gallery Filter Pill Bar (全部 / 原片 / 胶卷 / 收藏 / 已下载)
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(spacing: 8) {
                        ForEach(GalleryFilter.allCases) { f in
                            let on = (selectedFilter == f)
                            Button {
                                withAnimation(.easeInOut(duration: 0.18)) {
                                    selectedFilter = f
                                }
                            } label: {
                                HStack(spacing: 5) {
                                    Text(f.rawValue)
                                        .font(.system(size: 13, weight: on ? .semibold : .regular))
                                    if f == .film && !sync.cameraRolls.isEmpty {
                                        Text("\(sync.cameraRolls.count)卷")
                                            .font(.system(size: 10.5, weight: .medium, design: .monospaced))
                                            .foregroundColor(on ? Color.black.opacity(0.75) : Color(hex: "7E7E84"))
                                    } else if f == .favorites && !sync.favoriteIDs.isEmpty {
                                        Text("\(sync.favoriteIDs.count)")
                                            .font(.system(size: 10.5, weight: .medium, design: .monospaced))
                                            .foregroundColor(on ? Color.black.opacity(0.75) : Color(hex: "7E7E84"))
                                    }
                                }
                                .foregroundColor(on ? .black : Color(hex: "C2C6CE"))
                                .padding(.horizontal, 13)
                                .frame(height: 30)
                                .background(on ? Color.white : Color(hex: "16171A"), in: Capsule())
                                .overlay(
                                    Capsule().stroke(on ? Color.white : Color.white.opacity(0.10), lineWidth: 0.8)
                                )
                            }
                            .buttonStyle(.plain)
                        }
                    }
                    .padding(.horizontal, 16)
                }
                .padding(.bottom, 14)

                // Film Roll Grouped Card View (when 胶卷 selected & rolls available)
                if selectedFilter == .film && groupFilmByRoll && !sync.cameraRolls.isEmpty {
                    LazyVGrid(columns: rollColumns, spacing: 10) {
                        ForEach(sync.cameraRolls) { roll in
                            Button {
                                activeRoll = roll
                            } label: {
                                filmRollCard(roll)
                            }
                            .buttonStyle(.plain)
                        }
                    }
                    .padding(.horizontal, 14)
                    .padding(.bottom, 28)
                } else if displayPhotos.isEmpty {
                    VStack(spacing: 10) {
                        Text(emptyFilterTitle)
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "7E7E84"))
                        Text(emptyFilterSubtitle)
                            .font(.system(size: 12.5))
                            .foregroundColor(Color(hex: "58585E"))
                    }
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 64)
                } else {
                    LazyVGrid(columns: gridColumns, spacing: 2) {
                        ForEach(Array(displayPhotos.enumerated()), id: \.element.id) { idx, item in
                            Button {
                                detailPayload = DetailViewerPayload(photos: displayPhotos, initialIndex: idx)
                            } label: {
                                Color.clear
                                    .aspectRatio(1, contentMode: .fit)
                                    .overlay(GalleryThumbnailImage(photo: item))
                                    .overlay(alignment: .bottomLeading) {
                                        if item.roll > 0 {
                                            Text(String(format: "R%03d", item.roll))
                                                .font(.system(size: 9, weight: .semibold, design: .monospaced))
                                                .foregroundColor(.white)
                                                .padding(.horizontal, 5)
                                                .padding(.vertical, 2)
                                                .background(Color.black.opacity(0.62), in: RoundedRectangle(cornerRadius: 3))
                                                .padding(4)
                                        }
                                    }
                                    .overlay(alignment: .topTrailing) {
                                        if sync.isFavorite(item.id) {
                                            Image(systemName: "star.fill")
                                                .font(.system(size: 10))
                                                .foregroundColor(.leicaRed)
                                                .shadow(color: .black.opacity(0.8), radius: 2)
                                                .padding(5)
                                        }
                                    }
                                    .clipped()
                            }
                            .buttonStyle(.plain)
                            .onAppear {
                                let canPaginate = (selectedFilter == .all || selectedFilter == .camera || selectedFilter == .film)
                                if canPaginate && idx >= displayPhotos.count - 30 && sync.hasMoreCameraPhotos {
                                    Task { await sync.loadMoreCameraPhotos() }
                                }
                            }
                        }
                    }

                    let canPaginate = (selectedFilter == .all || selectedFilter == .camera || selectedFilter == .film)
                    if canPaginate && (sync.hasMoreCameraPhotos || sync.isLoadingMorePhotos) {
                        HStack(spacing: 8) {
                            ProgressView().tint(.white)
                            Text("正在加载更多照片（\(sync.cameraPhotos.count) / \(max(sync.cameraPhotos.count, sync.cameraTotalCount))）")
                                .font(.system(size: 12.5))
                                .foregroundColor(Color(hex: "8E8E93"))
                        }
                        .frame(maxWidth: .infinity)
                        .padding(.vertical, 22)
                        .onAppear {
                            Task { await sync.loadMoreCameraPhotos() }
                        }
                    }
                }
            }
        }
    }

    private var emptyFilterTitle: String {
        switch selectedFilter {
        case .all: return "暂无照片"
        case .camera: return "暂无相机原片"
        case .film: return "暂无已冲洗胶卷"
        case .favorites: return "暂无收藏照片"
        case .downloaded: return "暂无本地已下载照片"
        }
    }

    private var emptyFilterSubtitle: String {
        switch selectedFilter {
        case .favorites: return "在大图浏览时点击星标即可收藏照片"
        case .downloaded: return "连接相机并下载照片后即可离线浏览"
        default: return "连接至 \(sync.cameraInfo.ssid) 即可自动同步相机照片"
        }
    }

    private func filmRollCard(_ roll: FilmRollSummary) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            ZStack(alignment: .topLeading) {
                Color(hex: "181A1E")
                    .aspectRatio(4 / 3, contentMode: .fit)
                    .overlay {
                        CachedRemoteImage(url: sync.client.thumbnailURL(for: roll.cover))
                    }
                    .clipped()

                HStack {
                    Text(String(format: "R%03d", roll.roll))
                        .font(.system(size: 10.5, weight: .bold, design: .monospaced))
                        .foregroundColor(.white)
                        .padding(.horizontal, 7)
                        .padding(.vertical, 3)
                        .background(Color.black.opacity(0.72), in: RoundedRectangle(cornerRadius: 5))
                    Spacer()
                    Text("\(roll.count) 张")
                        .font(.system(size: 10.5, weight: .medium))
                        .foregroundColor(.white)
                        .padding(.horizontal, 7)
                        .padding(.vertical, 3)
                        .background(Color.black.opacity(0.72), in: RoundedRectangle(cornerRadius: 5))
                }
                .padding(8)
            }

            VStack(alignment: .leading, spacing: 3) {
                Text(roll.film.isEmpty ? "35mm 暗房胶卷" : roll.film)
                    .font(.system(size: 13.5, weight: .semibold))
                    .foregroundColor(.white)
                    .lineLimit(1)
                Text(roll.date.isEmpty ? (roll.lens.isEmpty ? "100MFILM" : roll.lens) : roll.date)
                    .font(.system(size: 11))
                    .foregroundColor(Color(hex: "7E848C"))
                    .lineLimit(1)
            }
            .padding(.horizontal, 10)
            .padding(.vertical, 9)
        }
        .background(Color(hex: "14161A"), in: RoundedRectangle(cornerRadius: 12, style: .continuous))
        .overlay(
            RoundedRectangle(cornerRadius: 12, style: .continuous)
                .stroke(Color.white.opacity(0.10), lineWidth: 0.8)
        )
    }
}

/// Per-Roll Archive Sheet showing every frame in a developed M-Film roll + One-Tap Roll Download
struct FilmRollDetailSheet: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    let roll: FilmRollSummary

    @State private var rollPhotos: [CameraPhoto] = []
    @State private var isLoading: Bool = true
    @State private var detailPayload: DetailViewerPayload? = nil

    private let gridColumns = Array(repeating: GridItem(.flexible(), spacing: 2), count: 3)

    private var displayLocalPhotos: [LocalPhoto] {
        rollPhotos.map { cp in
            if let existing = sync.localPhotos.first(where: { $0.id == cp.id }) {
                return existing
            }
            return LocalPhoto(
                id: cp.id, name: cp.name, localFilename: "", size: cp.size,
                roll: cp.roll, film: cp.film, date: cp.date, lens: cp.lens,
                rawRemotePath: cp.raw, savedToApplePhotos: false,
                isFavorite: sync.isFavorite(cp.id), downloadedAt: .distantPast, exif: nil
            )
        }
    }

    var body: some View {
        NavigationStack {
            ScrollView(showsIndicators: false) {
                VStack(alignment: .leading, spacing: 14) {
                    // Roll Header Card
                    HStack(spacing: 14) {
                        VStack(alignment: .leading, spacing: 4) {
                            HStack(spacing: 8) {
                                Text(String(format: "ROLL %03d", roll.roll))
                                    .font(.system(size: 11, weight: .bold, design: .monospaced))
                                    .foregroundColor(.white)
                                    .padding(.horizontal, 7)
                                    .padding(.vertical, 3)
                                    .background(Color(hex: "262A32"), in: RoundedRectangle(cornerRadius: 4))
                                Text("\(max(roll.count, rollPhotos.count)) 张")
                                    .font(.system(size: 12))
                                    .foregroundColor(Color(hex: "8E8E93"))
                            }
                            Text(roll.film.isEmpty ? "暗房冲扫胶卷" : roll.film)
                                .font(.system(size: 20, weight: .semibold))
                                .foregroundColor(.white)
                            if !roll.lens.isEmpty || !roll.date.isEmpty {
                                Text([roll.lens, roll.date].filter { !$0.isEmpty }.joined(separator: " · "))
                                    .font(.system(size: 12))
                                    .foregroundColor(Color(hex: "8E8E93"))
                                    .lineLimit(1)
                            }
                        }

                        Spacer()

                        Button {
                            let missing = rollPhotos.filter { !sync.isDownloaded($0.id) }
                            if !missing.isEmpty {
                                sync.enqueueBackgroundDownloads(missing)
                                sync.showToast("开始整卷下载 \(missing.count) 张")
                            } else {
                                sync.showToast("本卷照片已全部同步到手机")
                            }
                        } label: {
                            HStack(spacing: 5) {
                                Image(systemName: "arrow.down.circle.fill")
                                    .font(.system(size: 13))
                                Text("整卷下载")
                                    .font(.system(size: 13, weight: .semibold))
                            }
                            .foregroundColor(.white)
                            .padding(.horizontal, 14)
                            .frame(height: 36)
                            .background(Color.leicaRed, in: Capsule())
                        }
                        .buttonStyle(.plain)
                        .disabled(rollPhotos.isEmpty)
                    }
                    .padding(.horizontal, 16)
                    .padding(.top, 12)

                    if isLoading {
                        HStack(spacing: 8) {
                            ProgressView().tint(.white)
                            Text("正在读取整卷照片...")
                                .font(.system(size: 13))
                                .foregroundColor(Color(hex: "8E8E93"))
                        }
                        .frame(maxWidth: .infinity)
                        .padding(.vertical, 48)
                    } else if rollPhotos.isEmpty {
                        Text("未读取到本卷照片，请确认已连接相机 Wi-Fi")
                            .font(.system(size: 13.5))
                            .foregroundColor(Color(hex: "7E7E84"))
                            .frame(maxWidth: .infinity)
                            .padding(.vertical, 48)
                    } else {
                        let list = displayLocalPhotos
                        LazyVGrid(columns: gridColumns, spacing: 2) {
                            ForEach(Array(list.enumerated()), id: \.element.id) { idx, item in
                                Button {
                                    detailPayload = DetailViewerPayload(photos: list, initialIndex: idx)
                                } label: {
                                    Color.clear
                                        .aspectRatio(1, contentMode: .fit)
                                        .overlay(GalleryThumbnailImage(photo: item))
                                        .clipped()
                                }
                                .buttonStyle(.plain)
                            }
                        }
                    }
                }
            }
            .background(Color.black.ignoresSafeArea())
            .navigationTitle(String(format: "胶卷 R%03d", roll.roll))
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarLeading) {
                    Button { dismiss() } label: {
                        Image(systemName: "xmark")
                            .font(.system(size: 14, weight: .light))
                            .foregroundColor(.white)
                    }
                }
            }
            .fullScreenCover(item: $detailPayload) { payload in
                PhotoDetailView(photos: payload.photos, initialIndex: min(payload.initialIndex, payload.photos.count - 1))
                    .environmentObject(sync)
            }
        }
        .preferredColorScheme(.dark)
        .task {
            isLoading = true
            rollPhotos = await sync.fetchPhotosForRoll(roll.roll)
            isLoading = false
        }
    }
}

/// 1:1 Recreation of Official Leica FOTOS Connected Camera & Transfer Sheet (3_传图.jpg)
/// Includes Multi-Select Download & One-Tap Phone Time/GPS Sync (zero camera Looks transfer UI)
struct CameraTransferSheetView: View {
    @EnvironmentObject var sync: BackgroundSyncManager

    var onCollapse: () -> Void
    var onOpenSettings: () -> Void
    var onSelectPhoto: ([LocalPhoto], Int) -> Void

    @State private var isSelecting: Bool = false
    @State private var selectedIDs: Set<String> = []

    private let gridColumns = Array(repeating: GridItem(.flexible(), spacing: 2), count: 3)

    var body: some View {
        VStack(spacing: 0) {
            // Top Thin Download Progress Bar (exact 3_传图.jpg top strip)
            if sync.isTransferring && sync.transferTotalCount > 0 {
                VStack(spacing: 10) {
                    HStack {
                        let current = min(sync.transferDoneCount + 1, sync.transferTotalCount)
                        Text("正在下载第 \(current) / \(sync.transferTotalCount) 张")
                            .font(.system(size: 14, weight: .regular))
                            .foregroundColor(Color(hex: "E2E2E6"))
                        Spacer()
                        Button("取消") {
                            sync.cancelAllTransfers()
                        }
                        .font(.system(size: 14, weight: .regular))
                        .foregroundColor(.white)
                    }
                    .padding(.horizontal, 18)

                    GeometryReader { geo in
                        let frac = max(0.06, min(1.0, CGFloat(sync.transferDoneCount) / CGFloat(max(1, sync.transferTotalCount))))
                        ZStack(alignment: .leading) {
                            Rectangle()
                                .fill(Color.white.opacity(0.14))
                            Rectangle()
                                .fill(Color.leicaRed)
                                .frame(width: geo.size.width * frac)
                        }
                    }
                    .frame(height: 2.5)
                    .padding(.horizontal, 16)
                }
                .padding(.top, 10)
                .padding(.bottom, 14)
                .background(Color.black)
            }

            // Main Dark Camera Transfer Sheet (#161618 rounded top corners, exact 3_传图.jpg)
            ScrollView(showsIndicators: false) {
                VStack(spacing: 0) {
                    // Header: Centered DISCONNECT Outlined Button + Top-Right Collapse Chevron Square
                    ZStack {
                        Button {
                            if sync.isConnected {
                                sync.disconnectManually()
                            } else {
                                sync.connectManually()
                            }
                        } label: {
                            HStack(spacing: 8) {
                                Text(sync.isConnected ? "断开连接" : "连接相机")
                                    .font(.system(size: 12.5, weight: .medium))
                                    .tracking(0.8)
                                    .foregroundColor(.white)
                                Image(systemName: sync.isConnected ? "camera.badge.ellipsis" : "wifi")
                                    .font(.system(size: 14, weight: .light))
                                    .foregroundColor(.white)
                            }
                            .padding(.horizontal, 16)
                            .frame(height: 40)
                            .overlay(
                                RoundedRectangle(cornerRadius: 10, style: .continuous)
                                    .stroke(Color.white.opacity(0.22), lineWidth: 1)
                            )
                        }
                        .buttonStyle(.plain)

                        HStack {
                            Spacer()
                            LeicaTopSquareButton(size: 40, action: onCollapse) {
                                Image(systemName: "chevron.down")
                                    .font(.system(size: 14, weight: .light))
                                    .foregroundColor(.white)
                            }
                        }
                    }
                    .padding(.horizontal, 16)
                    .padding(.top, 18)

                    // Center Large Photorealistic LEICA M11 Body
                    LeicaM11HeroImage(width: 190)
                        .padding(.top, 20)

                    // LEICA M11 + 92% [|||||]
                    VStack(spacing: 6) {
                        Text("LEICA M11")
                            .font(.system(size: 19, weight: .semibold))
                            .tracking(0.6)
                            .foregroundColor(.white)
                        HStack(spacing: 7) {
                            Text("\(sync.cameraInfo.battery)%")
                                .font(.system(size: 14, weight: .regular))
                                .foregroundColor(Color(hex: "8E8E93"))
                            LeicaBatteryBarsIcon(percent: sync.cameraInfo.battery, activeColor: Color(hex: "8E8E93"))
                        }
                    }
                    .padding(.top, 14)

                    // 3 Minimalist Icon-Only Dark Action Buttons (Settings | Time+GPS Sync | Multi-Select Batch)
                    HStack(spacing: 10) {
                        // Left: Camera Settings & Auto-Sync
                        Button(action: onOpenSettings) {
                            LeicaCameraGearGlyph()
                                .frame(maxWidth: .infinity)
                                .frame(height: 54)
                                .background(Color(hex: "222225"), in: RoundedRectangle(cornerRadius: 14, style: .continuous))
                        }
                        .buttonStyle(.plain)

                        // Center: Sync Phone Time & GPS to Camera
                        Button {
                            Task { await sync.syncPhoneGeoToCamera(manual: true) }
                        } label: {
                            Image(systemName: "location.north.circle")
                                .font(.system(size: 22, weight: .light))
                                .foregroundColor(.white)
                                .frame(maxWidth: .infinity)
                                .frame(height: 54)
                                .background(Color(hex: "222225"), in: RoundedRectangle(cornerRadius: 14, style: .continuous))
                        }
                        .buttonStyle(.plain)

                        // Right: Toggle Real Multi-Select Batch Download Mode
                        Button {
                            withAnimation(.easeInOut(duration: 0.2)) {
                                isSelecting.toggle()
                                if !isSelecting { selectedIDs.removeAll() }
                            }
                        } label: {
                            LeicaBatchDownloadGlyph()
                                .frame(maxWidth: .infinity)
                                .frame(height: 54)
                                .background(
                                    isSelecting ? Color(hex: "2E3036") : Color(hex: "222225"),
                                    in: RoundedRectangle(cornerRadius: 14, style: .continuous)
                                )
                                .overlay(
                                    RoundedRectangle(cornerRadius: 14, style: .continuous)
                                        .stroke(isSelecting ? Color.white.opacity(0.45) : Color.clear, lineWidth: 1)
                                )
                        }
                        .buttonStyle(.plain)
                    }
                    .padding(.horizontal, 16)
                    .padding(.top, 18)
                    .padding(.bottom, isSelecting ? 10 : 18)

                    // Multi-Select Action Bar
                    if isSelecting {
                        HStack(spacing: 8) {
                            Text("已选 \(selectedIDs.count) 张")
                                .font(.system(size: 13, weight: .medium))
                                .foregroundColor(.white)
                            Spacer()
                            Button("全部下载") {
                                let missing = sync.cameraPhotos.filter { !sync.isDownloaded($0.id) }
                                if !missing.isEmpty {
                                    sync.enqueueBackgroundDownloads(missing)
                                } else {
                                    sync.showToast("已加载照片全部已同步")
                                }
                                selectedIDs.removeAll()
                                isSelecting = false
                            }
                            .font(.system(size: 12.5, weight: .medium))
                            .foregroundColor(Color(hex: "D0D4DC"))
                            .padding(.horizontal, 10)
                            .frame(height: 30)
                            .background(Color(hex: "24262C"), in: Capsule())

                            Button("下载所选") {
                                let picks = sync.cameraPhotos.filter { selectedIDs.contains($0.id) }
                                if !picks.isEmpty {
                                    sync.enqueueBackgroundDownloads(picks)
                                    selectedIDs.removeAll()
                                    isSelecting = false
                                } else {
                                    sync.showToast("请先勾选要下载的照片")
                                }
                            }
                            .font(.system(size: 12.5, weight: .semibold))
                            .foregroundColor(.white)
                            .padding(.horizontal, 12)
                            .frame(height: 30)
                            .background(selectedIDs.isEmpty ? Color(hex: "3A3A40") : Color.leicaRed, in: Capsule())

                            Button("取消") {
                                selectedIDs.removeAll()
                                isSelecting = false
                            }
                            .font(.system(size: 12.5))
                            .foregroundColor(Color(hex: "8E8E93"))
                        }
                        .padding(.horizontal, 16)
                        .padding(.bottom, 12)
                    }

                    // Camera SD Photo Grid right inside the sheet (exact 3_传图.jpg)
                    if !sync.localPhotos.isEmpty && sync.cameraPhotos.isEmpty {
                        LazyVGrid(columns: gridColumns, spacing: 2) {
                            ForEach(Array(sync.localPhotos.enumerated()), id: \.element.id) { idx, item in
                                Button { onSelectPhoto(sync.localPhotos, idx) } label: {
                                    Color.clear
                                        .aspectRatio(1, contentMode: .fit)
                                        .overlay(LocalThumbnailImage(url: sync.localFileURL(for: item)))
                                        .clipped()
                                }
                                .buttonStyle(.plain)
                            }
                        }
                    } else {
                        LazyVGrid(columns: gridColumns, spacing: 2) {
                            ForEach(Array(sync.cameraPhotos.enumerated()), id: \.element.id) { idx, item in
                                cameraPhotoTile(item)
                                    .onAppear {
                                        if idx >= sync.cameraPhotos.count - 30 && sync.hasMoreCameraPhotos {
                                            Task { await sync.loadMoreCameraPhotos() }
                                        }
                                    }
                            }
                        }

                        if sync.hasMoreCameraPhotos || sync.isLoadingMorePhotos {
                            HStack(spacing: 8) {
                                ProgressView().tint(.white)
                                Text("正在加载更多照片（\(sync.cameraPhotos.count) / \(max(sync.cameraPhotos.count, sync.cameraTotalCount))）")
                                    .font(.system(size: 12.5))
                                    .foregroundColor(Color(hex: "8E8E93"))
                            }
                            .frame(maxWidth: .infinity)
                            .padding(.vertical, 22)
                            .onAppear {
                                Task { await sync.loadMoreCameraPhotos() }
                            }
                        }
                    }
                }
            }
            .background(
                Color(hex: "141416")
                    .clipShape(UnevenRoundedRectangle(topLeadingRadius: 18, bottomLeadingRadius: 0, bottomTrailingRadius: 0, topTrailingRadius: 18))
                    .ignoresSafeArea(edges: .bottom)
            )
            .padding(.horizontal, 6)
        }
        .background(Color.black.ignoresSafeArea())
    }

    @ViewBuilder
    private func cameraPhotoTile(_ item: CameraPhoto) -> some View {
        let localMatch = sync.localPhotos.first(where: { $0.id == item.id })
        let isPicked = selectedIDs.contains(item.id)
        Button {
            if isSelecting {
                if isPicked { selectedIDs.remove(item.id) } else { selectedIDs.insert(item.id) }
            } else {
                let all = sync.allDisplayPhotos
                if let dispIdx = all.firstIndex(where: { $0.id == item.id }) {
                    onSelectPhoto(all, dispIdx)
                } else {
                    sync.enqueueBackgroundDownloads([item])
                }
            }
        } label: {
            Color.clear
                .aspectRatio(1, contentMode: .fit)
                .overlay {
                    if let local = localMatch, sync.hasLocalFile(for: local) {
                        LocalThumbnailImage(url: sync.localFileURL(for: local))
                    } else {
                        CachedRemoteImage(url: sync.client.thumbnailURL(for: item.id))
                    }
                }
                .overlay(alignment: .topTrailing) {
                    if isSelecting {
                        ZStack {
                            Circle()
                                .fill(isPicked ? Color.leicaRed : Color.black.opacity(0.45))
                                .frame(width: 22, height: 22)
                            Circle()
                                .stroke(Color.white.opacity(isPicked ? 1.0 : 0.75), lineWidth: 1.4)
                                .frame(width: 22, height: 22)
                            if isPicked {
                                Image(systemName: "checkmark")
                                    .font(.system(size: 11, weight: .bold))
                                    .foregroundColor(.white)
                            }
                        }
                        .padding(6)
                    } else if localMatch != nil {
                        Image(systemName: "checkmark.circle.fill")
                            .font(.system(size: 12))
                            .foregroundColor(.white.opacity(0.85))
                            .shadow(color: .black.opacity(0.75), radius: 2)
                            .padding(5)
                    }
                }
                .overlay {
                    if isSelecting && isPicked {
                        Rectangle().stroke(Color.leicaRed, lineWidth: 2.5)
                    }
                }
                .clipped()
        }
        .buttonStyle(.plain)
    }
}
