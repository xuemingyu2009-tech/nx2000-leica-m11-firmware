import SwiftUI
import MapKit

/// Full-screen Leica FOTOS Photo Viewer with bottom Filmstrip (4_胶片条.jpg)
/// & Official Leica M11-P EXIF + Dark Map Info Sheet (5_照片信息.jpg).
struct PhotoDetailView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    let photos: [LocalPhoto]
    @State var currentIndex: Int
    @State private var showInfoSheet: Bool = false
    @State private var showEditor: Bool = false
    @State private var zoomScale: CGFloat = 1.0

    init(photos: [LocalPhoto], initialIndex: Int) {
        self.photos = photos
        self._currentIndex = State(initialValue: min(max(0, initialIndex), max(0, photos.count - 1)))
    }

    private var currentPhoto: LocalPhoto? {
        guard currentIndex >= 0 && currentIndex < photos.count else { return nil }
        return photos[currentIndex]
    }

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()

            if let photo = currentPhoto {
                VStack(spacing: 0) {
                    // Top Bar
                    HStack {
                        Button { dismiss() } label: {
                            Image(systemName: "xmark")
                                .font(.system(size: 16, weight: .semibold))
                                .foregroundColor(.white)
                                .frame(width: 36, height: 36)
                                .background(Color.white.opacity(0.12), in: Circle())
                        }
                        Spacer()
                        VStack(spacing: 2) {
                            Text(photo.name)
                                .font(.system(size: 14, weight: .semibold))
                                .foregroundColor(.white)
                            Text(photo.date ?? "LEICA M11-P")
                                .font(.system(size: 11))
                                .foregroundColor(.gray)
                        }
                        Spacer()
                        Button { showInfoSheet = true } label: {
                            Image(systemName: "info.circle")
                                .font(.system(size: 18))
                                .foregroundColor(.white)
                                .frame(width: 36, height: 36)
                                .background(Color.white.opacity(0.12), in: Circle())
                        }
                    }
                    .padding(.horizontal, 16)
                    .padding(.vertical, 8)

                    // Swipeable Main Stage
                    TabView(selection: $currentIndex) {
                        ForEach(Array(photos.enumerated()), id: \.element.id) { idx, item in
                            if let ui = UIImage(contentsOfFile: sync.localFileURL(for: item).path) {
                                Image(uiImage: ui)
                                    .resizable()
                                    .scaledToFit()
                                    .scaleEffect(zoomScale)
                                    .gesture(MagnificationGesture().onChanged { zoomScale = max(1, min(4, $0)) }.onEnded { _ in withAnimation { zoomScale = 1 } })
                                    .tag(idx)
                            }
                        }
                    }
                    .tabViewStyle(.page(indexDisplayMode: .never))

                    // Authentic Leica FOTOS Scrubbable Filmstrip (4_胶片条.jpg)
                    if photos.count > 1 {
                        ScrollViewReader { proxy in
                            ScrollView(.horizontal, showsIndicators: false) {
                                HStack(spacing: 4) {
                                    ForEach(Array(photos.enumerated()), id: \.element.id) { idx, item in
                                        let active = idx == currentIndex
                                        Button {
                                            withAnimation { currentIndex = idx }
                                        } label: {
                                            LocalThumbnailImage(fileURL: sync.localFileURL(for: item))
                                                .frame(width: active ? 52 : 36, height: 48)
                                                .clipShape(RoundedRectangle(cornerRadius: 4))
                                                .overlay(
                                                    RoundedRectangle(cornerRadius: 4)
                                                        .stroke(active ? Color.leicaRed : Color.clear, lineWidth: 2)
                                                )
                                        }
                                        .id(idx)
                                    }
                                }
                                .padding(.horizontal, 16)
                            }
                            .frame(height: 56)
                            .onChange(of: currentIndex) { _, nv in
                                withAnimation { proxy.scrollTo(nv, anchor: .center) }
                            }
                        }
                    }

                    // Bottom Action Bar (matching 5_照片信息.jpg)
                    HStack(spacing: 0) {
                        Button { showEditor = true } label: {
                            HStack(spacing: 6) {
                                Image(systemName: "slider.horizontal.3")
                                Text("调色 / 滤镜")
                                    .font(.system(size: 13, weight: .semibold))
                            }
                            .foregroundColor(.white)
                            .padding(.horizontal, 16)
                            .padding(.vertical, 9)
                            .background(Color.leicaRed, in: Capsule())
                        }

                        Spacer()

                        Button {
                            if let data = try? Data(contentsOf: sync.localFileURL(for: photo)) {
                                sync.saveDataToApplePhotos(data) { ok in
                                    sync.showToast(ok ? "已保存到 iPhone 系统相册" : "请授予相册写入权限")
                                }
                            }
                        } label: {
                            Image(systemName: "square.and.arrow.down")
                                .font(.system(size: 19))
                                .foregroundColor(.white)
                                .frame(width: 44, height: 44)
                        }

                        Button { sync.toggleFavorite(photo.id) } label: {
                            Image(systemName: photo.isFavorite ? "star.fill" : "star")
                                .font(.system(size: 19))
                                .foregroundColor(photo.isFavorite ? .yellow : .white)
                                .frame(width: 44, height: 44)
                        }

                        Button { showInfoSheet = true } label: {
                            Image(systemName: "map")
                                .font(.system(size: 18))
                                .foregroundColor(.white)
                                .frame(width: 44, height: 44)
                        }
                    }
                    .padding(.horizontal, 18)
                    .padding(.vertical, 10)
                    .background(Color(hex: "0C0D10"))
                }
                .sheet(isPresented: $showInfoSheet) {
                    LeicaPhotoInfoSheet(photo: photo)
                        .presentationDetents([.medium, .large])
                        .presentationDragIndicator(.visible)
                }
                .fullScreenCover(isPresented: $showEditor) {
                    PhotoEditorView(photo: photo)
                        .environmentObject(sync)
                }
            }
        }
        .preferredColorScheme(.dark)
    }
}

/// Official Leica FOTOS Metadata & Dark GPS Map Sheet (5_照片信息.jpg)
struct LeicaPhotoInfoSheet: View {
    let photo: LocalPhoto

    var body: some View {
        ScrollView {
            VStack(spacing: 18) {
                VStack(spacing: 8) {
                    LeicaRedDotLogo(size: 38)
                    Text("LEICA M11-P")
                        .font(.system(size: 14, weight: .semibold))
                        .tracking(1.4)
                        .foregroundColor(.white)
                    Text(photo.exif?.lens.isEmpty == false ? photo.exif!.lens : (photo.lens ?? "Manual M-Mount Lens"))
                        .font(.system(size: 13))
                        .foregroundColor(.gray)
                }
                .padding(.top, 16)

                // 4-Column Exposure Bar (F | S | ISO | FL)
                HStack {
                    metricCol(val: nonEmpty(photo.exif?.aperture, "f/1.4"), label: "F")
                    metricCol(val: nonEmpty(photo.exif?.shutter, "1/250s"), label: "S")
                    metricCol(val: nonEmpty(photo.exif?.iso, "400"), label: "ISO")
                    metricCol(val: nonEmpty(photo.exif?.focal, "35mm"), label: "MM")
                }
                .padding(.horizontal, 16)

                Divider().background(Color.leicaBorder)

                // Leica Look & Content Credentials Badges (exact 5_照片信息.jpg rows)
                VStack(spacing: 12) {
                    HStack {
                        Text("LEICA LOOK")
                            .font(.system(size: 11, weight: .medium))
                            .tracking(1)
                            .foregroundColor(.gray)
                        Spacer()
                        Text((photo.film ?? "STANDARD").uppercased())
                            .font(.system(size: 12, weight: .bold))
                            .foregroundColor(.white)
                            .padding(.horizontal, 8)
                            .padding(.vertical, 3)
                            .background(Color.leicaSurface, in: RoundedRectangle(cornerRadius: 5))
                    }
                    HStack {
                        Text("CONTENT CREDENTIALS")
                            .font(.system(size: 11, weight: .medium))
                            .tracking(1)
                            .foregroundColor(.gray)
                        Spacer()
                        Label("SIGNED", systemImage: "checkmark.seal.fill")
                            .font(.system(size: 11, weight: .semibold))
                            .foregroundColor(.white)
                    }
                }
                .padding(.horizontal, 20)

                // Dark MapKit GPS Map (when ATGM336H GPS coordinates exist in EXIF!)
                if let coord = photo.exif?.coordinate {
                    let region = MKCoordinateRegion(center: coord, span: MKCoordinateSpan(latitudeDelta: 0.015, longitudeDelta: 0.015))
                    Map(initialPosition: .region(region)) {
                        Marker("拍摄地点", coordinate: coord)
                            .tint(Color.leicaRed)
                    }
                    .mapStyle(.standard(elevation: .flat, emphasis: .muted))
                    .frame(height: 156)
                    .clipShape(RoundedRectangle(cornerRadius: 12, style: .continuous))
                    .overlay(RoundedRectangle(cornerRadius: 12, style: .continuous).stroke(Color.leicaBorder, lineWidth: 0.8))
                    .padding(.horizontal, 18)

                    Text(photo.exif?.gps ?? "")
                        .font(.system(size: 11, design: .monospaced))
                        .foregroundColor(.gray)
                }

                // File Size & Format Footer
                HStack {
                    Text("\(photo.name) · \(String(format: "%.1f MB", Double(photo.size) / 1_048_576.0))")
                        .font(.system(size: 12))
                        .foregroundColor(.gray)
                    Spacer()
                    Text(photo.rawRemotePath != nil ? "JPG + SRW" : "JPG")
                        .font(.system(size: 11, weight: .bold))
                        .foregroundColor(.white)
                }
                .padding(.horizontal, 20)
                .padding(.bottom, 24)
            }
        }
        .background(Color(hex: "101216").ignoresSafeArea())
        .preferredColorScheme(.dark)
    }

    private func metricCol(val: String, label: String) -> some View {
        VStack(spacing: 4) {
            Text(val)
                .font(.system(size: 16, weight: .semibold))
                .foregroundColor(.white)
            Text(label)
                .font(.system(size: 11))
                .foregroundColor(.gray)
        }
        .frame(maxWidth: .infinity)
    }

    private func nonEmpty(_ s: String?, _ fb: String) -> String {
        guard let s, !s.isEmpty else { return fb }
        return s
    }
}

/// Remote SD Card Photo Preview & 1-Tap Download (07_Q3_单张详情与下载.jpg)
struct RemotePhotoDetailView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    let photo: CameraPhoto
    @State private var exif: PhotoEXIF? = nil

    var body: some View {
        VStack(spacing: 0) {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    HStack(spacing: 6) {
                        Text(photo.name)
                            .font(.system(size: 15, weight: .semibold))
                            .foregroundColor(.white)
                        Text(photo.hasRaw ? "JPG+RAW" : "JPG")
                            .font(.system(size: 10, weight: .bold))
                            .foregroundColor(.white)
                            .padding(.horizontal, 5)
                            .padding(.vertical, 2)
                            .background(Color.leicaSurface, in: RoundedRectangle(cornerRadius: 4))
                    }
                    Text("\(photo.formattedSize)\(photo.film != nil ? " · \(photo.film!)" : "")")
                        .font(.system(size: 12))
                        .foregroundColor(.gray)
                }
                Spacer()
                Button { dismiss() } label: {
                    Image(systemName: "xmark")
                        .font(.system(size: 16, weight: .semibold))
                        .foregroundColor(.white)
                        .frame(width: 34, height: 34)
                        .background(Color.white.opacity(0.12), in: Circle())
                }
            }
            .padding(16)

            Spacer()
            CachedRemoteImage(url: sync.client.fullFileURL(for: photo.id))
                .aspectRatio(contentMode: .fit)
                .frame(maxWidth: .infinity, maxHeight: 420)
            Spacer()

            VStack(spacing: 14) {
                LeicaRedDotLogo(size: 32)
                Text(exif?.lens.isEmpty == false ? exif!.lens : (photo.lens ?? "LEICA M11-P"))
                    .font(.system(size: 12, weight: .medium))
                    .foregroundColor(.gray)

                HStack(spacing: 10) {
                    exifPill(exif?.iso.isEmpty == false ? exif!.iso : "--", "ISO")
                    exifPill(exif?.aperture.isEmpty == false ? exif!.aperture : "--", "F")
                    exifPill(exif?.shutter.isEmpty == false ? exif!.shutter : "--", "S")
                    exifPill(exif?.focal.isEmpty == false ? exif!.focal : "--", "MM")
                }

                HStack(spacing: 10) {
                    Button {
                        sync.enqueueBackgroundDownloads([photo])
                        dismiss()
                    } label: {
                        Label("下载无损 JPG", systemImage: "arrow.down.circle.fill")
                            .font(.system(size: 14, weight: .semibold))
                            .foregroundColor(.white)
                            .frame(maxWidth: .infinity)
                            .padding(.vertical, 12)
                            .background(Color.leicaRed, in: Capsule())
                    }

                    if photo.hasRaw {
                        Button {
                            Task { await sync.downloadRawFile(for: photo) }
                        } label: {
                            Text("下载 SRW")
                                .font(.system(size: 13, weight: .semibold))
                                .foregroundColor(.white)
                                .padding(.horizontal, 16)
                                .padding(.vertical, 12)
                                .background(Color.leicaSurface, in: Capsule())
                                .overlay(Capsule().stroke(Color.leicaBorder, lineWidth: 0.8))
                        }
                    }
                }
            }
            .padding(18)
            .background(Color(hex: "0D0E12"))
        }
        .background(Color.black.ignoresSafeArea())
        .preferredColorScheme(.dark)
        .task {
            exif = try? await sync.client.fetchEXIF(for: photo.id)
        }
    }

    private func exifPill(_ v: String, _ l: String) -> some View {
        VStack(spacing: 3) {
            Text(v).font(.system(size: 13, weight: .semibold)).foregroundColor(.white)
            Text(l).font(.system(size: 10)).foregroundColor(.gray)
        }
        .frame(maxWidth: .infinity)
        .padding(.vertical, 7)
        .background(Color.leicaCard, in: RoundedRectangle(cornerRadius: 8))
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color.leicaBorder, lineWidth: 0.7))
    }
}
