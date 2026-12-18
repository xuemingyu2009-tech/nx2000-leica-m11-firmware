import SwiftUI

enum EditorMode: String, CaseIterable, Identifiable {
    case looks = "LOOKS"
    case adjust = "ADJUST"
    case crop = "CROP"
    var id: String { rawValue }
}

/// 1:1 Recreation of Official Leica FOTOS Looks Editor (6_风格编辑.jpg)
/// + Simple Color Grading Studio
struct PhotoEditorView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    let photo: LocalPhoto

    @State private var sourceData: Data? = nil
    @State private var baseImage: UIImage? = nil
    @State private var previewImage: UIImage? = nil
    @State private var adjustments: ColorAdjustments
    @State private var editorMode: EditorMode
    @State private var lookCategory: LookCategory = .color
    @State private var presetThumbs: [String: UIImage] = [:]
    @State private var showingOriginal: Bool = false
    @State private var showLookSliders: Bool = false
    @State private var favoriteLookIDs: Set<String> = ["cls", "brs", "sel"]
    @State private var filterFavoritesOnly: Bool = false
    @State private var isExporting: Bool = false
    @State private var selectedAdjustParam: Int = 0

    init(photo: LocalPhoto, initialMode: EditorMode = .looks, initialLookID: String? = "cls") {
        self.photo = photo
        self._editorMode = State(initialValue: initialMode)
        var initAdj = ColorAdjustments()
        initAdj.lookID = initialLookID
        var initCat: LookCategory = .color
        if let id = initialLookID, let p = LeicaLookPreset.allPresets.first(where: { $0.id == id }) {
            initAdj.grain = (id == "cls") ? 0.0 : p.defaultGrain
            initCat = p.category
        }
        self._adjustments = State(initialValue: initAdj)
        self._lookCategory = State(initialValue: initCat)
    }

    private var activePreset: LeicaLookPreset? {
        guard let id = adjustments.lookID else { return nil }
        return LeicaLookPreset.allPresets.first(where: { $0.id == id })
    }

    /// Exact ordering matching 6_风格编辑.jpg (BRS, CHR, CLS, CNT, ETN)
    private var visiblePresets: [LeicaLookPreset] {
        let base: [LeicaLookPreset]
        if filterFavoritesOnly {
            base = LeicaLookPreset.allPresets.filter { favoriteLookIDs.contains($0.id) }
        } else {
            let catItems = LeicaLookPreset.allPresets.filter { $0.category == lookCategory }
            if lookCategory == .color {
                let order = ["brs", "chr", "cls", "cnt", "etn"]
                base = order.compactMap { id in catItems.first(where: { $0.id == id }) }
            } else {
                base = catItems
            }
        }
        return base
    }

    var body: some View {
        VStack(spacing: 0) {
            // Full-Bleed Top Photo Canvas (exact 6_风格编辑.jpg edge-to-edge layout!)
            GeometryReader { geo in
                ZStack {
                    Color.black
                    if let img = (showingOriginal ? baseImage : (previewImage ?? baseImage)) {
                        Image(uiImage: img)
                            .resizable()
                            .aspectRatio(contentMode: editorMode == .crop ? .fit : .fill)
                            .frame(width: geo.size.width, height: geo.size.height)
                            .clipped()
                    } else {
                        ProgressView().tint(.white)
                    }
                }
                .overlay(alignment: .top) {
                    // Subtle floating top controls (cancel / save)
                    HStack {
                        Button { dismiss() } label: {
                            Image(systemName: "xmark")
                                .font(.system(size: 14, weight: .regular))
                                .foregroundColor(.white)
                                .frame(width: 34, height: 34)
                                .background(Color.black.opacity(0.45), in: Circle())
                        }
                        .buttonStyle(.plain)

                        Spacer()

                        Button { saveFullResolution() } label: {
                            Group {
                                if isExporting {
                                    ProgressView().tint(.white)
                                } else {
                                    Text("完成")
                                        .font(.system(size: 13.5, weight: .semibold))
                                        .foregroundColor(.white)
                                }
                            }
                            .padding(.horizontal, 14)
                            .frame(height: 32)
                            .background(Color.black.opacity(0.55), in: Capsule())
                            .overlay(Capsule().stroke(Color.white.opacity(0.24), lineWidth: 0.8))
                        }
                        .buttonStyle(.plain)
                        .disabled(isExporting)
                    }
                    .padding(.horizontal, 14)
                    .padding(.top, 10)
                }
                .overlay(alignment: .bottom) {
                    if showingOriginal {
                        Text("原图对比")
                            .font(.system(size: 12, weight: .semibold))
                            .tracking(0.8)
                            .foregroundColor(.white)
                            .padding(.horizontal, 14)
                            .padding(.vertical, 7)
                            .background(Color(hex: "161618").opacity(0.88), in: RoundedRectangle(cornerRadius: 10, style: .continuous))
                            .padding(.bottom, 16)
                    } else if let p = activePreset, editorMode == .looks {
                        // Exact 6_风格编辑.jpg Floating Look HUD Card!
                        Button {
                            withAnimation(.easeInOut(duration: 0.2)) {
                                showLookSliders.toggle()
                            }
                        } label: {
                            HStack(spacing: 14) {
                                VStack(alignment: .leading, spacing: 3) {
                                    HStack(spacing: 5) {
                                        Text(p.category == .film ? "胶片" : "徕卡")
                                            .font(.system(size: 13.5, weight: .light))
                                            .tracking(0.6)
                                            .foregroundColor(Color(hex: "B8B8BE"))
                                        Text(p.shortName)
                                            .font(.system(size: 13.5, weight: .semibold))
                                            .tracking(0.4)
                                            .foregroundColor(.white)
                                    }
                                    HStack(spacing: 8) {
                                        HStack(spacing: 3) {
                                            Text("强度")
                                                .foregroundColor(Color(hex: "9A9AA0"))
                                            Text("\(Int(round(adjustments.lookIntensity * 100)))")
                                                .fontWeight(.semibold)
                                                .foregroundColor(.white)
                                        }
                                        HStack(spacing: 3) {
                                            Text("颗粒")
                                                .foregroundColor(Color(hex: "9A9AA0"))
                                            Text("\(Int(round(adjustments.grain * 100)))")
                                                .fontWeight(.semibold)
                                                .foregroundColor(.white)
                                        }
                                    }
                                    .font(.system(size: 10, weight: .regular))
                                    .tracking(0.4)
                                }

                                ZStack {
                                    Circle()
                                        .fill(Color.white.opacity(0.14))
                                        .frame(width: 22, height: 22)
                                    Text("i")
                                        .font(.system(size: 11, weight: .semibold, design: .serif))
                                        .foregroundColor(.white)
                                }
                            }
                            .padding(.horizontal, 16)
                            .padding(.vertical, 10)
                            .background(Color(hex: "161618").opacity(0.86), in: RoundedRectangle(cornerRadius: 11, style: .continuous))
                        }
                        .buttonStyle(.plain)
                        .padding(.bottom, 14)
                    }
                }
                .contentShape(Rectangle())
                .onLongPressGesture(minimumDuration: 0.15, pressing: { p in showingOriginal = p }, perform: {})
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)

            // Bottom Pure Black Dock (exact 6_风格编辑.jpg spacing & typography!)
            VStack(spacing: 0) {
                // Optional Intensity/Grain Micro-Sliders Drawer (toggled via Look HUD or slider glyph on active card)
                if showLookSliders && editorMode == .looks && adjustments.lookID != nil {
                    VStack(spacing: 6) {
                        compactSlider(title: "风格强度", value: $adjustments.lookIntensity, range: 0...1, display: "\(Int(round(adjustments.lookIntensity * 100)))")
                        compactSlider(title: "胶片颗粒", value: $adjustments.grain, range: 0...1, display: "\(Int(round(adjustments.grain * 100)))")
                    }
                    .padding(.horizontal, 18)
                    .padding(.top, 12)
                    .padding(.bottom, 4)
                }

                // Category Row: ★   |   色彩   黑白   胶片   调色
                HStack(spacing: 0) {
                    Button {
                        editorMode = .looks
                        filterFavoritesOnly.toggle()
                    } label: {
                        Image(systemName: "star.fill")
                            .font(.system(size: 14))
                            .foregroundColor(filterFavoritesOnly ? .leicaRed : Color(hex: "C8C8CE"))
                            .frame(width: 32, height: 32)
                    }
                    .buttonStyle(.plain)

                    Spacer()

                    HStack(spacing: 16) {
                        categoryButton("色彩", active: editorMode == .looks && !filterFavoritesOnly && lookCategory == .color) {
                            editorMode = .looks
                            filterFavoritesOnly = false
                            lookCategory = .color
                        }
                        categoryButton("黑白", active: editorMode == .looks && !filterFavoritesOnly && lookCategory == .monochrome) {
                            editorMode = .looks
                            filterFavoritesOnly = false
                            lookCategory = .monochrome
                        }
                        categoryButton("胶片", active: editorMode == .looks && !filterFavoritesOnly && lookCategory == .film) {
                            editorMode = .looks
                            filterFavoritesOnly = false
                            lookCategory = .film
                        }
                        categoryButton("调色", active: editorMode == .adjust) {
                            editorMode = .adjust
                        }
                        categoryButton("裁剪", active: editorMode == .crop) {
                            editorMode = .crop
                        }
                    }
                }
                .padding(.horizontal, 16)
                .padding(.top, 12)
                .padding(.bottom, 14)

                if editorMode == .looks {
                    looksThumbnailStrip
                } else if editorMode == .adjust {
                    simpleColorGradingPanel
                } else {
                    cropAndRotatePanel
                }
            }
            .padding(.bottom, 22)
            .fixedSize(horizontal: false, vertical: true)
            .background(Color.black)
        }
        .background(Color.black.ignoresSafeArea())
        .preferredColorScheme(.dark)
        .onAppear {
            loadInitialImages()
        }
        .onChange(of: adjustments) { _, nv in
            renderPreviewAsync(nv)
        }
    }

    private func categoryButton(_ title: String, active: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(title)
                .font(.system(size: 12, weight: active ? .medium : .regular))
                .tracking(0.8)
                .foregroundColor(active ? .white : Color(hex: "6E6E74"))
        }
        .buttonStyle(.plain)
    }

    // MARK: - 1:1 Official 5-Card Portrait Look Filmstrip (6_风格编辑.jpg)
    private var looksThumbnailStrip: some View {
        ScrollView(.horizontal, showsIndicators: false) {
            HStack(spacing: 8) {
                ForEach(visiblePresets) { preset in
                    let selected = adjustments.lookID == preset.id
                    let isFav = favoriteLookIDs.contains(preset.id)

                    VStack(spacing: 8) {
                        ZStack {
                            Color(hex: "18181A")
                                .frame(width: 68, height: 88)
                                .overlay {
                                    if let thumb = presetThumbs[preset.id] {
                                        Image(uiImage: thumb)
                                            .resizable()
                                            .scaledToFill()
                                    }
                                }
                                .clipShape(RoundedRectangle(cornerRadius: 8, style: .continuous))
                                .overlay(
                                    RoundedRectangle(cornerRadius: 8, style: .continuous)
                                        .stroke(selected ? Color.white : Color.clear, lineWidth: 1.6)
                                )
                                .onTapGesture {
                                    if selected {
                                        withAnimation(.easeInOut(duration: 0.2)) {
                                            showLookSliders.toggle()
                                        }
                                    } else {
                                        adjustments.lookID = preset.id
                                        adjustments.lookIntensity = 1.0
                                        adjustments.grain = preset.defaultGrain
                                    }
                                }

                            // Exact 6_风格编辑.jpg top-left star & top-right sliders overlay on active card!
                            if selected {
                                VStack {
                                    HStack {
                                        Button {
                                            if isFav { favoriteLookIDs.remove(preset.id) }
                                            else { favoriteLookIDs.insert(preset.id) }
                                        } label: {
                                            Image(systemName: isFav ? "star.fill" : "star")
                                                .font(.system(size: 11, weight: .semibold))
                                                .foregroundColor(.white)
                                                .shadow(color: .black.opacity(0.85), radius: 2, y: 1)
                                        }
                                        .buttonStyle(.plain)

                                        Spacer()

                                        Button {
                                            withAnimation(.easeInOut(duration: 0.2)) {
                                                showLookSliders.toggle()
                                            }
                                        } label: {
                                            Image(systemName: "slider.horizontal.3")
                                                .font(.system(size: 11, weight: .semibold))
                                                .foregroundColor(.white)
                                                .shadow(color: .black.opacity(0.85), radius: 2, y: 1)
                                        }
                                        .buttonStyle(.plain)
                                    }
                                    .padding(6)
                                    Spacer()
                                }
                                .frame(width: 68, height: 88)
                            }
                        }

                        // Two-Line Stacked Label: Code + Chinese short name
                        VStack(spacing: 1) {
                            Text(preset.code)
                                .font(.system(size: 9.5, weight: selected ? .medium : .regular))
                                .tracking(0.6)
                            Text(preset.shortName)
                                .font(.system(size: 11, weight: selected ? .semibold : .regular))
                                .lineLimit(1)
                        }
                        .foregroundColor(selected ? .white : Color(hex: "8E8E93"))
                    }
                    .frame(width: 68)
                }
            }
            .padding(.horizontal, 14)
        }
    }

    // MARK: - Simple Color Grading Dock (matching Leica pure-black minimalist aesthetic)
    private struct AdjustSpec: Identifiable {
        let id: Int
        let icon: String
        let title: String
        let range: ClosedRange<Double>
    }

    private let adjustSpecs: [AdjustSpec] = [
        .init(id: 0, icon: "sun.max", title: "曝光", range: -2...2),
        .init(id: 1, icon: "circle.lefthalf.filled", title: "对比度", range: -50...50),
        .init(id: 2, icon: "sparkles", title: "高光", range: -100...100),
        .init(id: 3, icon: "moon", title: "阴影", range: -100...100),
        .init(id: 4, icon: "drop", title: "饱和度", range: -100...100),
        .init(id: 5, icon: "thermometer.medium", title: "色温", range: -50...50),
        .init(id: 6, icon: "paintpalette", title: "色调", range: -50...50),
        .init(id: 7, icon: "circle.dashed", title: "暗角", range: 0...100),
        .init(id: 8, icon: "triangle", title: "锐化", range: 0...100),
        .init(id: 9, icon: "camera.aperture", title: "颗粒", range: 0...100)
    ]

    private var simpleColorGradingPanel: some View {
        VStack(spacing: 12) {
            let spec = adjustSpecs[selectedAdjustParam]
            let binding = bindingForParam(spec.id)
            VStack(spacing: 4) {
                HStack {
                    Text(spec.title)
                        .font(.system(size: 11, weight: .medium))
                        .tracking(1.0)
                        .foregroundColor(.white)
                    Spacer()
                    Text(formatParamValue(spec.id, binding.wrappedValue))
                        .font(.system(size: 12, weight: .medium, design: .monospaced))
                        .foregroundColor(.white)
                    if !adjustments.isDefault {
                        Button("重置") {
                            adjustments = ColorAdjustments()
                        }
                        .font(.system(size: 10.5, weight: .medium))
                        .tracking(0.8)
                        .foregroundColor(Color(hex: "8E8E93"))
                        .padding(.leading, 10)
                    }
                }
                Slider(value: binding, in: spec.range)
                    .tint(.white)
            }
            .padding(.horizontal, 18)

            ScrollView(.horizontal, showsIndicators: false) {
                HStack(spacing: 10) {
                    ForEach(adjustSpecs) { item in
                        let on = selectedAdjustParam == item.id
                        let val = bindingForParam(item.id).wrappedValue
                        let modified = abs(val) > 0.01
                        Button { selectedAdjustParam = item.id } label: {
                            VStack(spacing: 5) {
                                Image(systemName: item.icon)
                                    .font(.system(size: 15, weight: .light))
                                    .foregroundColor(on ? .white : (modified ? .leicaRed : Color(hex: "8E8E93")))
                                    .frame(width: 42, height: 42)
                                    .background(Color(hex: "161618"), in: Circle())
                                    .overlay(Circle().stroke(on ? Color.white : Color.white.opacity(0.14), lineWidth: on ? 1.4 : 0.8))
                                Text(item.title)
                                    .font(.system(size: 8.5, weight: on ? .semibold : .regular))
                                    .tracking(0.5)
                                    .foregroundColor(on ? .white : Color(hex: "7E7E84"))
                            }
                        }
                        .buttonStyle(.plain)
                    }
                }
                .padding(.horizontal, 16)
            }
        }
    }

    // MARK: - Crop, 90° Rotate & ±15° Straighten Panel
    private var cropAndRotatePanel: some View {
        VStack(spacing: 14) {
            VStack(spacing: 4) {
                HStack {
                    Text("水平拉直")
                        .font(.system(size: 11, weight: .medium))
                        .tracking(0.8)
                        .foregroundColor(.white)
                    Spacer()
                    Text(String(format: "%+.1f°", adjustments.straightenDegrees))
                        .font(.system(size: 12, weight: .medium, design: .monospaced))
                        .foregroundColor(.white)
                    Button {
                        adjustments.rotationQuarterTurns = (adjustments.rotationQuarterTurns + 1) % 4
                    } label: {
                        HStack(spacing: 4) {
                            Image(systemName: "rotate.right")
                                .font(.system(size: 11, weight: .medium))
                            Text("旋转 90°")
                                .font(.system(size: 11, weight: .medium))
                        }
                        .foregroundColor(.white)
                        .padding(.horizontal, 10)
                        .padding(.vertical, 4)
                        .background(Color(hex: "222225"), in: Capsule())
                    }
                    .buttonStyle(.plain)
                    .padding(.leading, 8)

                    if adjustments.cropAspect != .original || adjustments.rotationQuarterTurns != 0 || abs(adjustments.straightenDegrees) > 0.05 {
                        Button("重置") {
                            adjustments.cropAspect = .original
                            adjustments.rotationQuarterTurns = 0
                            adjustments.straightenDegrees = 0
                        }
                        .font(.system(size: 10.5, weight: .medium))
                        .foregroundColor(Color(hex: "8E8E93"))
                        .padding(.leading, 6)
                    }
                }
                Slider(value: $adjustments.straightenDegrees, in: -15...15)
                    .tint(.white)
            }
            .padding(.horizontal, 18)

            ScrollView(.horizontal, showsIndicators: false) {
                HStack(spacing: 8) {
                    ForEach(CropAspect.allCases) { asp in
                        let on = adjustments.cropAspect == asp
                        Button { adjustments.cropAspect = asp } label: {
                            Text(asp.rawValue)
                                .font(.system(size: 12, weight: on ? .semibold : .regular))
                                .foregroundColor(on ? .black : .white)
                                .padding(.horizontal, 14)
                                .frame(height: 34)
                                .background(on ? Color.white : Color(hex: "1C1C1E"), in: Capsule())
                                .overlay(Capsule().stroke(Color.white.opacity(on ? 0 : 0.16), lineWidth: 0.8))
                        }
                        .buttonStyle(.plain)
                    }
                }
                .padding(.horizontal, 16)
            }
        }
    }

    private func bindingForParam(_ idx: Int) -> Binding<Double> {
        switch idx {
        case 0: return $adjustments.exposure
        case 1: return $adjustments.contrast
        case 2: return $adjustments.highlights
        case 3: return $adjustments.shadows
        case 4: return $adjustments.saturation
        case 5: return $adjustments.warmth
        case 6: return $adjustments.tint
        case 7: return $adjustments.vignette
        case 8: return $adjustments.sharpen
        default:
            return Binding(
                get: { adjustments.grain * 100.0 },
                set: { adjustments.grain = $0 / 100.0 }
            )
        }
    }

    private func formatParamValue(_ idx: Int, _ v: Double) -> String {
        if idx == 0 { return String(format: "%+.1f EV", v) }
        return String(format: "%+.0f", v)
    }

    private func compactSlider(title: String, value: Binding<Double>, range: ClosedRange<Double>, display: String) -> some View {
        HStack(spacing: 10) {
            Text(title)
                .font(.system(size: 10, weight: .medium))
                .tracking(0.8)
                .foregroundColor(Color(hex: "8E8E93"))
                .frame(width: 64, alignment: .leading)
            Slider(value: value, in: range)
                .tint(.white)
            Text(display)
                .font(.system(size: 11, design: .monospaced))
                .foregroundColor(.white)
                .frame(width: 32, alignment: .trailing)
        }
    }

    private func loadInitialImages() {
        guard baseImage == nil else { return }
        let hasLocal = sync.hasLocalFile(for: photo)
        let localURL = sync.localFileURL(for: photo)
        let remoteURL = sync.client.fullFileURL(for: photo.id, download: false)
        let initAdj = adjustments
        let presets = LeicaLookPreset.allPresets
        Task.detached(priority: .userInitiated) {
            var rawData: Data? = nil
            if hasLocal {
                rawData = try? Data(contentsOf: localURL)
            } else if let rurl = remoteURL,
                      let (data, _) = try? await LeicaCameraClient.mediaSession.data(from: rurl) {
                rawData = data
            }
            guard let rawData, let ui = UIImage(data: rawData) else { return }
            await MainActor.run {
                self.sourceData = rawData
                self.baseImage = ui
                if initAdj.isDefault {
                    self.previewImage = ui
                }
            }
            if !initAdj.isDefault {
                let rendered = LeicaColorEngine.shared.renderPreview(image: ui, adjustments: initAdj, maxEdge: 1200)
                await MainActor.run {
                    self.previewImage = rendered
                }
            }
            let thumbs = LeicaColorEngine.shared.renderAllPresetThumbnails(image: ui, presets: presets, size: 180)
            await MainActor.run {
                self.presetThumbs = thumbs
            }
        }
    }

    private func renderPreviewAsync(_ adj: ColorAdjustments) {
        guard let base = baseImage else { return }
        Task.detached(priority: .userInitiated) {
            let rendered = LeicaColorEngine.shared.renderPreview(image: base, adjustments: adj, maxEdge: 1200)
            await MainActor.run {
                self.previewImage = rendered
            }
        }
    }

    private func saveFullResolution() {
        isExporting = true
        let rawSrc = sourceData
        let hasLocal = sync.hasLocalFile(for: photo)
        let srcURL = sync.localFileURL(for: photo)
        let fallbackImg = baseImage
        let adj = adjustments
        let lookName = activePreset?.name
        Task.detached(priority: .userInitiated) {
            let data: Data?
            if let rawSrc {
                data = LeicaColorEngine.shared.exportFullResJPEG(sourceData: rawSrc, adjustments: adj)
            } else if hasLocal {
                data = LeicaColorEngine.shared.exportFullResJPEG(sourceFileURL: srcURL, adjustments: adj)
            } else if let img = fallbackImg {
                let rendered = LeicaColorEngine.shared.renderPreview(image: img, adjustments: adj, maxEdge: 4096)
                data = rendered.jpegData(compressionQuality: 0.94)
            } else {
                data = nil
            }
            await MainActor.run {
                self.isExporting = false
                if let data {
                    self.sync.saveEditedCopy(original: self.photo, jpegData: data, lookName: lookName)
                    self.dismiss()
                } else {
                    self.sync.showToast("导出失败")
                }
            }
        }
    }
}
