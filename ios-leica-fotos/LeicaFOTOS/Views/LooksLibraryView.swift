import SwiftUI

/// 1:1 Leica Looks Library & Camera 6-Slot Manager
struct LooksLibraryView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        NavigationStack {
            ScrollView(showsIndicators: false) {
                VStack(alignment: .leading, spacing: 22) {
                    // Camera 6-Slot Strip (minimalist Leica flat cards)
                    VStack(alignment: .leading, spacing: 10) {
                        HStack {
                            Text("相机外观槽位 · LEICA M11")
                                .font(.system(size: 11.5, weight: .regular))
                                .tracking(0.6)
                                .foregroundColor(Color(hex: "8E8E93"))
                            Spacer()
                            Text(sync.isConnected ? "已连接" : "离线")
                                .font(.system(size: 12, weight: .regular))
                                .foregroundColor(sync.isConnected ? .white : Color(hex: "6E6E74"))
                        }

                        ScrollView(.horizontal, showsIndicators: false) {
                            HStack(spacing: 8) {
                                let slots = sync.cameraLooks.isEmpty ? defaultSlots : sync.cameraLooks
                                ForEach(slots) { slot in
                                    VStack(spacing: 4) {
                                        Text("槽位 \(slot.slot + 1)")
                                            .font(.system(size: 9.5, weight: .regular))
                                            .foregroundColor(Color(hex: "6E6E74"))
                                        if slot.used {
                                            LeicaStackedLookCode(code: slot.code, size: 9, color: .white)
                                        } else {
                                            Text("—")
                                                .font(.system(size: 14, weight: .light))
                                                .foregroundColor(Color(hex: "4A4A50"))
                                        }
                                    }
                                    .frame(width: 68, height: 60)
                                    .background(Color(hex: "161618"), in: RoundedRectangle(cornerRadius: 10, style: .continuous))
                                    .overlay(
                                        RoundedRectangle(cornerRadius: 10, style: .continuous)
                                            .stroke(slot.used ? Color.white.opacity(0.24) : Color.white.opacity(0.08), lineWidth: 0.9)
                                    )
                                }
                            }
                        }
                    }
                    .padding(.horizontal, 16)

                    ForEach(LookCategory.allCases) { cat in
                        lookCategorySection(cat)
                    }
                }
                .padding(.top, 12)
                .padding(.bottom, 30)
            }
            .background(Color.black.ignoresSafeArea())
            .navigationTitle("徕卡外观")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarLeading) {
                    Button { dismiss() } label: {
                        Image(systemName: "xmark")
                            .font(.system(size: 14, weight: .light))
                            .foregroundColor(.white)
                    }
                }
            }
            .navigationDestination(for: LeicaLookPreset.self) { preset in
                LookTransferDetailView(preset: preset)
                    .environmentObject(sync)
            }
        }
        .preferredColorScheme(.dark)
    }

    @ViewBuilder
    private func lookCategorySection(_ cat: LookCategory) -> some View {
        let items = LeicaLookPreset.allPresets.filter { $0.category == cat }
        VStack(alignment: .leading, spacing: 10) {
            Text(cat.sectionTitle)
                .font(.system(size: 11.5, weight: .regular))
                .tracking(0.6)
                .foregroundColor(Color(hex: "8E8E93"))
                .padding(.horizontal, 16)

            VStack(spacing: 1) {
                ForEach(items) { preset in
                    NavigationLink(value: preset) {
                        lookRow(preset: preset)
                    }
                    .buttonStyle(.plain)
                }
            }
        }
    }

    @ViewBuilder
    private func lookRow(preset: LeicaLookPreset) -> some View {
        let installed = sync.cameraLooks.first(where: { $0.used && $0.code == preset.code })
        HStack(spacing: 14) {
            LeicaStackedLookCode(code: preset.code, prefix: preset.category == .film ? "FILM" : "LEICA", size: 9.5, color: .white)
                .frame(width: 48, height: 48)
                .background(Color(hex: "1C1C1E"), in: RoundedRectangle(cornerRadius: 8, style: .continuous))
                .overlay(
                    RoundedRectangle(cornerRadius: 8, style: .continuous)
                        .stroke(Color.white.opacity(0.12), lineWidth: 0.8)
                )

            VStack(alignment: .leading, spacing: 3) {
                HStack(spacing: 8) {
                    Text(preset.name)
                        .font(.system(size: 16, weight: .regular))
                        .foregroundColor(.white)
                    if let inst = installed {
                        Text("槽位 \(inst.slot + 1)")
                            .font(.system(size: 9.5, weight: .medium))
                            .foregroundColor(.white)
                            .padding(.horizontal, 6)
                            .padding(.vertical, 2)
                            .overlay(
                                RoundedRectangle(cornerRadius: 4, style: .continuous)
                                    .stroke(Color.white.opacity(0.32), lineWidth: 0.8)
                            )
                    }
                }
                Text(preset.description)
                    .font(.system(size: 12.5))
                    .foregroundColor(Color(hex: "8E8E93"))
                    .lineLimit(2)
            }

            Spacer()

            Image(systemName: "chevron.right")
                .font(.system(size: 12, weight: .light))
                .foregroundColor(Color(hex: "6E6E74"))
        }
        .padding(.horizontal, 16)
        .padding(.vertical, 12)
        .background(Color(hex: "121214"))
    }

    private var defaultSlots: [CameraLookSlot] {
        [
            CameraLookSlot(slot: 0, used: true, code: "BRS", name: "Leica Brass", desc: "", mono: false),
            CameraLookSlot(slot: 1, used: true, code: "CLS", name: "Leica Classic", desc: "", mono: false),
            CameraLookSlot(slot: 2, used: true, code: "SEL", name: "Leica Selenium", desc: "", mono: true),
            CameraLookSlot(slot: 3, used: false, code: "", name: "", desc: "", mono: false),
            CameraLookSlot(slot: 4, used: false, code: "", name: "", desc: "", mono: false),
            CameraLookSlot(slot: 5, used: false, code: "", name: "", desc: "", mono: false)
        ]
    }
}

/// Official Leica editorial Look copy (Simplified Chinese)
private func editorialCopy(for preset: LeicaLookPreset) -> String {
    preset.description
}

/// 1:1 Recreation of Official Leica FOTOS Split-Screen Look Transfer (7_风格传输.jpg & 24_Q3_Selenium.jpg)
struct LookTransferDetailView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    let preset: LeicaLookPreset

    @State private var splitRatio: CGFloat = 0.50
    @State private var sampleIndex: Int = 0
    @State private var origImage: UIImage? = nil
    @State private var styledImage: UIImage? = nil
    @State private var targetSlot: Int = 0
    @State private var isInstalling: Bool = false

    private var samplePhotos: [LocalPhoto] {
        Array(sync.allDisplayPhotos.prefix(3))
    }

    private var shortTitle: String {
        preset.shortName
    }

    private var installedSlot: Int? {
        sync.cameraLooks.first(where: { $0.used && $0.code == preset.code })?.slot
    }

    var body: some View {
        VStack(spacing: 0) {
            // Exact 7_风格传输.jpg Top Header:  <     Brass  LEICA/BRS
            ZStack {
                HStack(spacing: 9) {
                    Text(shortTitle)
                        .font(.system(size: 19, weight: .semibold))
                        .foregroundColor(.white)
                    LeicaStackedLookCode(code: preset.code, prefix: preset.category == .film ? "FILM" : "LEICA", size: 9.5, color: .white)
                }

                HStack {
                    Button { dismiss() } label: {
                        Image(systemName: "chevron.left")
                            .font(.system(size: 20, weight: .light))
                            .foregroundColor(.white)
                            .frame(width: 44, height: 44, alignment: .leading)
                    }
                    .buttonStyle(.plain)
                    Spacer()
                }
            }
            .padding(.horizontal, 16)
            .frame(height: 50)
            .background(Color.black)

            // FULL-WIDTH EDGE-TO-EDGE Split Comparison Canvas (zero margins, zero corner radius — exact 7_风格传输.jpg!)
            GeometryReader { geo in
                let w = geo.size.width
                let h = geo.size.height
                let divX = max(20, min(w - 20, w * splitRatio))

                ZStack {
                    if let styled = styledImage {
                        Image(uiImage: styled)
                            .resizable()
                            .scaledToFill()
                            .frame(width: w, height: h)
                            .clipped()
                    } else {
                        Color(hex: "141416")
                    }

                    if let orig = origImage {
                        Image(uiImage: orig)
                            .resizable()
                            .scaledToFill()
                            .frame(width: w, height: h)
                            .clipped()
                            .mask(
                                HStack(spacing: 0) {
                                    Rectangle().frame(width: divX)
                                    Spacer(minLength: 0)
                                }
                            )
                    }

                    // Pure Typographic Floating Labels (NO capsule pill — exact 7_风格传输.jpg & 24_Q3_Selenium.jpg!)
                    VStack {
                        HStack {
                            Text("原图")
                                .font(.system(size: 13.5, weight: .medium))
                                .tracking(0.6)
                                .foregroundColor(.white)
                                .shadow(color: .black.opacity(0.65), radius: 4, y: 1)
                                .frame(maxWidth: .infinity)
                            Text("风格效果")
                                .font(.system(size: 13.5, weight: .medium))
                                .tracking(0.6)
                                .foregroundColor(.white)
                                .shadow(color: .black.opacity(0.65), radius: 4, y: 1)
                                .frame(maxWidth: .infinity)
                        }
                        .padding(.top, 16)
                        Spacer()
                    }

                    // Razor-thin vertical white divider line
                    Rectangle()
                        .fill(Color.white.opacity(0.75))
                        .frame(width: 1, height: h)
                        .position(x: divX, y: h / 2)

                    // Minimalist floating <   > chevrons (NO circle box — exact 24_Q3_Selenium.jpg!)
                    HStack(spacing: 16) {
                        Image(systemName: "chevron.left")
                            .font(.system(size: 13, weight: .medium))
                            .foregroundColor(.white)
                            .shadow(color: .black.opacity(0.85), radius: 3, y: 1)
                        Image(systemName: "chevron.right")
                            .font(.system(size: 13, weight: .medium))
                            .foregroundColor(.white)
                            .shadow(color: .black.opacity(0.85), radius: 3, y: 1)
                    }
                    .position(x: divX, y: h / 2)
                }
                .contentShape(Rectangle())
                .gesture(
                    DragGesture(minimumDistance: 0)
                        .onChanged { g in
                            splitRatio = max(0.06, min(0.94, g.location.x / max(1, w)))
                        }
                )
            }
            .frame(height: 318)

            // 3 Sample Thumbnails Strip (offset slightly right-of-center with crisp red border on active — exact 7_风格传输.jpg!)
            if !samplePhotos.isEmpty {
                HStack(spacing: 0) {
                    Spacer(minLength: 120)
                    HStack(spacing: 14) {
                        ForEach(Array(samplePhotos.enumerated()), id: \.element.id) { idx, item in
                            let on = idx == sampleIndex
                            Button {
                                sampleIndex = idx
                                loadSplitImages()
                            } label: {
                                Color(hex: "161618")
                                    .frame(width: 64, height: 64)
                                    .overlay(GalleryThumbnailImage(photo: item))
                                    .clipShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
                                    .overlay(
                                        RoundedRectangle(cornerRadius: 10, style: .continuous)
                                            .stroke(on ? Color.leicaRed : Color.clear, lineWidth: 2)
                                    )
                            }
                            .buttonStyle(.plain)
                        }
                    }
                    .padding(.trailing, 18)
                }
                .padding(.top, 20)
                .padding(.bottom, 20)
            }

            // Hairline Divider
            Rectangle()
                .fill(Color.white.opacity(0.14))
                .frame(height: 0.7)
                .padding(.horizontal, 18)

            // Centered Editorial Description (exact 7_风格传输.jpg & 24_Q3_Selenium.jpg typography!)
            Text(editorialCopy(for: preset))
                .font(.system(size: 15, weight: .regular))
                .lineSpacing(4.5)
                .multilineTextAlignment(.center)
                .foregroundColor(Color(hex: "8E8E93"))
                .padding(.horizontal, 26)
                .padding(.vertical, 28)

            // Hairline Divider
            Rectangle()
                .fill(Color.white.opacity(0.14))
                .frame(height: 0.7)
                .padding(.horizontal, 18)

            Spacer(minLength: 14)

            // Subtle Camera Slot Selector + Official Outlined Transfer Button (exact 24_Q3_Selenium.jpg!)
            VStack(spacing: 14) {
                HStack {
                    Text("安装至相机槽位")
                        .font(.system(size: 12.5, weight: .regular))
                        .foregroundColor(Color(hex: "6E6E74"))
                    Spacer()
                    HStack(spacing: 6) {
                        ForEach(0..<6, id: \.self) { slotIdx in
                            let sel = targetSlot == slotIdx
                            Button { targetSlot = slotIdx } label: {
                                Text("\(slotIdx + 1)")
                                    .font(.system(size: 11, weight: sel ? .semibold : .regular))
                                    .foregroundColor(sel ? .white : Color(hex: "6E6E74"))
                                    .frame(width: 24, height: 22)
                                    .background(sel ? Color(hex: "242426") : Color.clear, in: RoundedRectangle(cornerRadius: 5))
                                    .overlay(
                                        RoundedRectangle(cornerRadius: 5)
                                            .stroke(sel ? Color.white.opacity(0.45) : Color.white.opacity(0.14), lineWidth: 0.8)
                                    )
                            }
                            .buttonStyle(.plain)
                        }
                    }
                }

                // Official Leica Minimalist Outlined Transfer Button (24_Q3_Selenium.jpg!)
                Button {
                    isInstalling = true
                    Task {
                        _ = await sync.installLookToCamera(preset, slot: targetSlot)
                        isInstalling = false
                    }
                } label: {
                    HStack(spacing: 8) {
                        if isInstalling { ProgressView().tint(.white) }
                        Text("传输到 LEICA M11（槽位 \(targetSlot + 1)）")
                            .font(.system(size: 16, weight: .regular))
                            .foregroundColor(.white)
                    }
                    .frame(maxWidth: .infinity)
                    .frame(height: 52)
                    .background(Color.black, in: RoundedRectangle(cornerRadius: 10, style: .continuous))
                    .overlay(
                        RoundedRectangle(cornerRadius: 10, style: .continuous)
                            .stroke(Color.white.opacity(0.32), lineWidth: 1)
                    )
                }
                .buttonStyle(.plain)
                .disabled(isInstalling)

                if installedSlot == targetSlot {
                    Button {
                        Task { await sync.removeLookFromCamera(slot: targetSlot) }
                    } label: {
                        Text("从相机槽位移除")
                            .font(.system(size: 13, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                            .frame(maxWidth: .infinity)
                            .frame(height: 36)
                    }
                    .buttonStyle(.plain)
                }
            }
            .padding(.horizontal, 18)
            .padding(.bottom, 26)
        }
        .background(Color.black.ignoresSafeArea())
        .navigationBarHidden(true)
        .preferredColorScheme(.dark)
        .onAppear {
            if let existing = installedSlot {
                targetSlot = existing
            } else if let firstEmpty = sync.cameraLooks.first(where: { !$0.used })?.slot {
                targetSlot = firstEmpty
            }
            loadSplitImages()
        }
    }

    private func loadSplitImages() {
        guard sampleIndex < samplePhotos.count else { return }
        let sample = samplePhotos[sampleIndex]
        let hasLocal = sync.hasLocalFile(for: sample)
        let localURL = sync.localFileURL(for: sample)
        let remoteURL = sync.client.fullFileURL(for: sample.id, download: false)
        let p = preset
        Task.detached(priority: .userInitiated) {
            var ui: UIImage? = nil
            if hasLocal {
                ui = UIImage(contentsOfFile: localURL.path)
            } else if let rurl = remoteURL,
                      let (data, _) = try? await LeicaCameraClient.mediaSession.data(from: rurl) {
                ui = UIImage(data: data)
            }
            guard let ui else { return }
            let clean = LeicaColorEngine.shared.renderPreview(image: ui, adjustments: ColorAdjustments(), maxEdge: 960)
            var adj = ColorAdjustments()
            adj.lookID = p.id
            adj.lookIntensity = 1.0
            adj.grain = p.defaultGrain
            let styled = LeicaColorEngine.shared.renderPreview(image: ui, adjustments: adj, maxEdge: 960)
            await MainActor.run {
                self.origImage = clean
                self.styledImage = styled
            }
        }
    }
}
