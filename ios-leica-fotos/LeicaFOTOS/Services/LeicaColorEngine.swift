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

    func renderPreview(image: UIImage, adjustments: ColorAdjustments, maxEdge: CGFloat = 1280) -> UIImage {
        let src = downscaleIfNeeded(image, maxEdge: maxEdge)
        guard let baseCI = CIImage(image: src) else { return src }
        let outCI = applyPipeline(to: baseCI, adjustments: adjustments)
        guard let cg = context.createCGImage(outCI, from: baseCI.extent) else { return src }
        return UIImage(cgImage: cg, scale: src.scale, orientation: src.imageOrientation)
    }

    func renderPresetThumbnail(image: UIImage, preset: LeicaLookPreset, size: CGFloat = 140) -> UIImage {
        var adj = ColorAdjustments()
        adj.lookID = preset.id
        adj.lookIntensity = 1.0
        adj.grain = preset.defaultGrain * 0.5
        return renderPreview(image: image, adjustments: adj, maxEdge: size)
    }

    /// Exports full-resolution JPEG preserving original EXIF, M-Mount Lens, and GPS metadata!
    func exportFullResJPEG(sourceFileURL: URL, adjustments: ColorAdjustments, quality: CGFloat = 0.94) -> Data? {
        guard let imgSource = CGImageSourceCreateWithURL(sourceFileURL as CFURL, nil),
              let origProps = CGImageSourceCopyPropertiesAtIndex(imgSource, 0, nil) as? [CFString: Any],
              let baseCI = CIImage(contentsOf: sourceFileURL, options: [.applyOrientationProperty: true]) else {
            return nil
        }
        let outCI = applyPipeline(to: baseCI, adjustments: adjustments)
        guard let cgOut = context.createCGImage(outCI, from: baseCI.extent) else { return nil }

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

    private func downscaleIfNeeded(_ img: UIImage, maxEdge: CGFloat) -> UIImage {
        let longest = max(img.size.width, img.size.height)
        guard longest > maxEdge else { return img }
        let scale = maxEdge / longest
        let newSize = CGSize(width: round(img.size.width * scale), height: round(img.size.height * scale))
        let fmt = UIGraphicsImageRendererFormat()
        fmt.scale = 1.0
        return UIGraphicsImageRenderer(size: newSize, format: fmt).image { _ in
            img.draw(in: CGRect(origin: .zero, size: newSize))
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
