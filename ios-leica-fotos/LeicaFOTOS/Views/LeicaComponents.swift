import SwiftUI
import UIKit
import MapKit

// MARK: - Asset Loader (works in Xcode Assets.xcassets & Mac Catalyst bundle)
enum LeicaBundleAssets {
    static func loadImage(named name: String) -> UIImage? {
        if let img = UIImage(named: name) { return img }
        if let path = Bundle.main.path(forResource: name, ofType: "png"),
           let img = UIImage(contentsOfFile: path) {
            return img
        }
        return nil
    }
}

/// Official Leica Red Circle Emblem with calligraphic Leica script (1_图库首页 / 5_照片信息 / 9_固件)
struct LeicaRedDotLogo: View {
    var size: CGFloat = 42
    var body: some View {
        if let img = LeicaBundleAssets.loadImage(named: "LeicaRedLogo") {
            Image(uiImage: img)
                .resizable()
                .interpolation(.high)
                .scaledToFit()
                .frame(width: size, height: size)
                .clipShape(Circle())
        } else {
            ZStack {
                Circle()
                    .fill(Color.leicaRed)
                    .frame(width: size, height: size)
                Text("Leica")
                    .font(.system(size: size * 0.31, weight: .semibold, design: .serif))
                    .italic()
                    .foregroundColor(.white)
            }
        }
    }
}

/// Photorealistic Leica M11 front-view body render (1_图库首页 / 3_传图)
struct LeicaM11HeroImage: View {
    var width: CGFloat = 186
    var body: some View {
        if let img = LeicaBundleAssets.loadImage(named: "LeicaM11Body") {
            Image(uiImage: img)
                .resizable()
                .interpolation(.high)
                .scaledToFit()
                .frame(width: width)
        } else {
            RoundedRectangle(cornerRadius: 8)
                .fill(Color(hex: "1C1C1E"))
                .frame(width: width, height: width * 0.57)
        }
    }
}

/// Official Leica Looks overlapping double-circle icon (hollow top-left + solid white bottom-right)
struct LeicaLooksIcon: View {
    var size: CGFloat = 20
    var color: Color = .white
    var body: some View {
        let r = size * 0.60
        ZStack {
            Circle()
                .stroke(color, lineWidth: max(1.3, size * 0.075))
                .frame(width: r, height: r)
                .offset(x: -size * 0.17, y: -size * 0.13)
            Circle()
                .fill(color)
                .frame(width: r, height: r)
                .offset(x: size * 0.17, y: size * 0.13)
        }
        .frame(width: size, height: size)
    }
}

/// Official 44x44 rounded-square hairline top-bar button (1_图库首页 / 3_传图)
struct LeicaTopSquareButton<Content: View>: View {
    var size: CGFloat = 42
    var action: () -> Void
    @ViewBuilder var content: () -> Content

    var body: some View {
        Button(action: action) {
            ZStack {
                RoundedRectangle(cornerRadius: 11, style: .continuous)
                    .fill(Color.clear)
                    .overlay(
                        RoundedRectangle(cornerRadius: 11, style: .continuous)
                            .stroke(Color.white.opacity(0.20), lineWidth: 1)
                    )
                content()
            }
            .frame(width: size, height: size)
        }
        .buttonStyle(.plain)
    }
}

/// Official Leica 5-bar segmented battery icon (1_图库首页 / 3_传图 / 04_M11-P)
struct LeicaBatteryBarsIcon: View {
    var percent: Int = 92
    var activeColor: Color = Color(hex: "9A9AA0")

    private var filledBars: Int {
        if percent <= 5 { return 0 }
        if percent <= 20 { return 1 }
        if percent <= 40 { return 2 }
        if percent <= 60 { return 3 }
        if percent <= 80 { return 4 }
        return 5
    }

    var body: some View {
        HStack(spacing: 1.5) {
            HStack(spacing: 1.6) {
                ForEach(0..<5, id: \.self) { i in
                    RoundedRectangle(cornerRadius: 0.5)
                        .fill(i < filledBars ? (percent <= 20 ? Color.leicaRed : activeColor) : Color.white.opacity(0.14))
                        .frame(width: 2.3, height: 8.5)
                }
            }
            .padding(.horizontal, 2.5)
            .padding(.vertical, 2.5)
            .overlay(
                RoundedRectangle(cornerRadius: 2.2, style: .continuous)
                    .stroke(activeColor.opacity(0.85), lineWidth: 1)
            )
            RoundedRectangle(cornerRadius: 0.8)
                .fill(activeColor.opacity(0.85))
                .frame(width: 1.6, height: 5.5)
        }
    }
}

/// Official stacked two-line Leica Look code ("LEICA\nBRS", matching 5_照片信息 & 7_风格传输)
struct LeicaStackedLookCode: View {
    var code: String
    var prefix: String = "LEICA"
    var size: CGFloat = 10
    var color: Color = .white

    var body: some View {
        VStack(spacing: -1.5) {
            Text(prefix)
                .font(.system(size: size, weight: .medium))
                .tracking(0.5)
            Text(code.uppercased())
                .font(.system(size: size + 0.5, weight: .semibold))
                .tracking(0.8)
        }
        .foregroundColor(color)
    }
}

/// Official "cr 已签名" Content Credentials badge (5_照片信息)
struct LeicaContentCredentialsBadge: View {
    var body: some View {
        HStack(spacing: 5) {
            ZStack {
                Circle()
                    .stroke(Color.white, lineWidth: 1.1)
                    .frame(width: 14, height: 14)
                Text("cr")
                    .font(.system(size: 7.5, weight: .bold))
                    .foregroundColor(.white)
            }
            Text("已签名")
                .font(.system(size: 11, weight: .semibold))
                .tracking(0.6)
                .foregroundColor(.white)
        }
        .padding(.horizontal, 8)
        .padding(.vertical, 4)
        .overlay(
            RoundedRectangle(cornerRadius: 5, style: .continuous)
                .stroke(Color.white.opacity(0.32), lineWidth: 1)
        )
    }
}

/// Official Minimalist 3-Action Icons for Camera Transfer Sheet (3_传图.jpg)
struct LeicaCameraGearGlyph: View {
    var body: some View {
        ZStack(alignment: .bottomTrailing) {
            Image(systemName: "camera")
                .font(.system(size: 20, weight: .light))
                .foregroundColor(.white.opacity(0.92))
            Image(systemName: "gearshape.fill")
                .font(.system(size: 10, weight: .regular))
                .foregroundColor(.white)
                .padding(1.5)
                .background(Color(hex: "222225"), in: Circle())
                .offset(x: 4, y: 3)
        }
    }
}

struct LeicaShutterGlyph: View {
    var body: some View {
        ZStack {
            Circle()
                .stroke(Color.white.opacity(0.92), lineWidth: 1.5)
                .frame(width: 22, height: 22)
            Circle()
                .fill(Color.white.opacity(0.92))
                .frame(width: 14, height: 14)
        }
    }
}

struct LeicaBatchDownloadGlyph: View {
    var body: some View {
        ZStack {
            RoundedRectangle(cornerRadius: 3.5, style: .continuous)
                .stroke(Color.white.opacity(0.65), lineWidth: 1.2)
                .frame(width: 17, height: 17)
                .offset(x: 3, y: -3)
            ZStack {
                RoundedRectangle(cornerRadius: 3.5, style: .continuous)
                    .fill(Color(hex: "222225"))
                RoundedRectangle(cornerRadius: 3.5, style: .continuous)
                    .stroke(Color.white.opacity(0.95), lineWidth: 1.3)
                Image(systemName: "arrow.down")
                    .font(.system(size: 9.5, weight: .semibold))
                    .foregroundColor(.white)
            }
            .frame(width: 17, height: 17)
            .offset(x: -2, y: 2)
        }
    }
}

/// Official Floating Obsidian Action Capsule (5_照片信息.jpg & 4_胶片条.jpg)
struct LeicaFloatingActionCapsule: View {
    var isFavorite: Bool
    var onEditLooks: () -> Void
    var onEditAdjust: () -> Void
    var onToggleFavorite: () -> Void
    var onShare: () -> Void
    var onDelete: () -> Void

    var body: some View {
        HStack(spacing: 0) {
            Button(action: onEditLooks) {
                HStack(spacing: 10) {
                    LeicaLooksIcon(size: 19, color: .white)
                    Text("编辑")
                        .font(.system(size: 16, weight: .regular))
                        .foregroundColor(.white)
                }
                .padding(.leading, 18)
                .padding(.trailing, 14)
                .frame(height: 50)
            }
            .buttonStyle(.plain)

            Spacer()

            HStack(spacing: 22) {
                Button(action: onEditAdjust) {
                    ZStack {
                        RoundedRectangle(cornerRadius: 4, style: .continuous)
                            .stroke(Color.white.opacity(0.9), lineWidth: 1.3)
                            .frame(width: 21, height: 21)
                        Text("Lr")
                            .font(.system(size: 10.5, weight: .semibold))
                            .foregroundColor(.white)
                    }
                }
                .buttonStyle(.plain)

                Button(action: onToggleFavorite) {
                    Image(systemName: isFavorite ? "star.fill" : "star")
                        .font(.system(size: 18, weight: .light))
                        .foregroundColor(isFavorite ? .white : .white.opacity(0.9))
                }
                .buttonStyle(.plain)

                Button(action: onShare) {
                    Image(systemName: "square.and.arrow.up")
                        .font(.system(size: 18, weight: .light))
                        .foregroundColor(.white.opacity(0.9))
                }
                .buttonStyle(.plain)

                Button(action: onDelete) {
                    Image(systemName: "trash")
                        .font(.system(size: 18, weight: .light))
                        .foregroundColor(.white.opacity(0.9))
                }
                .buttonStyle(.plain)
            }
            .padding(.trailing, 20)
        }
        .frame(height: 52)
        .background(Color(hex: "0C0C0E").opacity(0.94), in: Capsule())
        .overlay(Capsule().stroke(Color.white.opacity(0.24), lineWidth: 1))
    }
}

/// Official Dark Slate-Blue Street Map Card with crisp Leica Red Dot & Uppercase Location (5_照片信息.jpg)
/// Renders stylized offline street map under live Apple MapKit so it looks identical even when on camera-only Wi-Fi!
struct LeicaDarkLocationMapView: View {
    let coordinate: CLLocationCoordinate2D
    let locationTitle: String

    var body: some View {
        ZStack {
            // Stylized dark slate city-grid backdrop (exact palette of 5_照片信息.jpg: #253445 blocks, #4D6277 avenues, #1D5E4A park)
            Canvas { ctx, size in
                ctx.fill(Path(CGRect(origin: .zero, size: size)), with: .color(Color(hex: "223142")))
                // Stylized park block
                var park = Path()
                park.move(to: CGPoint(x: size.width * 0.36, y: size.height * 0.05))
                park.addLine(to: CGPoint(x: size.width * 0.62, y: size.height * 0.62))
                park.addLine(to: CGPoint(x: size.width * 0.44, y: size.height * 0.96))
                park.addLine(to: CGPoint(x: size.width * 0.24, y: size.height * 0.45))
                park.closeSubpath()
                ctx.fill(park, with: .color(Color(hex: "1C4940").opacity(0.75)))

                // Diagonal urban street grid
                var minor = Path()
                for i in stride(from: -size.height, through: size.width + size.height, by: 26) {
                    minor.move(to: CGPoint(x: i, y: 0))
                    minor.addLine(to: CGPoint(x: i + size.height * 0.72, y: size.height))
                    minor.move(to: CGPoint(x: i, y: size.height))
                    minor.addLine(to: CGPoint(x: i + size.height * 0.72, y: 0))
                }
                ctx.stroke(minor, with: .color(Color(hex: "3B5066").opacity(0.65)), lineWidth: 3.0)

                // Major avenues
                var major = Path()
                major.move(to: CGPoint(x: size.width * 0.20, y: 0))
                major.addLine(to: CGPoint(x: size.width * 0.26, y: size.height))
                major.move(to: CGPoint(x: 0, y: size.height * 0.34))
                major.addLine(to: CGPoint(x: size.width, y: size.height * 0.78))
                major.move(to: CGPoint(x: size.width * 0.68, y: 0))
                major.addLine(to: CGPoint(x: size.width * 0.95, y: size.height * 0.65))
                ctx.stroke(major, with: .color(Color(hex: "56718D").opacity(0.72)), lineWidth: 5.5)
            }

            // Live Apple MapKit overlay (when internet/cache available on iPhone)
            Map(initialPosition: .region(MKCoordinateRegion(
                center: coordinate,
                span: MKCoordinateSpan(latitudeDelta: 0.012, longitudeDelta: 0.012)
            ))) {
                Annotation("", coordinate: coordinate) {
                    EmptyView()
                }
            }
            .mapStyle(.standard(elevation: .flat, emphasis: .muted, pointsOfInterest: .excludingAll))
            .opacity(0.38)
            .allowsHitTesting(false)

            // Crisp Leica Red Location Dot + Uppercase City Title (exact 5_照片信息.jpg center marker)
            VStack(spacing: 6) {
                Circle()
                    .fill(Color.leicaRed)
                    .frame(width: 11, height: 11)
                    .shadow(color: .black.opacity(0.6), radius: 3, y: 1)
                Text(locationTitle.uppercased())
                    .font(.system(size: 12.5, weight: .medium))
                    .tracking(0.8)
                    .foregroundColor(.white)
                    .shadow(color: .black.opacity(0.9), radius: 4, y: 1)
            }
        }
        .frame(height: 114)
        .clipShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
    }
}

// MARK: - Thumbnail Image Loaders with Shared Memory Cache
final class ThumbCache {
    static let shared: NSCache<NSString, UIImage> = {
        let c = NSCache<NSString, UIImage>()
        c.countLimit = 240
        return c
    }()
}

struct LocalThumbnailImage: View {
    let url: URL
    @State private var image: UIImage? = nil

    var body: some View {
        Group {
            if let img = image {
                Image(uiImage: img)
                    .resizable()
                    .scaledToFill()
            } else {
                Color(hex: "141416")
            }
        }
        .task(id: url) {
            let key = "loc:\(url.lastPathComponent)" as NSString
            if let cached = ThumbCache.shared.object(forKey: key) {
                self.image = cached
                return
            }
            let path = url.path
            let loaded = await Task.detached(priority: .userInitiated) { () -> UIImage? in
                guard let ui = UIImage(contentsOfFile: path) else { return nil }
                return ui.preparingThumbnail(of: CGSize(width: 320, height: 320)) ?? ui
            }.value
            if let loaded {
                ThumbCache.shared.setObject(loaded, forKey: key)
                self.image = loaded
            }
        }
    }
}

struct CachedRemoteImage: View {
    let url: URL?
    @State private var image: UIImage? = nil

    var body: some View {
        Group {
            if let img = image {
                Image(uiImage: img)
                    .resizable()
                    .scaledToFill()
            } else {
                Color(hex: "141416")
            }
        }
        .task(id: url) {
            guard let url else { return }
            let key = url.absoluteString as NSString
            if let cached = ThumbCache.shared.object(forKey: key) {
                self.image = cached
                return
            }
            for attempt in 0..<2 {
                if Task.isCancelled { return }
                do {
                    let (data, resp) = try await LeicaCameraClient.mediaSession.data(from: url)
                    if let http = resp as? HTTPURLResponse, http.statusCode != 200 {
                        throw URLError(.badServerResponse)
                    }
                    let decoded = await Task.detached(priority: .utility) { () -> UIImage? in
                        guard let ui = UIImage(data: data) else { return nil }
                        if max(ui.size.width, ui.size.height) > 420 {
                            return ui.preparingThumbnail(of: CGSize(width: 320, height: 320)) ?? ui
                        }
                        return ui
                    }.value
                    if let decoded {
                        ThumbCache.shared.setObject(decoded, forKey: key)
                        self.image = decoded
                        return
                    }
                } catch {
                    if attempt == 0 && !Task.isCancelled {
                        try? await Task.sleep(nanoseconds: 350_000_000)
                    }
                }
            }
        }
    }
}

/// Seamless thumbnail view that reads from local disk when synced, or camera HTTP thumbnail otherwise.
struct GalleryThumbnailImage: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    let photo: LocalPhoto

    var body: some View {
        if sync.hasLocalFile(for: photo) {
            LocalThumbnailImage(url: sync.localFileURL(for: photo))
        } else {
            CachedRemoteImage(url: sync.client.thumbnailURL(for: photo.id))
        }
    }
}
