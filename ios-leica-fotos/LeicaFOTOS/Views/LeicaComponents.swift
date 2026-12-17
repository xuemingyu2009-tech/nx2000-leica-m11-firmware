import SwiftUI
import UIKit

/// Iconic Leica Red Circle emblem matching Leica FOTOS iOS top bar & info sheet.
struct LeicaRedDotLogo: View {
    var size: CGFloat = 34
    var body: some View {
        ZStack {
            Circle()
                .fill(Color.leicaRed)
                .frame(width: size, height: size)
                .shadow(color: Color.leicaRed.opacity(0.35), radius: 8, y: 2)
            Text("Leica")
                .font(.system(size: size * 0.31, weight: .semibold, design: .serif))
                .italic()
                .foregroundColor(.white)
        }
    }
}

/// Precision vector silhouette of the Leica M11-P rangefinder body for the Camera Hero Card.
struct LeicaM11PVectorIllustration: View {
    var width: CGFloat = 156
    var body: some View {
        let h = width * 0.56
        ZStack {
            // Main matte black anodized aluminum body
            RoundedRectangle(cornerRadius: 9, style: .continuous)
                .fill(LinearGradient(colors: [Color(hex: "2B2F37"), Color(hex: "14161A")], startPoint: .top, endPoint: .bottom))
                .frame(width: width, height: h)
                .overlay(
                    RoundedRectangle(cornerRadius: 9, style: .continuous)
                        .stroke(Color.white.opacity(0.14), lineWidth: 0.8)
                )

            // Leatherette vulcanite grip texture band
            RoundedRectangle(cornerRadius: 4)
                .fill(Color(hex: "0D0E11"))
                .frame(width: width - 10, height: h * 0.62)
                .offset(y: h * 0.14)

            // Top plate rangefinder viewfinder window + brightline window
            HStack(spacing: width * 0.05) {
                RoundedRectangle(cornerRadius: 2)
                    .fill(Color(hex: "0B1018"))
                    .frame(width: width * 0.14, height: h * 0.19)
                    .overlay(RoundedRectangle(cornerRadius: 2).stroke(Color.white.opacity(0.25), lineWidth: 0.7))
                RoundedRectangle(cornerRadius: 1.5)
                    .fill(Color(hex: "303640"))
                    .frame(width: width * 0.17, height: h * 0.15)
                RoundedRectangle(cornerRadius: 1.5)
                    .fill(Color(hex: "0B1018"))
                    .frame(width: width * 0.06, height: h * 0.15)
            }
            .offset(x: -width * 0.16, y: -h * 0.30)

            // Shutter dial & release knob on top plate
            RoundedRectangle(cornerRadius: 2)
                .fill(Color(hex: "343942"))
                .frame(width: width * 0.15, height: 5)
                .offset(x: -width * 0.30, y: -h * 0.52)
            RoundedRectangle(cornerRadius: 2)
                .fill(Color(hex: "464C57"))
                .frame(width: width * 0.10, height: 5)
                .offset(x: width * 0.28, y: -h * 0.52)

            // Summilux-M Lens barrel (centered slightly right like real M11)
            ZStack {
                Circle()
                    .fill(LinearGradient(colors: [Color(hex: "3C414B"), Color(hex: "16181D")], startPoint: .topLeading, endPoint: .bottomTrailing))
                    .frame(width: h * 0.74, height: h * 0.74)
                    .overlay(Circle().stroke(Color.white.opacity(0.22), lineWidth: 1))
                Circle()
                    .fill(Color(hex: "0C0E12"))
                    .frame(width: h * 0.54, height: h * 0.54)
                    .overlay(Circle().stroke(Color.white.opacity(0.12), lineWidth: 0.8))
                Circle()
                    .fill(RadialGradient(colors: [Color(hex: "1F344D").opacity(0.85), Color(hex: "06080B")], center: .topLeading, startRadius: 2, endRadius: h * 0.22))
                    .frame(width: h * 0.34, height: h * 0.34)
                Circle()
                    .fill(Color.white.opacity(0.35))
                    .frame(width: 4, height: 4)
                    .offset(x: -h * 0.07, y: -h * 0.07)
            }
            .offset(x: width * 0.05, y: h * 0.08)

            // Signature red dot accent on M-mount release
            Circle()
                .fill(Color.leicaRed)
                .frame(width: 5.5, height: 5.5)
                .offset(x: width * 0.32, y: -h * 0.28)
        }
    }
}

/// Fast in-memory cached async image loader for NX2000 EXIF thumbnails.
final class ThumbCache {
    static let shared = NSCache<NSString, UIImage>()
}

struct CachedRemoteImage: View {
    let url: URL?
    @State private var image: UIImage?

    var body: some View {
        ZStack {
            Color(hex: "111318")
            if let img = image {
                Image(uiImage: img)
                    .resizable()
                    .scaledToFill()
            } else {
                ProgressView()
                    .tint(.gray)
                    .scaleEffect(0.75)
            }
        }
        .clipped()
        .task(id: url) {
            guard let url else { return }
            let key = url.absoluteString as NSString
            if let cached = ThumbCache.shared.object(forKey: key) {
                image = cached
                return
            }
            if let (data, _) = try? await URLSession.shared.data(from: url),
               let ui = UIImage(data: data) {
                ThumbCache.shared.setObject(ui, forKey: key)
                image = ui
            }
        }
    }
}

struct LocalThumbnailImage: View {
    let fileURL: URL
    @State private var image: UIImage?

    var body: some View {
        ZStack {
            Color(hex: "111318")
            if let img = image {
                Image(uiImage: img)
                    .resizable()
                    .scaledToFill()
            }
        }
        .clipped()
        .task(id: fileURL) {
            let key = "loc:\(fileURL.lastPathComponent)" as NSString
            if let cached = ThumbCache.shared.object(forKey: key) {
                image = cached
                return
            }
            let url = fileURL
            let decoded: UIImage? = await Task.detached(priority: .userInitiated) {
                guard let data = try? Data(contentsOf: url),
                      let ui = UIImage(data: data) else { return nil }
                return LeicaColorEngine.shared.renderPreview(image: ui, adjustments: ColorAdjustments(), maxEdge: 360)
            }.value
            if let decoded {
                ThumbCache.shared.setObject(decoded, forKey: key)
                image = decoded
            }
        }
    }
}
