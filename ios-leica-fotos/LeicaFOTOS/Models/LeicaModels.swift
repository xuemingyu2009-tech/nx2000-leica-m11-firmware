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
    var offset: Int?
    var limit: Int?
    var has_more: Bool?
    var next_offset: Int?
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
    case color = "色彩"
    case monochrome = "黑白"
    case film = "胶片"
    var id: String { rawValue }

    var sectionTitle: String {
        switch self {
        case .color: return "徕卡色彩风格"
        case .monochrome: return "徕卡黑白风格"
        case .film: return "经典胶片模拟"
        }
    }
}

struct LeicaLookPreset: Identifiable, Equatable, Hashable {
    let id: String
    let code: String          // 3-4 char Leica code: BRS, CLS, CNT, SEL, BLU, SEP, ETN, CHR...
    let name: String          // Chinese display name
    let shortName: String     // Concise Chinese label for chips/HUD
    let cameraName: String    // ASCII name for NX2000 bitmap font (M11-LOOKS.CFG)
    let cameraDesc: String    // ASCII desc for NX2000 bitmap font (M11-LOOKS.CFG)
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
            id: "brs", code: "BRS", name: "徕卡黄铜", shortName: "黄铜",
            cameraName: "Leica Brass", cameraDesc: "Warm golden analog look with glowing highlights.",
            subtitle: "LEICA BRS",
            description: "温暖复古的模拟胶片质感，提亮中间调与高光层次，散发宛如黄金时刻般的永恒光彩。",
            category: .color, accentHex: "D49B3A", isMono: false,
            cameraParamsCSV: "80,1080,192,188,180,-95,-20,70,8,6,4,251,246,234,1055,22,-16,10,1000,-6,-16,12,945,0,0,0,0,10,238,255,155,75,12",
            ev: 0.12, contrast: 1.08, saturation: 1.08, warmth: 0.36, tint: -0.04, shadowLift: 0.03, monoTintHex: nil, defaultGrain: 0.15
        ),
        LeicaLookPreset(
            id: "cls", code: "CLS", name: "徕卡经典", shortName: "经典",
            cameraName: "Leica Classic", cameraDesc: "Analog cinema look with high contrast and green shadows.",
            subtitle: "LEICA CLS",
            description: "将模拟电影质感带入数码摄影，画面通透、对比鲜明，并带有微妙的青绿色暗部韵味。",
            category: .color, accentHex: "3E8E68", isMono: false,
            cameraParamsCSV: "-30,960,212,210,204,18,-36,24,4,7,6,248,249,244,990,14,-8,12,1020,8,-8,18,975,0,0,0,0,8,240,255,140,85,14",
            ev: -0.06, contrast: 1.18, saturation: 0.94, warmth: -0.06, tint: -0.22, shadowLift: 0.02, monoTintHex: nil, defaultGrain: 0.18
        ),
        LeicaLookPreset(
            id: "cnt", code: "CNT", name: "徕卡现代", shortName: "现代",
            cameraName: "Leica Contemporary", cameraDesc: "Modern natural look with bright shadows and soft red.",
            subtitle: "LEICA CNT",
            description: "呈现自然现代的影像美学，暗部明亮柔和、色彩真实，并伴有一抹细腻温润的暖红调。",
            category: .color, accentHex: "C96A58", isMono: false,
            cameraParamsCSV: "110,940,172,174,172,-30,5,15,9,8,8,250,248,246,1025,10,-5,0,995,8,0,10,990,0,0,0,0,6,242,255,145,100,8",
            ev: 0.18, contrast: 0.96, saturation: 0.96, warmth: 0.14, tint: 0.10, shadowLift: 0.05, monoTintHex: nil, defaultGrain: 0.08
        ),
        LeicaLookPreset(
            id: "chr", code: "CHR", name: "徕卡反转片", shortName: "反转片",
            cameraName: "Leica Chrome", cameraDesc: "1970s slide film punch with rich crimson and cobalt.",
            subtitle: "LEICA CHR",
            description: "灵感源自 1970 年代经典反转片，浓郁的绯红与钴蓝色彩分离搭配扎实暗部，充满画报张力。",
            category: .color, accentHex: "C83B32", isMono: false,
            cameraParamsCSV: "-60,1180,218,214,208,-55,-6,42,4,4,3,250,247,240,1070,12,-22,4,995,-6,-18,8,980,0,0,0,0,6,242,255,120,60,10",
            ev: -0.10, contrast: 1.22, saturation: 1.18, warmth: 0.18, tint: 0.04, shadowLift: 0.01, monoTintHex: nil, defaultGrain: 0.12
        ),
        LeicaLookPreset(
            id: "etn", code: "ETN", name: "徕卡永恒", shortName: "永恒",
            cameraName: "Leica Eternal", cameraDesc: "Cinematic contrast with warm highlights and slate shadows.",
            subtitle: "LEICA ETN",
            description: "高对比电影戏剧张力，暖橙高光与冷灰石板阴影交织，专为建筑光影与街头纪实打造。",
            category: .color, accentHex: "B87A44", isMono: false,
            cameraParamsCSV: "20,1060,206,200,192,-70,-12,50,5,7,10,250,245,236,1045,16,-14,6,1005,12,-10,20,1020,0,0,0,0,12,238,255,130,65,16",
            ev: 0.04, contrast: 1.15, saturation: 1.06, warmth: 0.24, tint: -0.06, shadowLift: 0.02, monoTintHex: nil, defaultGrain: 0.20
        ),
        LeicaLookPreset(
            id: "sel", code: "SEL", name: "徕卡硒调", shortName: "硒调",
            cameraName: "Leica Selenium", cameraDesc: "Classic selenium-toned monochrome with soft contrast.",
            subtitle: "LEICA SEL",
            description: "呈现细腻优雅的暖棕灰影调与柔和反差，致敬经典暗房硒调黑白银盐印相工艺。",
            category: .monochrome, accentHex: "9A8B78", isMono: true,
            cameraParamsCSV: "20,0,196,196,196,20,20,20,6,5,4,249,246,240,1035,0,0,0,995,0,0,0,940,1,38,50,12,10,238,255,248,236,16",
            ev: 0.04, contrast: 1.10, saturation: 0.0, warmth: 0.0, tint: 0.0, shadowLift: 0.03, monoTintHex: "8B7D6B", defaultGrain: 0.22
        ),
        LeicaLookPreset(
            id: "blu", code: "BLU", name: "徕卡蓝调", shortName: "蓝调",
            cameraName: "Leica Blue", cameraDesc: "Cool steel-blue monochrome with crisp highlights.",
            subtitle: "LEICA BLU",
            description: "冷峻的钢蓝色单色影调，高光利落清脆，暗部深邃沉静，极具现代冷调黑白氛围。",
            category: .monochrome, accentHex: "4A88D8", isMono: true,
            cameraParamsCSV: "10,0,194,194,200,10,10,-40,4,6,14,244,248,254,900,0,0,0,985,0,0,0,1120,1,34,54,12,10,238,160,205,255,14",
            ev: 0.02, contrast: 1.12, saturation: 0.0, warmth: 0.0, tint: 0.0, shadowLift: 0.02, monoTintHex: "4A75A8", defaultGrain: 0.16
        ),
        LeicaLookPreset(
            id: "sep", code: "SEP", name: "徕卡棕褐调", shortName: "棕褐调",
            cameraName: "Leica Sepia", cameraDesc: "Archival warm umber monochrome darkroom toning.",
            subtitle: "LEICA SEP",
            description: "还原典藏暗房棕褐调色工艺，温润的焦茶中间调搭配柔亮纸基高光，充满年代故事感。",
            category: .monochrome, accentHex: "B28252", isMono: true,
            cameraParamsCSV: "40,0,186,186,184,0,0,0,8,6,4,251,244,230,1080,0,0,0,995,0,0,0,850,1,36,52,12,10,238,255,220,175,18",
            ev: 0.08, contrast: 1.05, saturation: 0.0, warmth: 0.0, tint: 0.0, shadowLift: 0.04, monoTintHex: "A67B51", defaultGrain: 0.24
        ),
        LeicaLookPreset(
            id: "bwh", code: "BWH", name: "高反差黑白", shortName: "高反差黑白",
            cameraName: "Leica B&W HC", cameraDesc: "High-contrast M Monochrom blacks and halide grain.",
            subtitle: "LEICA BWH",
            description: "徕卡 M Monochrom 高反差黑白风格，极致深邃的碳黑影调与经典卤化银颗粒，尽显街拍锋芒。",
            category: .monochrome, accentHex: "E2E6EC", isMono: true,
            cameraParamsCSV: "0,0,224,224,224,55,55,55,3,3,3,252,252,252,1000,0,0,0,1000,0,0,0,1000,1,42,48,10,12,238,255,255,255,26",
            ev: 0.0, contrast: 1.30, saturation: 0.0, warmth: 0.0, tint: 0.0, shadowLift: 0.0, monoTintHex: nil, defaultGrain: 0.30
        ),
        LeicaLookPreset(
            id: "g200", code: "G200", name: "柯达金 200", shortName: "柯达金 200",
            cameraName: "Kodak Gold 200", cameraDesc: "Warm golden daylight highlights and amber midtones.",
            subtitle: "KODAK G200",
            description: "捕捉温暖金黄的日光高光与怀旧琥珀色中间调，再现浓郁饱满的经典家用彩色负片氛围。",
            category: .film, accentHex: "E4AE1E", isMono: false,
            cameraParamsCSV: "100,1100,184,180,172,-110,-18,85,9,7,5,251,246,232,1050,24,-14,8,995,-4,-14,16,950,0,0,0,0,8,240,255,150,80,16",
            ev: 0.10, contrast: 1.04, saturation: 1.10, warmth: 0.38, tint: -0.03, shadowLift: 0.04, monoTintHex: nil, defaultGrain: 0.22
        ),
        LeicaLookPreset(
            id: "p400", code: "P400", name: "柯达 Portra 400", shortName: "Portra 400",
            cameraName: "Kodak Portra 400", cameraDesc: "Natural portrait skin tones and pastel highlight roll-off.",
            subtitle: "KODAK P400",
            description: "柔和自然的人像肤色表现、细腻粉彩高光过渡与宽容度极佳的精细负片颗粒。",
            category: .film, accentHex: "E69620", isMono: false,
            cameraParamsCSV: "150,880,166,170,162,-65,0,48,8,7,7,250,248,243,1025,18,-8,-8,992,16,0,18,975,0,0,0,0,10,238,255,140,80,14",
            ev: 0.16, contrast: 0.94, saturation: 0.90, warmth: 0.20, tint: 0.02, shadowLift: 0.05, monoTintHex: nil, defaultGrain: 0.18
        ),
        LeicaLookPreset(
            id: "800t", code: "800T", name: "电影卷 800T", shortName: "电影 800T",
            cameraName: "CineStill 800T", cameraDesc: "Tungsten cinema cool shadows with red halation glow.",
            subtitle: "CINE 800T",
            description: "钨丝灯平衡电影胶片风格，冷青暗部搭配迷人霓虹红晕高光，夜拍街景质感拉满。",
            category: .film, accentHex: "E30613", isMono: false,
            cameraParamsCSV: "0,1020,185,185,176,45,-15,-110,5,9,14,248,244,240,970,10,15,10,1000,25,15,35,1065,0,0,0,0,155,220,255,68,8,24",
            ev: 0.0, contrast: 1.06, saturation: 1.04, warmth: -0.35, tint: -0.10, shadowLift: 0.03, monoTintHex: nil, defaultGrain: 0.30
        )
    ]
}

struct SyncGeoResponse: Codable {
    var ok: Bool
    var time_synced: Bool?
    var gps_synced: Bool?
}

enum GalleryFilter: String, CaseIterable, Identifiable {
    case all = "全部"
    case camera = "原片"
    case film = "胶卷"
    case favorites = "收藏"
    case downloaded = "已下载"
    var id: String { rawValue }
}

enum CropAspect: String, CaseIterable, Identifiable {
    case original = "原比例"
    case r32 = "3:2"
    case r43 = "4:3"
    case r45 = "4:5"
    case r11 = "1:1"
    case r169 = "16:9"
    var id: String { rawValue }

    var ratio: Double? {
        switch self {
        case .original: return nil
        case .r32: return 3.0 / 2.0
        case .r43: return 4.0 / 3.0
        case .r45: return 4.0 / 5.0
        case .r11: return 1.0
        case .r169: return 16.0 / 9.0
        }
    }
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
    var cropAspect: CropAspect = .original
    var rotationQuarterTurns: Int = 0 // 0, 1, 2, 3 (90 deg clockwise steps)
    var straightenDegrees: Double = 0.0 // -15..+15 deg

    var isDefault: Bool {
        lookID == nil && grain == 0 && exposure == 0 && contrast == 0 &&
        highlights == 0 && shadows == 0 && saturation == 0 &&
        warmth == 0 && tint == 0 && vignette == 0 && sharpen == 0 &&
        cropAspect == .original && rotationQuarterTurns == 0 && abs(straightenDegrees) < 0.01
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
