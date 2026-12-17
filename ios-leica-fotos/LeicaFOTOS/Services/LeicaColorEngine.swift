import Foundation
import UIKit
import CoreImage
import CoreImage.CIFilterBuiltins
import ImageIO

/// GPU-accelerated CoreImage color engine matching NX2000 M-Film & Leica Looks color science
/// plus simple color grading & EXIF-preserving full-resolution export.
final class LeicaColorEngine {
    static let shared = LeicaColorEngine()
    private let context = CIContext(options: [.useSoftwareRenderer: false, .cacheIntermediates: true])
    private let renderLock = NSLock()

    private func createCGImageLocked(_ ci: CIImage, from rect: CGRect) -> CGImage? {
        renderLock.lock()
        defer { renderLock.unlock() }
        return context.createCGImage(ci, from: rect)
    }

    func renderPreview(image: UIImage, adjustments: ColorAdjustments, maxEdge: CGFloat = 1280) -> UIImage {
        guard let baseCI = makeScaledCIImage(from: image, maxEdge: maxEdge) else { return image }
        let outCI = applyPipeline(to: baseCI, adjustments: adjustments)
        guard let cg = createCGImageLocked(outCI, from: baseCI.extent) else { return image }
        return UIImage(cgImage: cg, scale: 1.0, orientation: .up)
    }

    func renderPresetThumbnail(image: UIImage, preset: LeicaLookPreset, size: CGFloat = 160) -> UIImage {
        guard let baseCI = makeScaledCIImage(from: image, maxEdge: size) else { return image }
        var adj = ColorAdjustments()
        adj.lookID = preset.id
        adj.lookIntensity = 1.0
        adj.grain = preset.defaultGrain * 0.45
        let outCI = applyPipeline(to: baseCI, adjustments: adj)
        guard let cg = createCGImageLocked(outCI, from: baseCI.extent) else { return image }
        return UIImage(cgImage: cg, scale: 1.0, orientation: .up)
    }

    /// Fast single-downscale batch thumbnail generator for all Leica Looks (100% thread-safe CoreImage)
    func renderAllPresetThumbnails(image: UIImage, presets: [LeicaLookPreset], size: CGFloat = 160) -> [String: UIImage] {
        guard let baseCI = makeScaledCIImage(from: image, maxEdge: size) else { return [:] }
        var result: [String: UIImage] = [:]
        result.reserveCapacity(presets.count)
        for preset in presets {
            var adj = ColorAdjustments()
            adj.lookID = preset.id
            adj.lookIntensity = 1.0
            adj.grain = preset.defaultGrain * 0.45
            let outCI = applyPipeline(to: baseCI, adjustments: adj)
            if let cg = createCGImageLocked(outCI, from: baseCI.extent) {
                result[preset.id] = UIImage(cgImage: cg, scale: 1.0, orientation: .up)
            }
        }
        return result
    }

    /// Exports full-resolution JPEG preserving original EXIF, M-Mount Lens, and GPS metadata!
    func exportFullResJPEG(sourceFileURL: URL, adjustments: ColorAdjustments, quality: CGFloat = 0.94) -> Data? {
        guard let imgSource = CGImageSourceCreateWithURL(sourceFileURL as CFURL, nil),
              let origProps = CGImageSourceCopyPropertiesAtIndex(imgSource, 0, nil) as? [CFString: Any],
              let baseCI = CIImage(contentsOf: sourceFileURL, options: [.applyOrientationProperty: true]) else {
            return nil
        }
        let outCI = applyPipeline(to: baseCI, adjustments: adjustments)
        guard let cgOut = createCGImageLocked(outCI, from: baseCI.extent) else { return nil }

        let outData = NSMutableData()
        guard let dest = CGImageDestinationCreateWithData(outData, "public.jpeg" as CFString, 1, nil) else {
            return nil
        }
        var meta = origProps
        meta[kCGImageDestinationLossyCompressionQuality] = quality
        meta[kCGImagePropertyOrientation] = 1 // Already baked via applyOrientationProperty
        CGImageDestinationAddImage(dest, cgOut, meta as CFDictionary)
        guard CGImageDestinationFinalize(dest) else { return nil }
        return outData as Data
    }

    /// Pure CoreImage thread-safe orientation + Lanczos downscale (avoids UIKit graphics contexts off main thread)
    private func makeScaledCIImage(from img: UIImage, maxEdge: CGFloat) -> CIImage? {
        guard let rawCI = img.ciImage ?? img.cgImage.map({ CIImage(cgImage: $0) }) ?? CIImage(image: img) else {
            return nil
        }
        let oriented = rawCI.oriented(forExifOrientation: exifOrientation(from: img.imageOrientation))
        let w = oriented.extent.width
        let h = oriented.extent.height
        let longest = max(w, h)
        guard longest > maxEdge, longest > 1 else {
            return oriented.transformed(by: CGAffineTransform(translationX: -oriented.extent.origin.x, y: -oriented.extent.origin.y))
        }
        let scale = maxEdge / longest
        let lanczos = CIFilter.lanczosScaleTransform()
        lanczos.inputImage = oriented
        lanczos.scale = Float(scale)
        lanczos.aspectRatio = 1.0
        let scaled = lanczos.outputImage ?? oriented.transformed(by: CGAffineTransform(scaleX: scale, y: scale))
        return scaled.transformed(by: CGAffineTransform(translationX: -scaled.extent.origin.x, y: -scaled.extent.origin.y))
    }

    private func exifOrientation(from orientation: UIImage.Orientation) -> Int32 {
        switch orientation {
        case .up: return 1
        case .down: return 3
        case .left: return 8
        case .right: return 6
        case .upMirrored: return 2
        case .downMirrored: return 4
        case .leftMirrored: return 5
        case .rightMirrored: return 7
        @unknown default: return 1
        }
    }

    private func applyPipeline(to input: CIImage, adjustments adj: ColorAdjustments) -> CIImage {
        var img = input

        // 1. Apply Selected Leica Look / Film Preset (blended by lookIntensity)
        if let lid = adj.lookID,
           let preset = LeicaLookPreset.allPresets.first(where: { $0.id == lid }),
           adj.lookIntensity > 0.001 {
            let styled = applyLook(preset, to: img)
            if adj.lookIntensity >= 0.999 {
                img = styled
            } else {
                let blend = CIFilter.dissolveTransition()
                blend.inputImage = img
                blend.targetImage = styled
                blend.time = Float(adj.lookIntensity)
                img = blend.outputImage ?? styled
            }
        }

        // 2. Exposure (-2..+2 EV)
        if abs(adj.exposure) > 0.01 {
            let f = CIFilter.exposureAdjust()
            f.inputImage = img
            f.ev = Float(adj.exposure)
            img = f.outputImage ?? img
        }

        // 3. Highlights & Shadows
        if abs(adj.highlights) > 0.5 || abs(adj.shadows) > 0.5 {
            let f = CIFilter.highlightShadowAdjust()
            f.inputImage = img
            f.highlightAmount = Float(1.0 + adj.highlights / 100.0 * 0.7)
            f.shadowAmount = Float(adj.shadows / 100.0 * 0.75)
            img = f.outputImage ?? img
        }

        // 4. Contrast & Saturation
        if abs(adj.contrast) > 0.5 || abs(adj.saturation) > 0.5 {
            let f = CIFilter.colorControls()
            f.inputImage = img
            f.contrast = Float(1.0 + adj.contrast / 100.0 * 0.7)
            f.saturation = Float(max(0.0, 1.0 + adj.saturation / 100.0))
            img = f.outputImage ?? img
        }

        // 5. White Balance (Warmth & Tint)
        if abs(adj.warmth) > 0.5 || abs(adj.tint) > 0.5 {
            let f = CIFilter.temperatureAndTint()
            f.inputImage = img
            f.neutral = CIVector(x: 6500, y: 0)
            f.targetNeutral = CIVector(x: CGFloat(6500 - adj.warmth * 45), y: CGFloat(adj.tint * 1.4))
            img = f.outputImage ?? img
        }

        // 6. Sharpen
        if adj.sharpen > 1.0 {
            let f = CIFilter.sharpenLuminance()
            f.inputImage = img
            f.sharpness = Float(adj.sharpen / 100.0 * 0.85)
            img = f.outputImage ?? img
        }

        // 7. Vignette
        if adj.vignette > 1.0 {
            let f = CIFilter.vignette()
            f.inputImage = img
            f.intensity = Float(adj.vignette / 100.0 * 1.8)
            f.radius = 1.6
            img = f.outputImage ?? img
        }

        // 8. Organic Silver-Halide Film Grain
        if adj.grain > 0.01 {
            if let noise = CIFilter.randomGenerator().outputImage?.cropped(to: input.extent) {
                let monoNoise = CIFilter.colorControls()
                monoNoise.inputImage = noise
                monoNoise.saturation = 0
                monoNoise.contrast = 1.6
                let alpha = CGFloat(adj.grain * 0.16)
                let mat = CIFilter.colorMatrix()
                mat.inputImage = monoNoise.outputImage
                mat.aVector = CIVector(x: 0, y: 0, z: 0, w: alpha)
                if let grainLayer = mat.outputImage {
                    let comp = CIFilter.softLightBlendMode()
                    comp.inputImage = grainLayer
                    comp.backgroundImage = img
                    img = comp.outputImage?.cropped(to: input.extent) ?? img
                }
            }
        }

        return img.cropped(to: input.extent)
    }

    private func applyLook(_ p: LeicaLookPreset, to input: CIImage) -> CIImage {
        var img = input
        if abs(p.ev) > 0.005 {
            let f = CIFilter.exposureAdjust()
            f.inputImage = img
            f.ev = Float(p.ev)
            img = f.outputImage ?? img
        }
        if abs(p.warmth) > 0.005 || abs(p.tint) > 0.005 {
            let f = CIFilter.temperatureAndTint()
            f.inputImage = img
            f.neutral = CIVector(x: 6500, y: 0)
            f.targetNeutral = CIVector(x: CGFloat(6500 - p.warmth * 1700), y: CGFloat(p.tint * 48))
            img = f.outputImage ?? img
        }
        let cc = CIFilter.colorControls()
        cc.inputImage = img
        cc.contrast = Float(p.contrast)
        cc.saturation = Float(p.saturation)
        img = cc.outputImage ?? img

        if p.shadowLift > 0.001 {
            let tc = CIFilter.toneCurve()
            tc.inputImage = img
            tc.point0 = CGPoint(x: 0.0, y: p.shadowLift)
            tc.point1 = CGPoint(x: 0.25, y: 0.25 + p.shadowLift * 0.35)
            tc.point2 = CGPoint(x: 0.5, y: 0.5)
            tc.point3 = CGPoint(x: 0.75, y: 0.76)
            tc.point4 = CGPoint(x: 1.0, y: 0.985)
            img = tc.outputImage ?? img
        }

        if p.isMono, let hex = p.monoTintHex {
            var v: UInt64 = 0
            Scanner(string: hex).scanHexInt64(&v)
            let r = CGFloat((v >> 16) & 0xFF) / 255.0
            let g = CGFloat((v >> 8) & 0xFF) / 255.0
            let b = CGFloat(v & 0xFF) / 255.0
            let mono = CIFilter.colorMonochrome()
            mono.inputImage = img
            mono.color = CIColor(red: r, green: g, blue: b)
            mono.intensity = 0.38
            img = mono.outputImage ?? img
        }
        return img
    }
}
