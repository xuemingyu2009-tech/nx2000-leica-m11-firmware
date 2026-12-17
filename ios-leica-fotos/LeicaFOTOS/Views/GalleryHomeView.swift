import SwiftUI

/// 1:1 Recreation of Official Leica FOTOS Home Screen (1_图库首页.jpg)
/// + Connected Camera Transfer Sheet (3_传图.jpg)
struct GalleryHomeView: View {
    @EnvironmentObject var sync: BackgroundSyncManager

    @State private var showCameraSheet: Bool
    @State private var showLooksLibrary: Bool = false
    @State private var showSettings: Bool = false
    @State private var selectedLocalIndex: Int? = nil
    @State private var carouselPage: Int = 0

    init(initiallyExpandedCamera: Bool = false) {
        self._showCameraSheet = State(initialValue: initiallyExpandedCamera)
    }

    private let gridColumns = Array(repeating: GridItem(.flexible(), spacing: 2), count: 3)

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()

            if showCameraSheet {
                CameraTransferSheetView(
                    onCollapse: { withAnimation(.easeInOut(duration: 0.25)) { showCameraSheet = false } },
                    onOpenSettings: { showSettings = true },
                    onOpenLooks: { showLooksLibrary = true },
                    onSelectPhoto: { idx in selectedLocalIndex = idx }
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
        .fullScreenCover(isPresented: Binding(
            get: { selectedLocalIndex != nil },
            set: { if !$0 { selectedLocalIndex = nil } }
        )) {
            if let idx = selectedLocalIndex, !sync.localPhotos.isEmpty {
                PhotoDetailView(photos: sync.localPhotos, initialIndex: min(idx, sync.localPhotos.count - 1))
                    .environmentObject(sync)
            }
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
                                        Text(sync.isConnected ? "Connected" : "Not connected")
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

                            // Card 2: Silent Wi-Fi Sync quick card (peeks cleanly on right edge like 1_图库首页.jpg)
                            Button {
                                showSettings = true
                            } label: {
                                HStack(spacing: 14) {
                                    Image(systemName: "arrow.down.circle")
                                        .font(.system(size: 26, weight: .ultraLight))
                                        .foregroundColor(.white.opacity(0.85))
                                        .frame(width: 48)
                                    VStack(alignment: .leading, spacing: 4) {
                                        Text("AUTO-SYNC")
                                            .font(.system(size: 15, weight: .semibold))
                                            .foregroundColor(.white)
                                        Text(sync.cameraInfo.ssid)
                                            .font(.system(size: 13))
                                            .foregroundColor(Color(hex: "7E7E84"))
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
                .padding(.bottom, 22)

                // "Your Gallery" Title (exact 1_图库首页.jpg typography)
                Text("Your Gallery")
                    .font(.system(size: 27, weight: .light))
                    .foregroundColor(.white)
                    .padding(.horizontal, 16)
                    .padding(.bottom, 16)

                // Clean Edge-to-Edge 3-Column Square Grid (2pt hairline black spacing)
                if sync.localPhotos.isEmpty {
                    VStack(spacing: 10) {
                        Text("No photos yet")
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "7E7E84"))
                        Text("Connect to \(sync.cameraInfo.ssid) to sync photos automatically")
                            .font(.system(size: 12.5))
                            .foregroundColor(Color(hex: "58585E"))
                    }
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 64)
                } else {
                    LazyVGrid(columns: gridColumns, spacing: 2) {
                        ForEach(Array(sync.localPhotos.enumerated()), id: \.element.id) { idx, item in
                            Button {
                                selectedLocalIndex = idx
                            } label: {
                                Color.clear
                                    .aspectRatio(1, contentMode: .fit)
                                    .overlay(LocalThumbnailImage(url: sync.localFileURL(for: item)))
                                    .clipped()
                            }
                            .buttonStyle(.plain)
                        }
                    }
                }
            }
        }
    }
}

/// 1:1 Recreation of Official Leica FOTOS Connected Camera & Transfer Sheet (3_传图.jpg)
struct CameraTransferSheetView: View {
    @EnvironmentObject var sync: BackgroundSyncManager

    var onCollapse: () -> Void
    var onOpenSettings: () -> Void
    var onOpenLooks: () -> Void
    var onSelectPhoto: (Int) -> Void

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
                        Text("Downloading \(current) of \(sync.transferTotalCount)")
                            .font(.system(size: 14, weight: .regular))
                            .foregroundColor(Color(hex: "E2E2E6"))
                        Spacer()
                        Button("Cancel") {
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
                                sync.cancelAllTransfers()
                                sync.isConnected = false
                            } else {
                                Task { await sync.refreshAll(manual: true) }
                            }
                        } label: {
                            HStack(spacing: 8) {
                                Text(sync.isConnected ? "DISCONNECT" : "CONNECT")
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

                    // 3 Minimalist Icon-Only Dark Action Buttons (exact 3_传图.jpg geometry)
                    HStack(spacing: 10) {
                        // Left: Camera Settings & Auto-Sync
                        Button(action: onOpenSettings) {
                            LeicaCameraGearGlyph()
                                .frame(maxWidth: .infinity)
                                .frame(height: 54)
                                .background(Color(hex: "222225"), in: RoundedRectangle(cornerRadius: 14, style: .continuous))
                        }
                        .buttonStyle(.plain)

                        // Center: Leica Looks Studio & Camera Transfer
                        Button(action: onOpenLooks) {
                            LeicaShutterGlyph()
                                .frame(maxWidth: .infinity)
                                .frame(height: 54)
                                .background(Color(hex: "222225"), in: RoundedRectangle(cornerRadius: 14, style: .continuous))
                        }
                        .buttonStyle(.plain)

                        // Right: Batch Download / Multi-Select SD Photos
                        Button {
                            if isSelecting {
                                let picks = sync.cameraPhotos.filter { selectedIDs.contains($0.id) }
                                if !picks.isEmpty { sync.enqueueBackgroundDownloads(picks) }
                                selectedIDs.removeAll()
                                isSelecting = false
                            } else {
                                let missing = sync.cameraPhotos.filter { !sync.isDownloaded($0.id) }
                                if !missing.isEmpty {
                                    sync.enqueueBackgroundDownloads(missing)
                                } else {
                                    sync.showToast("All photos synced")
                                }
                            }
                        } label: {
                            LeicaBatchDownloadGlyph()
                                .frame(maxWidth: .infinity)
                                .frame(height: 54)
                                .background(Color(hex: "222225"), in: RoundedRectangle(cornerRadius: 14, style: .continuous))
                        }
                        .buttonStyle(.plain)
                    }
                    .padding(.horizontal, 16)
                    .padding(.top, 18)
                    .padding(.bottom, 18)

                    // Camera SD Photo Grid right inside the sheet (exact 3_传图.jpg)
                    if !sync.localPhotos.isEmpty && sync.cameraPhotos.isEmpty {
                        // Fallback preview when offline
                        LazyVGrid(columns: gridColumns, spacing: 2) {
                            ForEach(Array(sync.localPhotos.enumerated()), id: \.element.id) { idx, item in
                                Button { onSelectPhoto(idx) } label: {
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
                            ForEach(sync.cameraPhotos) { item in
                                cameraPhotoTile(item)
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
        Button {
            if let localIdx = sync.localPhotos.firstIndex(where: { $0.id == item.id }) {
                onSelectPhoto(localIdx)
            } else {
                sync.enqueueBackgroundDownloads([item])
            }
        } label: {
            Color.clear
                .aspectRatio(1, contentMode: .fit)
                .overlay {
                    if let local = localMatch {
                        LocalThumbnailImage(url: sync.localFileURL(for: local))
                    } else {
                        CachedRemoteImage(url: sync.client.thumbnailURL(for: item.id))
                    }
                }
                .clipped()
        }
        .buttonStyle(.plain)
    }
}
