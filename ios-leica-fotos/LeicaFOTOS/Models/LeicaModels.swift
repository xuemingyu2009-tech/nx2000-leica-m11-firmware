import Foundation
import SwiftUI
import CoreLocation

// MARK: - Camera Telemetry (/api/info)
struct CameraInfo: Codable, Equatable {
    var camera: String = "LEICA M11-P"
    var body: String = "NX2000"
    var ssid: String = "NX2000-ESP32"
    var lens: String = "Summilux-M 28mm f/1.4"
    var film: String = "Standard"
    var mode: String = "P"
    var battery: Int = 80
    var free_shots: Int = 711
    var installed_looks: Int = 3
}

// MARK: - Camera Photo Listing (/api/photos)
struct CameraPhotosResponse: Codable {
    var total: Int?
    var photos: [CameraPhoto]
    var rolls: [FilmRollSummary]
}

struct CameraPhoto: Codable, Identifiable, Equatable, Hashable {
    var id: String        // e.g. "100PHOTO/SAM_3031.JPG" or "100MFILM/R033_001.JPG"
    var name: String      // e.g. "SAM_3031.JPG"
    var size: Int
    var roll: Int
    var film: String?
    var date: String?
    var lens: String?
    var raw: String?

    var isFilmPrint: Bool { roll > 0 }
    var hasRaw: Bool { !(raw ?? "").isEmpty }
    var formattedSize: String {
        if size >= 1_048_576 {
            return String(format: "%.1f MB", Double(size) / 1_048_576.0)
        }
        return "\(max(1, size / 1024)) KB"
    }
}

struct FilmRollSummary: Codable, Identifiable, Equatable {
    var id: Int { roll }
    var roll: Int
    var count: Int
    var film: String
    var date: String
    var lens: String
    var cover: String
}

// MARK: - Photo EXIF (/api/exif)
struct PhotoEXIF: Codable, Equatable {
    var shutter: String = ""
    var aperture: String = ""
    var iso: String = ""
    var focal: String = ""
    var lens: String = ""
    var date: String = ""
    var gps: String = ""

    var coordinate: CLLocationCoordinate2D? {
        // Parse format "31.1326 N, 121.4404 E"
        let parts = gps.split(separator: ",").map { $0.trimmingCharacters(in: .whitespaces) }
        guard parts.count == 2 else { return nil }
        let latTokens = parts[0].split(separator: " ")
        let lonTokens = parts[1].split(separator: " ")
        guard latTokens.count == 2, lonTokens.count == 2,
              var lat = Double(latTokens[0]), var lon = Double(lonTokens[0]) else { return nil }
        if latTokens[1].uppercased() == "S" { lat = -lat }
        if lonTokens[1].uppercased() == "W" { lon = -lon }
        if lat == 0 && lon == 0 { return nil }
        return CLLocationCoordinate2D(latitude: lat, longitude: lon)
    }
}

// MARK: - Local Synced Gallery Item
struct LocalPhoto: Codable, Identifiable, Equatable {
    var id: String            // matches CameraPhoto.id
    var name: String
    var localFilename: String // stored under Documents/Gallery/
    var size: Int
    var roll: Int
    var film: String?
    var date: String?
    var lens: String?
    var rawRemotePath: String?
    var savedToApplePhotos: Bool = false
    var isFavorite: Bool = false
    var downloadedAt: Date = Date()
    var exif: PhotoEXIF?
}

// MARK: - Camera Installed Look Slot (/api/looks)
struct CameraLooksResponse: Codable {
    var slots: [CameraLookSlot]
}

struct CameraLookSlot: Codable, Identifiable, Equatable {
    var id: Int { slot }
    var slot: Int
    var used: Bool
    var code: String
    var name: String
    var desc: String
    var mono: Bool
}

// MARK: - Official Leica Looks & Film Presets (Shared by Camera Installer + GPU Phone Editor)
enum LookCategory: String, CaseIterable, Identifiable {
    case color = "COLOR"
    case monochrome = "MONOCHROME"
    case film = "FILM"
    var id: String { rawValue }
}

struct LeicaLookPreset: Identifiable, Equatable, Hashable {
    let id: String
    let code: String          // 3-4 char Leica code: BRS, CLS, CNT, SEL, BLU, SEP, ETN, CHR...
    let name: String
    let subtitle: String
    let description: String
    let category: LookCategory
    let accentHex: String
    let isMono: Bool
    /// Exact 33-integer MFilmLook parameter CSV for NX2000 in-camera darkroom install
    let cameraParamsCSV: String
    // CoreImage GPU real-time look parameters matching camera science
    let ev: Double
    let contrast: Double      // 1.0 = neutral
    let saturation: Double    // 1.0 = neutral, 0.0 = mono
    let warmth: Double        // -1.0..+1.0
    let tint: Double          // -1.0..+1.0 (negative = green, positive = magenta)
    let shadowLift: Double    // 0.0..0.12
    let monoTintHex: String?  // Optional selenium / cyanotype / sepia toning
    let defaultGrain: Double  // 0.0..1.0

    var accentColor: Color { Color(hex: accentHex) }

    static let allPresets: [LeicaLookPreset] = [
        LeicaLookPreset(
            id: "brs", code: "BRS", name: "Leica Brass", subtitle: "LEICA BRS",
            description: "Leica Brass 带来温暖的模拟胶片质感，抬升中间调与高光，呈现如黄金时刻般的柔和暖意。",
            category: .color, accentHex: "D49B3A", isMono: false,
            cameraParamsCSV: "80,1080,192,188,180,-95,-20,70,8,6,4,251,246,234,1055,22,-16,10,1000,-6,-16,12,945,0,0,0,0,10,238,255,155,75,12",
            ev: 0.12, contrast: 1.08, saturation: 1.08, warmth: 0.36, tint: -0.04, shadowLift: 0.03, monoTintHex: nil, defaultGrain: 0.15
        ),
        LeicaLookPreset(
            id: "cls", code: "CLS", name: "Leica Classic", subtitle: "LEICA CLS",
            description: "Leica Classic 致敬经典电影胶片风格，高反差与微妙的青绿暗部过渡赋予画面深沉耐看的叙事感。",
            category: .color, accentHex: "3E8E68", isMono: false,
            cameraParamsCSV: "-30,960,212,210,204,18,-36,24,4,7,6,248,249,244,990,14,-8,12,1020,8,-8,18,975,0,0,0,0,8,240,255,140,85,14",
            ev: -0.06, contrast: 1.18, saturation: 0.94, warmth: -0.06, tint: -0.22, shadowLift: 0.02, monoTintHex: nil, defaultGrain: 0.18
        ),
        LeicaLookPreset(
            id: "cnt", code: "CNT", name: "Leica Contemporary", subtitle: "LEICA CNT",
            description: "Leica Contemporary 追求自然现代审美：通透清亮的暗部、真实准确的色彩与柔和微红肤色。",
            category: .color, accentHex: "C96A58", isMono: false,
            cameraParamsCSV: "110,940,172,174,172,-30,5,15,9,8,8,250,248,246,1025,10,-5,0,995,8,0,10,990,0,0,0,0,6,242,255,145,100,8",
            ev: 0.18, contrast: 0.96, saturation: 0.96, warmth: 0.14, tint: 0.10, shadowLift: 0.05, monoTintHex: nil, defaultGrain: 0.08
        ),
        LeicaLookPreset(
            id: "chr", code: "CHR", name: "Leica Chrome", subtitle: "LEICA CHR",
            description: "Leica Chrome 灵感源自 70 年代经典反转片，鲜明饱满的红蓝分离与扎实的深黑层次适合纪实街拍。",
            category: .color, accentHex: "C83B32", isMono: false,
            cameraParamsCSV: "-60,1180,218,214,208,-55,-6,42,4,4,3,250,247,240,1070,12,-22,4,995,-6,-18,8,980,0,0,0,0,6,242,255,120,60,10",
            ev: -0.10, contrast: 1.22, saturation: 1.18, warmth: 0.18, tint: 0.04, shadowLift: 0.01, monoTintHex: nil, defaultGrain: 0.12
        ),
        LeicaLookPreset(
            id: "etn", code: "ETN", name: "Leica Eternal", subtitle: "LEICA ETN",
            description: "Leica Eternal 拥有高对比怀旧电影影调，强化红橙暖色与冷冽青灰暗部，画面极具张力。",
            category: .color, accentHex: "B87A44", isMono: false,
            cameraParamsCSV: "20,1060,206,200,192,-70,-12,50,5,7,10,250,245,236,1045,16,-14,6,1005,12,-10,20,1020,0,0,0,0,12,238,255,130,65,16",
            ev: 0.04, contrast: 1.15, saturation: 1.06, warmth: 0.24, tint: -0.06, shadowLift: 0.02, monoTintHex: nil, defaultGrain: 0.20
        ),
        LeicaLookPreset(
            id: "sel", code: "SEL", name: "Leica Selenium", subtitle: "LEICA SEL",
            description: "Leica Selenium 还原传统暗房硒调黑白银盐相纸，细腻柔和反差与微暖棕黑暗部充满博物馆级质感。",
            category: .monochrome, accentHex: "9A8B78", isMono: true,
            cameraParamsCSV: "20,0,196,196,196,20,20,20,6,5,4,249,246,240,1035,0,0,0,995,0,0,0,940,1,38,50,12,10,238,255,248,236,16",
            ev: 0.04, contrast: 1.10, saturation: 0.0, warmth: 0.0, tint: 0.0, shadowLift: 0.03, monoTintHex: "8B7D6B", defaultGrain: 0.22
        ),
        LeicaLookPreset(
            id: "blu", code: "BLU", name: "Leica Blue", subtitle: "LEICA BLU",
            description: "Leica Blue 致敬经典蓝晒印相工艺，以静谧深邃的冷蓝影调赋予建筑与街头独特艺术气息。",
            category: .monochrome, accentHex: "4A88D8", isMono: true,
            cameraParamsCSV: "10,0,194,194,200,10,10,-40,4,6,14,244,248,254,900,0,0,0,985,0,0,0,1120,1,34,54,12,10,238,160,205,255,14",
            ev: 0.02, contrast: 1.12, saturation: 0.0, warmth: 0.0, tint: 0.0, shadowLift: 0.02, monoTintHex: "4A75A8", defaultGrain: 0.16
        ),
        LeicaLookPreset(
            id: "sep", code: "SEP", name: "Leica Sepia", subtitle: "LEICA SEP",
            description: "Leica Sepia 复古棕褐暗房印相色调，温暖柔和的焦糖棕与奶白高光重现老照片的时空氛围。",
            category: .monochrome, accentHex: "B28252", isMono: true,
            cameraParamsCSV: "40,0,186,186,184,0,0,0,8,6,4,251,244,230,1080,0,0,0,995,0,0,0,850,1,36,52,12,10,238,255,220,175,18",
            ev: 0.08, contrast: 1.05, saturation: 0.0, warmth: 0.0, tint: 0.0, shadowLift: 0.04, monoTintHex: "A67B51", defaultGrain: 0.24
        ),
        LeicaLookPreset(
            id: "bwh", code: "BWH", name: "Leica B&W HC", subtitle: "LEICA BWH",
            description: "Leica M Monochrom 高反差硬调黑白，深邃纯黑暗部与锐利银盐高光，专为决定性瞬间街拍打造。",
            category: .monochrome, accentHex: "E2E6EC", isMono: true,
            cameraParamsCSV: "0,0,224,224,224,55,55,55,3,3,3,252,252,252,1000,0,0,0,1000,0,0,0,1000,1,42,48,10,12,238,255,255,255,26",
            ev: 0.0, contrast: 1.30, saturation: 0.0, warmth: 0.0, tint: 0.0, shadowLift: 0.0, monoTintHex: nil, defaultGrain: 0.30
        ),
        LeicaLookPreset(
            id: "g200", code: "G200", name: "Kodak Gold 200", subtitle: "KODAK G200",
            description: "经典柯达金 200 彩色负片，奶油暖白高光、明快琥珀金调与细腻 200 度银盐颗粒。",
            category: .film, accentHex: "E4AE1E", isMono: false,
            cameraParamsCSV: "100,1100,184,180,172,-110,-18,85,9,7,5,251,246,232,1050,24,-14,8,995,-4,-14,16,950,0,0,0,0,8,240,255,150,80,16",
            ev: 0.10, contrast: 1.04, saturation: 1.10, warmth: 0.38, tint: -0.03, shadowLift: 0.04, monoTintHex: nil, defaultGrain: 0.22
        ),
        LeicaLookPreset(
            id: "p400", code: "P400", name: "Kodak Portra 400", subtitle: "KODAK P400",
            description: "专业人像负片，柔和奶油暗部、自然透亮肤色与极宽容的高光过渡。",
            category: .film, accentHex: "E69620", isMono: false,
            cameraParamsCSV: "150,880,166,170,162,-65,0,48,8,7,7,250,248,243,1025,18,-8,-8,992,16,0,18,975,0,0,0,0,10,238,255,140,80,14",
            ev: 0.16, contrast: 0.94, saturation: 0.90, warmth: 0.20, tint: 0.02, shadowLift: 0.05, monoTintHex: nil, defaultGrain: 0.18
        ),
        LeicaLookPreset(
            id: "800t", code: "800T", name: "CineStill 800T", subtitle: "CINE 800T",
            description: "灯光型电影卷，霓虹青蓝暗部与迷人的夜景赤红高光光晕氛围。",
            category: .film, accentHex: "E30613", isMono: false,
            cameraParamsCSV: "0,1020,185,185,176,45,-15,-110,5,9,14,248,244,240,970,10,15,10,1000,25,15,35,1065,0,0,0,0,155,220,255,68,8,24",
            ev: 0.0, contrast: 1.06, saturation: 1.04, warmth: -0.35, tint: -0.10, shadowLift: 0.03, monoTintHex: nil, defaultGrain: 0.30
        )
    ]
}

// MARK: - Simple Color Grading Adjustments
struct ColorAdjustments: Equatable {
    var lookID: String? = nil
    var lookIntensity: Double = 1.0   // 0..1
    var grain: Double = 0.0           // 0..1
    var exposure: Double = 0.0        // -2.0..+2.0 EV
    var contrast: Double = 0.0        // -50..+50
    var highlights: Double = 0.0      // -100..+100
    var shadows: Double = 0.0         // -100..+100
    var saturation: Double = 0.0      // -100..+100
    var warmth: Double = 0.0          // -50..+50
    var tint: Double = 0.0            // -50..+50
    var vignette: Double = 0.0        // 0..100
    var sharpen: Double = 0.0         // 0..100

    var isDefault: Bool {
        lookID == nil && grain == 0 && exposure == 0 && contrast == 0 &&
        highlights == 0 && shadows == 0 && saturation == 0 &&
        warmth == 0 && tint == 0 && vignette == 0 && sharpen == 0
    }
}

// MARK: - Color Hex Helper
extension Color {
    static let leicaRed = Color(hex: "E30613")
    static let leicaCard = Color(hex: "16181D")
    static let leicaSurface = Color(hex: "1C1F26")
    static let leicaBorder = Color(hex: "2B303A")

    init(hex: String) {
        let s = hex.trimmingCharacters(in: CharacterSet.alphanumerics.inverted)
        var v: UInt64 = 0
        Scanner(string: s).scanHexInt64(&v)
        let r = Double((v >> 16) & 0xFF) / 255.0
        let g = Double((v >> 8) & 0xFF) / 255.0
        let b = Double(v & 0xFF) / 255.0
        self.init(red: r, green: g, blue: b)
    }
}
