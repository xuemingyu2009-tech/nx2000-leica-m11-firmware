import SwiftUI

/// Official Leica Looks Store & Camera Transfer Hub (7_风格传输.jpg & 24..28.jpg)
struct LooksLibraryView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss
    @State private var selectedPreset: LeicaLookPreset? = nil

    var body: some View {
        NavigationStack {
            ScrollView {
                VStack(alignment: .leading, spacing: 18) {
                    // Installed Camera Slots Strip (Slots 1..6 live from NX2000 M11-LOOKS.CFG)
                    VStack(alignment: .leading, spacing: 10) {
                        HStack {
                            Text("相机已安装风格槽位 (LEICA M11-P)")
                                .font(.system(size: 12, weight: .semibold))
                                .tracking(0.8)
                                .foregroundColor(.gray)
                            Spacer()
                            Text(sync.isConnected ? "已联机" : "离线预览")
                                .font(.system(size: 11, weight: .semibold))
                                .foregroundColor(sync.isConnected ? .green : .gray)
                        }

                        ScrollView(.horizontal, showsIndicators: false) {
                            HStack(spacing: 8) {
                                let slots = sync.cameraLooks.isEmpty ? defaultSlots : sync.cameraLooks
                                ForEach(slots) { s in
                                    VStack(spacing: 4) {
                                        Text("SLOT \(s.slot + 1)")
                                            .font(.system(size: 9, weight: .bold))
                                            .foregroundColor(.gray)
                                        Text(s.used ? s.code : "空")
                                            .font(.system(size: 14, weight: .bold))
                                            .foregroundColor(s.used ? .white : .gray.opacity(0.6))
                                        Text(s.used ? s.name : "可安装")
                                            .font(.system(size: 9))
                                            .foregroundColor(.gray)
                                            .lineLimit(1)
                                    }
                                    .frame(width: 78, height: 64)
                                    .background(Color.leicaCard, in: RoundedRectangle(cornerRadius: 10))
                                    .overlay(
                                        RoundedRectangle(cornerRadius: 10)
                                            .stroke(s.used ? Color.white.opacity(0.22) : Color.leicaBorder, lineWidth: 0.8)
                                    )
                                }
                            }
                        }
                    }
                    .padding(.horizontal, 16)

                    // Categorized Leica Looks List
                    ForEach(LookCategory.allCases) { cat in
                        lookCategorySection(cat)
                    }
                }
                .padding(.vertical, 14)
            }
            .background(Color.black.ignoresSafeArea())
            .navigationTitle("Leica Looks")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarLeading) {
                    Button("关闭") { dismiss() }
                        .foregroundColor(.white)
                }
            }
            .navigationDestination(item: $selectedPreset) { preset in
                LookTransferDetailView(preset: preset)
                    .environmentObject(sync)
            }
        }
        .preferredColorScheme(.dark)
    }

    @ViewBuilder
    private func lookCategorySection(_ cat: LookCategory) -> some View {
        let heading = cat == .color ? "LEICA COLOR LOOKS" : (cat == .monochrome ? "LEICA MONOCHROME LOOKS" : "CLASSIC FILM RECIPES")
        let items = LeicaLookPreset.allPresets.filter { $0.category == cat }
        VStack(alignment: .leading, spacing: 10) {
            Text(heading)
                .font(.system(size: 12, weight: .bold))
                .tracking(1.1)
                .foregroundColor(.gray)
                .padding(.horizontal, 16)

            VStack(spacing: 10) {
                ForEach(items) { preset in
                    lookRowCard(preset: preset)
                }
            }
            .padding(.horizontal, 16)
        }
    }

    private func lookRowCard(preset: LeicaLookPreset) -> some View {
        let installedSlot = sync.cameraLooks.first(where: { $0.used && $0.code == preset.code })?.slot
        return Button {
            selectedPreset = preset
        } label: {
            HStack(spacing: 14) {
                ZStack {
                    RoundedRectangle(cornerRadius: 10, style: .continuous)
                        .fill(Color(hex: "141820"))
                    VStack(spacing: 4) {
                        Circle().fill(Color.leicaRed).frame(width: 7, height: 7)
                        Text(preset.code)
                            .font(.system(size: 14, weight: .bold))
                            .foregroundColor(.white)
                        RoundedRectangle(cornerRadius: 2)
                            .fill(preset.accentColor)
                            .frame(width: 36, height: 4)
                    }
                }
                .frame(width: 60, height: 60)
                .overlay(RoundedRectangle(cornerRadius: 10).stroke(Color.leicaBorder, lineWidth: 0.8))

                VStack(alignment: .leading, spacing: 4) {
                    HStack(spacing: 6) {
                        Text(preset.name)
                            .font(.system(size: 15, weight: .semibold))
                            .foregroundColor(.white)
                        if let slot = installedSlot {
                            Text("槽位 \(slot + 1) 已安装")
                                .font(.system(size: 10, weight: .semibold))
                                .foregroundColor(.green)
                                .padding(.horizontal, 6)
                                .padding(.vertical, 2)
                                .background(Color.green.opacity(0.16), in: Capsule())
                        }
                    }
                    Text(preset.description)
                        .font(.system(size: 12))
                        .foregroundColor(.gray)
                        .lineLimit(2)
                        .multilineTextAlignment(.leading)
                }
                Spacer()
                Image(systemName: "chevron.right")
                    .foregroundColor(.gray)
            }
            .padding(12)
            .background(Color.leicaCard, in: RoundedRectangle(cornerRadius: 14))
            .overlay(RoundedRectangle(cornerRadius: 14).stroke(Color.leicaBorder, lineWidth: 0.8))
        }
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

/// Interactive Before/After Split-Screen Look Installer (exact match to 7_风格传输.jpg & 24_Selenium..28_Sepia!)
struct LookTransferDetailView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    let preset: LeicaLookPreset

    @State private var splitRatio: CGFloat = 0.50
    @State private var sampleIndex: Int = 0
    @State private var origImage: UIImage? = nil
    @State private var styledImage: UIImage? = nil
    @State private var targetSlot: Int = 3
    @State private var isInstalling: Bool = false

    private var samplePhotos: [LocalPhoto] {
        Array(sync.localPhotos.prefix(3))
    }

    private var installedSlot: Int? {
        sync.cameraLooks.first(where: { $0.used && $0.code == preset.code })?.slot
    }

    var body: some View {
        ScrollView {
            VStack(spacing: 18) {
                // Interactive ORIGINAL | LOOK APPLIED Split View
                GeometryReader { geo in
                    let w = geo.size.width
                    let h = geo.size.height
                    let divX = max(24, min(w - 24, w * splitRatio))

                    ZStack {
                        if let styled = styledImage {
                            Image(uiImage: styled)
                                .resizable()
                                .scaledToFill()
                                .frame(width: w, height: h)
                                .clipped()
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

                        // Labels matching official 7_风格传输.jpg
                        VStack {
                            HStack {
                                Text("ORIGINAL")
                                    .font(.system(size: 10, weight: .bold))
                                    .tracking(1.1)
                                    .foregroundColor(.white)
                                    .padding(.horizontal, 8)
                                    .padding(.vertical, 4)
                                    .background(Color.black.opacity(0.5), in: Capsule())
                                Spacer()
                                Text("LOOK APPLIED")
                                    .font(.system(size: 10, weight: .bold))
                                    .tracking(1.1)
                                    .foregroundColor(.white)
                                    .padding(.horizontal, 8)
                                    .padding(.vertical, 4)
                                    .background(Color.black.opacity(0.5), in: Capsule())
                            }
                            .padding(12)
                            Spacer()
                        }

                        // Draggable Split Divider Line + Handle
                        Rectangle()
                            .fill(Color.white.opacity(0.9))
                            .frame(width: 1.5, height: h)
                            .position(x: divX, y: h / 2)

                        Circle()
                            .fill(Color.black.opacity(0.72))
                            .frame(width: 30, height: 30)
                            .overlay(
                                Image(systemName: "chevron.left.chevron.right")
                                    .font(.system(size: 11, weight: .bold))
                                    .foregroundColor(.white)
                            )
                            .overlay(Circle().stroke(Color.white, lineWidth: 1.2))
                            .position(x: divX, y: h / 2)
                    }
                    .clipShape(RoundedRectangle(cornerRadius: 12, style: .continuous))
                    .gesture(
                        DragGesture(minimumDistance: 0)
                            .onChanged { g in
                                splitRatio = max(0.08, min(0.92, g.location.x / max(1, w)))
                            }
                    )
                }
                .frame(height: 290)
                .padding(.horizontal, 16)

                // 3 Switchable Preview Thumbnails (matching 7_风格传输.jpg)
                if !samplePhotos.isEmpty {
                    HStack(spacing: 10) {
                        ForEach(Array(samplePhotos.enumerated()), id: \.element.id) { idx, item in
                            Button {
                                sampleIndex = idx
                                loadSplitImages()
                            } label: {
                                LocalThumbnailImage(fileURL: sync.localFileURL(for: item))
                                    .frame(width: 58, height: 58)
                                    .clipShape(RoundedRectangle(cornerRadius: 8))
                                    .overlay(
                                        RoundedRectangle(cornerRadius: 8)
                                            .stroke(sampleIndex == idx ? Color.leicaRed : Color.white.opacity(0.2), lineWidth: sampleIndex == idx ? 2 : 0.8)
                                    )
                            }
                        }
                    }
                }

                // Editorial Look Description
                VStack(spacing: 8) {
                    HStack(spacing: 8) {
                        Text(preset.name)
                            .font(.system(size: 20, weight: .semibold))
                            .foregroundColor(.white)
                        Text(preset.subtitle)
                            .font(.system(size: 11, weight: .bold))
                            .foregroundColor(preset.accentColor)
                            .padding(.horizontal, 8)
                            .padding(.vertical, 3)
                            .background(Color.leicaCard, in: RoundedRectangle(cornerRadius: 5))
                    }
                    Text(preset.description)
                        .font(.system(size: 14))
                        .foregroundColor(.gray)
                        .multilineTextAlignment(.center)
                        .padding(.horizontal, 24)
                }

                // Camera Target Slot Selector (Slots 1..6)
                VStack(alignment: .leading, spacing: 8) {
                    Text("选择安装到相机的槽位 (LOOKS 分类)")
                        .font(.system(size: 12, weight: .medium))
                        .foregroundColor(.gray)
                    HStack(spacing: 8) {
                        ForEach(0..<6, id: \.self) { s in
                            let on = targetSlot == s
                            let curCode = sync.cameraLooks.first(where: { $0.slot == s && $0.used })?.code
                            Button { targetSlot = s } label: {
                                VStack(spacing: 2) {
                                    Text("\(s + 1)")
                                        .font(.system(size: 13, weight: .bold))
                                    Text(curCode ?? "空")
                                        .font(.system(size: 9))
                                        .foregroundColor(on ? .white.opacity(0.9) : .gray)
                                }
                                .foregroundColor(.white)
                                .frame(maxWidth: .infinity)
                                .padding(.vertical, 8)
                                .background(on ? Color.leicaRed : Color.leicaCard, in: RoundedRectangle(cornerRadius: 9))
                                .overlay(RoundedRectangle(cornerRadius: 9).stroke(on ? Color.leicaRed : Color.leicaBorder, lineWidth: 0.8))
                            }
                        }
                    }
                }
                .padding(.horizontal, 18)

                // Primary CTA: Transfer to Leica M11-P (matching 24_Selenium.jpg button!)
                VStack(spacing: 10) {
                    Button {
                        isInstalling = true
                        Task {
                            _ = await sync.installLookToCamera(preset, slot: targetSlot)
                            isInstalling = false
                        }
                    } label: {
                        HStack {
                            if isInstalling { ProgressView().tint(.white) }
                            Text(installedSlot != nil ? "重新传输到 Leica M11-P (槽位 \(targetSlot + 1))" : "传输并安装到 Leica M11-P")
                                .font(.system(size: 15, weight: .semibold))
                        }
                        .foregroundColor(.white)
                        .frame(maxWidth: .infinity)
                        .padding(.vertical, 14)
                        .background(Color.leicaRed, in: RoundedRectangle(cornerRadius: 12, style: .continuous))
                    }
                    .disabled(isInstalling)

                    if let slot = installedSlot {
                        Button {
                            Task { await sync.removeLookFromCamera(slot: slot) }
                        } label: {
                            Text("从相机槽位 \(slot + 1) 移除")
                                .font(.system(size: 13, weight: .medium))
                                .foregroundColor(.gray)
                                .frame(maxWidth: .infinity)
                                .padding(.vertical, 11)
                                .background(Color.leicaCard, in: RoundedRectangle(cornerRadius: 12))
                                .overlay(RoundedRectangle(cornerRadius: 12).stroke(Color.leicaBorder, lineWidth: 0.8))
                        }
                    }
                }
                .padding(.horizontal, 18)
                .padding(.bottom, 24)
            }
            .padding(.top, 10)
        }
        .background(Color.black.ignoresSafeArea())
        .navigationTitle(preset.name)
        .navigationBarTitleDisplayMode(.inline)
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
        let url = sync.localFileURL(for: samplePhotos[sampleIndex])
        let p = preset
        Task.detached(priority: .userInitiated) {
            guard let ui = UIImage(contentsOfFile: url.path) else { return }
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
