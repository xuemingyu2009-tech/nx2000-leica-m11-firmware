import SwiftUI

enum EditorMode: String, CaseIterable, Identifiable {
    case looks = "Leica Looks"
    case adjust = "简单调色"
    var id: String { rawValue }
}

/// Official Leica FOTOS Look & Simple Color Grading Studio (6_风格编辑.jpg)
struct PhotoEditorView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    let photo: LocalPhoto

    @State private var baseImage: UIImage? = nil
    @State private var previewImage: UIImage? = nil
    @State private var adjustments: ColorAdjustments
    @State private var editorMode: EditorMode
    @State private var lookCategory: LookCategory = .color
    @State private var presetThumbs: [String: UIImage] = [:]
    @State private var showingOriginal: Bool = false
    @State private var isExporting: Bool = false
    @State private var selectedAdjustParam: Int = 0

    init(photo: LocalPhoto, initialMode: EditorMode = .looks, initialLookID: String? = nil) {
        self.photo = photo
        self._editorMode = State(initialValue: initialMode)
        var initAdj = ColorAdjustments()
        initAdj.lookID = initialLookID
        if let id = initialLookID, let p = LeicaLookPreset.allPresets.first(where: { $0.id == id }) {
            initAdj.grain = p.defaultGrain
        }
        self._adjustments = State(initialValue: initAdj)
    }

    private var activePreset: LeicaLookPreset? {
        guard let id = adjustments.lookID else { return nil }
        return LeicaLookPreset.allPresets.first(where: { $0.id == id })
    }

    var body: some View {
        VStack(spacing: 0) {
            // Top Bar
            HStack {
                Button("取消") { dismiss() }
                    .font(.system(size: 15))
                    .foregroundColor(.white.opacity(0.85))
                Spacer()
                Picker("", selection: $editorMode) {
                    ForEach(EditorMode.allCases) { m in
                        Text(m.rawValue).tag(m)
                    }
                }
                .pickerStyle(.segmented)
                .frame(width: 204)
                Spacer()
                Button {
                    saveFullResolution()
                } label: {
                    if isExporting {
                        ProgressView().tint(.white)
                    } else {
                        Text("保存")
                            .font(.system(size: 15, weight: .semibold))
                            .foregroundColor(.leicaRed)
                    }
                }
                .disabled(isExporting)
            }
            .padding(.horizontal, 16)
            .padding(.vertical, 10)

            // Live GPU Preview Canvas (perfectly centered; press & hold to compare Original)
            ZStack {
                Color.black
                if let img = (showingOriginal ? baseImage : (previewImage ?? baseImage)) {
                    Image(uiImage: img)
                        .resizable()
                        .scaledToFit()
                        .padding(.horizontal, 10)
                        .padding(.vertical, 12)
                } else {
                    ProgressView().tint(.white)
                }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .overlay(alignment: .bottom) {
                if showingOriginal {
                    Text("ORIGINAL")
                        .font(.system(size: 11, weight: .bold))
                        .tracking(1.4)
                        .foregroundColor(.white)
                        .padding(.horizontal, 12)
                        .padding(.vertical, 5)
                        .background(Color.black.opacity(0.72), in: Capsule())
                        .padding(.bottom, 12)
                } else if let p = activePreset, editorMode == .looks {
                    VStack(spacing: 2) {
                        Text(p.name.uppercased())
                            .font(.system(size: 11, weight: .semibold))
                            .tracking(1.2)
                            .foregroundColor(.white)
                        Text("INTENSITY \(Int(adjustments.lookIntensity * 100))   GRAIN \(Int(adjustments.grain * 100))")
                            .font(.system(size: 9, weight: .medium, design: .monospaced))
                            .foregroundColor(.white.opacity(0.72))
                    }
                    .padding(.horizontal, 14)
                    .padding(.vertical, 6)
                    .background(Color.black.opacity(0.66), in: Capsule())
                    .padding(.bottom, 10)
                }
            }
            .contentShape(Rectangle())
            .onLongPressGesture(minimumDuration: 0.15, pressing: { p in showingOriginal = p }, perform: {})

            // Bottom Tool Panel (fixed height so labels NEVER clip on any iPhone)
            VStack(spacing: 12) {
                if editorMode == .looks {
                    looksPanel
                } else {
                    simpleColorGradingPanel
                }
            }
            .padding(.top, 12)
            .padding(.bottom, 22)
            .fixedSize(horizontal: false, vertical: true)
            .background(Color(hex: "0C0D10"))
            .overlay(Divider(), alignment: .top)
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

    // MARK: - Panel 1: Leica Looks Selector (exact 6_风格编辑.jpg layout)
    private var looksPanel: some View {
        VStack(spacing: 12) {
            // Intensity & Grain Sliders when a Look is active
            if adjustments.lookID != nil {
                VStack(spacing: 6) {
                    compactSlider(title: "强度", value: $adjustments.lookIntensity, range: 0...1, display: "\(Int(adjustments.lookIntensity * 100))%")
                    compactSlider(title: "颗粒", value: $adjustments.grain, range: 0...1, display: "\(Int(adjustments.grain * 100))")
                }
                .padding(.horizontal, 18)
            }

            // Category Tabs: COLOR | MONOCHROME | FILM
            HStack(spacing: 22) {
                Button {
                    adjustments.lookID = nil
                    adjustments.grain = 0
                } label: {
                    Text("原图")
                        .font(.system(size: 11, weight: adjustments.lookID == nil ? .bold : .medium))
                        .foregroundColor(adjustments.lookID == nil ? .white : .gray)
                }
                ForEach(LookCategory.allCases) { cat in
                    let on = lookCategory == cat
                    Button { lookCategory = cat } label: {
                        Text(cat.rawValue)
                            .font(.system(size: 11, weight: on ? .bold : .medium))
                            .tracking(1.1)
                            .foregroundColor(on ? .white : .gray)
                    }
                }
            }

            // Horizontal Filmstrip of Live-Rendered Look Thumbnails (LEICA BRS, CLS, CNT...)
            let items = LeicaLookPreset.allPresets.filter { $0.category == lookCategory }
            ScrollView(.horizontal, showsIndicators: false) {
                HStack(spacing: 10) {
                    ForEach(items) { preset in
                        let selected = adjustments.lookID == preset.id
                        Button {
                            adjustments.lookID = preset.id
                            adjustments.lookIntensity = 1.0
                            adjustments.grain = preset.defaultGrain
                        } label: {
                            VStack(spacing: 6) {
                                Color.leicaSurface
                                    .frame(width: 64, height: 74)
                                    .overlay {
                                        if let thumb = presetThumbs[preset.id] {
                                            Image(uiImage: thumb)
                                                .resizable()
                                                .scaledToFill()
                                        }
                                    }
                                    .clipShape(RoundedRectangle(cornerRadius: 6, style: .continuous))
                                    .overlay(
                                        RoundedRectangle(cornerRadius: 6, style: .continuous)
                                            .stroke(selected ? Color.leicaRed : Color.white.opacity(0.14), lineWidth: selected ? 2.2 : 0.8)
                                    )
                                Text(preset.subtitle)
                                    .font(.system(size: 9, weight: selected ? .bold : .medium))
                                    .tracking(0.6)
                                    .foregroundColor(selected ? .white : .gray)
                                    .lineLimit(1)
                            }
                            .frame(width: 72)
                        }
                        .buttonStyle(.plain)
                    }
                }
                .padding(.horizontal, 16)
            }
        }
    }

    // MARK: - Panel 2: Simple Color Grading (曝光/对比度/高光/阴影/饱和度/色温/色调/暗角/锐化)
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
        .init(id: 3, icon: "moon.fill", title: "阴影", range: -100...100),
        .init(id: 4, icon: "drop.halffull", title: "饱和度", range: -100...100),
        .init(id: 5, icon: "thermometer.medium", title: "色温", range: -50...50),
        .init(id: 6, icon: "paintpalette", title: "色调", range: -50...50),
        .init(id: 7, icon: "circle.dashed", title: "暗角", range: 0...100),
        .init(id: 8, icon: "triangle", title: "锐化", range: 0...100),
        .init(id: 9, icon: "camera.aperture", title: "颗粒", range: 0...100)
    ]

    private var simpleColorGradingPanel: some View {
        VStack(spacing: 14) {
            let spec = adjustSpecs[selectedAdjustParam]
            let binding = bindingForParam(spec.id)
            VStack(spacing: 6) {
                HStack {
                    Text(spec.title)
                        .font(.system(size: 13, weight: .semibold))
                        .foregroundColor(.white)
                    Spacer()
                    Text(formatParamValue(spec.id, binding.wrappedValue))
                        .font(.system(size: 13, weight: .medium, design: .monospaced))
                        .foregroundColor(.leicaRed)
                    if !adjustments.isDefault {
                        Button("重置") {
                            adjustments = ColorAdjustments()
                        }
                        .font(.system(size: 12))
                        .foregroundColor(.gray)
                        .padding(.leading, 8)
                    }
                }
                Slider(value: binding, in: spec.range)
                    .tint(.leicaRed)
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
                                    .font(.system(size: 16))
                                    .foregroundColor(on ? .white : (modified ? .leicaRed : .gray))
                                    .frame(width: 44, height: 44)
                                    .background(on ? Color.leicaSurface : Color.leicaCard, in: Circle())
                                    .overlay(Circle().stroke(on ? Color.leicaRed : Color.leicaBorder, lineWidth: on ? 1.5 : 0.8))
                                Text(item.title)
                                    .font(.system(size: 10, weight: on ? .semibold : .regular))
                                    .foregroundColor(on ? .white : .gray)
                            }
                        }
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
                .font(.system(size: 11, weight: .medium))
                .foregroundColor(.gray)
                .frame(width: 34, alignment: .leading)
            Slider(value: value, in: range)
                .tint(.white)
            Text(display)
                .font(.system(size: 11, design: .monospaced))
                .foregroundColor(.white)
                .frame(width: 40, alignment: .trailing)
        }
    }

    private func loadInitialImages() {
        guard baseImage == nil else { return }
        let url = sync.localFileURL(for: photo)
        let initAdj = adjustments
        let presets = LeicaLookPreset.allPresets
        Task.detached(priority: .userInitiated) {
            guard let ui = UIImage(contentsOfFile: url.path) else { return }
            await MainActor.run {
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
        let srcURL = sync.localFileURL(for: photo)
        let adj = adjustments
        let lookName = activePreset?.name
        Task.detached(priority: .userInitiated) {
            let data = LeicaColorEngine.shared.exportFullResJPEG(sourceFileURL: srcURL, adjustments: adj)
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
