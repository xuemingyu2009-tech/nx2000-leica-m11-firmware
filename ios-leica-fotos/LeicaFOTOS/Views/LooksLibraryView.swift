import SwiftUI

/// Film-Simulation-Styled Leica Color & Film Studio (matches NX2000 Camera FILM SIMULATION shelf aesthetic!)
/// Pure phone-side color studio — zero camera slot / transfer UI.
struct LooksLibraryView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    @State private var selectedCategory: LookCategory = .color
    @State private var currentIndex: Int = 0
    @State private var dragOffset: CGFloat = 0
    @State private var previewPreset: LeicaLookPreset? = nil
    @State private var editorPreset: LeicaLookPreset? = nil

    private var categoryPresets: [LeicaLookPreset] {
        let items = LeicaLookPreset.allPresets.filter { $0.category == selectedCategory }
        if selectedCategory == .color {
            let order = ["brs", "chr", "cls", "cnt", "etn"]
            return order.compactMap { id in items.first(where: { $0.id == id }) }
        }
        return items
    }

    private var activePreset: LeicaLookPreset {
        let list = categoryPresets
        guard !list.isEmpty else { return LeicaLookPreset.allPresets[0] }
        let idx = max(0, min(currentIndex, list.count - 1))
        return list[idx]
    }

    var body: some View {
        NavigationStack {
            VStack(spacing: 0) {
                // Top Bar (Austere Leica M11-P Header)
                ZStack {
                    Text("徕卡色彩")
                        .font(.system(size: 16.5, weight: .semibold))
                        .tracking(1.0)
                        .foregroundColor(.white)

                    HStack {
                        Button { dismiss() } label: {
                            HStack(spacing: 5) {
                                Image(systemName: "chevron.left")
                                    .font(.system(size: 13, weight: .semibold))
                                Text("返回")
                                    .font(.system(size: 13, weight: .medium))
                            }
                            .foregroundColor(.white)
                            .padding(.horizontal, 12)
                            .frame(height: 34)
                            .background(Color(hex: "161618"), in: RoundedRectangle(cornerRadius: 8, style: .continuous))
                            .overlay(
                                RoundedRectangle(cornerRadius: 8, style: .continuous)
                                    .stroke(Color.white.opacity(0.18), lineWidth: 0.9)
                            )
                        }
                        .buttonStyle(.plain)

                        Spacer()

                        Text("M-COLOR LAB")
                            .font(.system(size: 10.5, weight: .medium, design: .monospaced))
                            .tracking(0.8)
                            .foregroundColor(Color(hex: "6E747C"))
                    }
                }
                .padding(.horizontal, 16)
                .padding(.top, 12)
                .padding(.bottom, 10)

                // 1. Austere Monochrome Category Tabs (色彩 | 黑白 | 胶片 — matches COLOUR | SLIDE | B&W | CINE!)
                HStack(spacing: 0) {
                    ForEach(LookCategory.allCases) { cat in
                        let active = (cat == selectedCategory)
                        Button {
                            withAnimation(.spring(response: 0.30, dampingFraction: 0.84)) {
                                selectedCategory = cat
                                currentIndex = 0
                                dragOffset = 0
                            }
                        } label: {
                            VStack(spacing: 8) {
                                Text(cat.rawValue)
                                    .font(.system(size: 15, weight: active ? .semibold : .regular))
                                    .tracking(1.2)
                                    .foregroundColor(active ? .white : Color(hex: "666C74"))
                                Rectangle()
                                    .fill(active ? Color.white : Color.clear)
                                    .frame(width: 44, height: 2)
                            }
                            .frame(maxWidth: .infinity)
                            .padding(.top, 6)
                        }
                        .buttonStyle(.plain)
                    }
                }
                .padding(.horizontal, 24)
                .padding(.bottom, 8)

                Spacer(minLength: 10)

                // 2. Smooth-Sliding 1:1 Vintage Packaging Memo Card Carousel (exact Camera Film Page style!)
                let presets = categoryPresets
                GeometryReader { geo in
                    let w = geo.size.width
                    let heroSize: CGFloat = min(224, w * 0.56)
                    let spacing: CGFloat = heroSize * 0.90

                    ZStack {
                        ForEach(Array(presets.enumerated()), id: \.element.id) { idx, preset in
                            let rel = CGFloat(idx - currentIndex) + (dragOffset / spacing)
                            let dist = abs(rel)
                            let scale = max(0.72, 1.0 - dist * 0.24)
                            let xOff = rel * spacing
                            let isHero = dist < 0.45

                            LeicaFilmBoxCard(preset: preset, size: heroSize, isHero: isHero)
                                .scaleEffect(scale)
                                .saturation(isHero ? 1.0 : max(0.20, 1.0 - dist * 0.72))
                                .brightness(isHero ? 0.0 : -min(0.24, dist * 0.22))
                                .opacity(dist > 1.8 ? 0.0 : max(0.32, 1.0 - dist * 0.48))
                                .offset(x: xOff)
                                .zIndex(10.0 - Double(dist))
                                .onTapGesture {
                                    if idx == currentIndex {
                                        previewPreset = preset
                                    } else {
                                        withAnimation(.spring(response: 0.32, dampingFraction: 0.84)) {
                                            currentIndex = idx
                                        }
                                    }
                                }
                        }

                        // Subtle Monochrome Left / Right Arrow Tiles (matches Camera x=31 & x=721 arrows!)
                        HStack {
                            if currentIndex > 0 {
                                Button {
                                    withAnimation(.spring(response: 0.30, dampingFraction: 0.84)) {
                                        currentIndex = max(0, currentIndex - 1)
                                    }
                                } label: {
                                    Image(systemName: "chevron.left")
                                        .font(.system(size: 14, weight: .semibold))
                                        .foregroundColor(Color(hex: "A8B0B8"))
                                        .frame(width: 34, height: 64)
                                        .background(Color(hex: "121418").opacity(0.88), in: RoundedRectangle(cornerRadius: 9, style: .continuous))
                                        .overlay(
                                            RoundedRectangle(cornerRadius: 9, style: .continuous)
                                                .stroke(Color.white.opacity(0.16), lineWidth: 0.9)
                                        )
                                }
                                .buttonStyle(.plain)
                            } else {
                                Color.clear.frame(width: 34, height: 64)
                            }

                            Spacer()

                            if currentIndex + 1 < presets.count {
                                Button {
                                    withAnimation(.spring(response: 0.30, dampingFraction: 0.84)) {
                                        currentIndex = min(presets.count - 1, currentIndex + 1)
                                    }
                                } label: {
                                    Image(systemName: "chevron.right")
                                        .font(.system(size: 14, weight: .semibold))
                                        .foregroundColor(Color(hex: "A8B0B8"))
                                        .frame(width: 34, height: 64)
                                        .background(Color(hex: "121418").opacity(0.88), in: RoundedRectangle(cornerRadius: 9, style: .continuous))
                                        .overlay(
                                            RoundedRectangle(cornerRadius: 9, style: .continuous)
                                                .stroke(Color.white.opacity(0.16), lineWidth: 0.9)
                                        )
                                }
                                .buttonStyle(.plain)
                            } else {
                                Color.clear.frame(width: 34, height: 64)
                            }
                        }
                        .padding(.horizontal, 12)
                    }
                    .frame(width: w, height: heroSize + 24)
                    .contentShape(Rectangle())
                    .gesture(
                        DragGesture(minimumDistance: 12)
                            .onChanged { value in
                                dragOffset = value.translation.width
                            }
                            .onEnded { value in
                                let threshold: CGFloat = 46
                                let pred = value.predictedEndTranslation.width
                                var next = currentIndex
                                if value.translation.width < -threshold || pred < -110 {
                                    next = min(presets.count - 1, currentIndex + 1)
                                } else if value.translation.width > threshold || pred > 110 {
                                    next = max(0, currentIndex - 1)
                                }
                                withAnimation(.spring(response: 0.32, dampingFraction: 0.82)) {
                                    currentIndex = next
                                    dragOffset = 0
                                }
                            }
                    )
                }
                .frame(height: 248)

                // 3. Stock Title + Concise Description + Restrained Monochrome Pagination Ticks
                VStack(spacing: 8) {
                    HStack(spacing: 8) {
                        Text(activePreset.name)
                            .font(.system(size: 21, weight: .semibold))
                            .foregroundColor(.white)
                        Text(activePreset.subtitle)
                            .font(.system(size: 10.5, weight: .medium, design: .monospaced))
                            .foregroundColor(Color(hex: "9BA3AC"))
                            .padding(.horizontal, 7)
                            .padding(.vertical, 3)
                            .background(Color(hex: "15181E"), in: RoundedRectangle(cornerRadius: 4, style: .continuous))
                            .overlay(
                                RoundedRectangle(cornerRadius: 4, style: .continuous)
                                    .stroke(Color.white.opacity(0.14), lineWidth: 0.8)
                            )
                    }

                    Text(activePreset.description)
                        .font(.system(size: 13.5, weight: .regular))
                        .lineSpacing(3.5)
                        .multilineTextAlignment(.center)
                        .foregroundColor(Color(hex: "868C94"))
                        .padding(.horizontal, 30)
                        .frame(minHeight: 42)

                    // Monochrome Pagination Ticks (— · · · — exact Camera Film Page design!)
                    HStack(spacing: 8) {
                        ForEach(0..<presets.count, id: \.self) { i in
                            if i == currentIndex {
                                Capsule()
                                    .fill(Color.white)
                                    .frame(width: 22, height: 3)
                            } else {
                                Circle()
                                    .fill(Color(hex: "3E444C"))
                                    .frame(width: 5, height: 5)
                            }
                        }
                    }
                    .padding(.top, 6)
                }
                .padding(.top, 8)

                // Quick Thumbnail Strip for instant jump across looks in this category
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(spacing: 10) {
                        ForEach(Array(presets.enumerated()), id: \.element.id) { idx, p in
                            let sel = (idx == currentIndex)
                            Button {
                                withAnimation(.spring(response: 0.30, dampingFraction: 0.84)) {
                                    currentIndex = idx
                                }
                            } label: {
                                VStack(spacing: 5) {
                                    LeicaFilmBoxCard(preset: p, size: 52, isHero: sel, compact: true)
                                        .saturation(sel ? 1.0 : 0.35)
                                        .opacity(sel ? 1.0 : 0.65)
                                        .overlay(
                                            RoundedRectangle(cornerRadius: 7, style: .continuous)
                                                .stroke(sel ? Color.white : Color.white.opacity(0.12), lineWidth: sel ? 1.5 : 0.8)
                                        )
                                    Text(p.code)
                                        .font(.system(size: 9.5, weight: sel ? .semibold : .regular, design: .monospaced))
                                        .foregroundColor(sel ? .white : Color(hex: "6E747C"))
                                }
                            }
                            .buttonStyle(.plain)
                        }
                    }
                    .padding(.horizontal, 18)
                }
                .padding(.top, 18)

                Spacer(minLength: 14)

                // 4. Leica M11-P Monochrome Home-Style Bottom Action Tiles (matches Camera 36 EXP | SETTINGS | LOAD FILM!)
                HStack(spacing: 10) {
                    Button {
                        previewPreset = activePreset
                    } label: {
                        VStack(spacing: 3) {
                            Text("样片对比")
                                .font(.system(size: 16, weight: .semibold))
                                .foregroundColor(.white)
                            Text("原图 / 风格")
                                .font(.system(size: 10.5, weight: .regular))
                                .foregroundColor(Color(hex: "7E8690"))
                        }
                        .frame(maxWidth: .infinity)
                        .frame(height: 62)
                        .background(Color(hex: "14171C"), in: RoundedRectangle(cornerRadius: 12, style: .continuous))
                        .overlay(
                            RoundedRectangle(cornerRadius: 12, style: .continuous)
                                .stroke(Color(hex: "2B323C"), lineWidth: 1)
                        )
                    }
                    .buttonStyle(.plain)

                    Button {
                        if sync.allDisplayPhotos.isEmpty {
                            sync.showToast("图库暂无可调色照片")
                        } else {
                            editorPreset = activePreset
                        }
                    } label: {
                        VStack(spacing: 3) {
                            Text("应用此色彩")
                                .font(.system(size: 16, weight: .semibold))
                                .foregroundColor(.white)
                            Text("打开手机调色室")
                                .font(.system(size: 10.5, weight: .regular))
                                .foregroundColor(Color(hex: "D2DCE4"))
                        }
                        .frame(maxWidth: .infinity)
                        .frame(height: 62)
                        .background(Color(hex: "4D5D6C"), in: RoundedRectangle(cornerRadius: 12, style: .continuous))
                        .overlay(
                            RoundedRectangle(cornerRadius: 12, style: .continuous)
                                .stroke(Color(hex: "738698"), lineWidth: 1)
                        )
                    }
                    .buttonStyle(.plain)
                }
                .padding(.horizontal, 16)
                .padding(.bottom, 22)
            }
            .background(Color.black.ignoresSafeArea())
            .navigationBarHidden(true)
            .navigationDestination(item: $previewPreset) { preset in
                LookPreviewDetailView(preset: preset) {
                    previewPreset = nil
                    DispatchQueue.main.asyncAfter(deadline: .now() + 0.15) {
                        editorPreset = preset
                    }
                }
                .environmentObject(sync)
            }
            .fullScreenCover(item: $editorPreset) { preset in
                if let targetPhoto = sync.allDisplayPhotos.first {
                    PhotoEditorView(photo: targetPhoto, initialMode: .looks, initialLookID: preset.id)
                        .environmentObject(sync)
                }
            }
        }
        .preferredColorScheme(.dark)
    }
}

/// Authentic 1:1 Square Vintage 35mm Film-Box / Leica Color Packaging Memo Card
struct LeicaFilmBoxCard: View {
    let preset: LeicaLookPreset
    var size: CGFloat = 220
    var isHero: Bool = true
    var compact: Bool = false

    private struct BoxPalette {
        let bg: Color
        let topBand: Color
        let stripe: Color
        let stripe2: Color
        let ink: Color
        let subInk: Color
        let brand: String
        let headline: String
        let footLeft: String
        let footRight: String
        let hasSprockets: Bool
        let showRedDot: Bool
    }

    private var pal: BoxPalette {
        switch preset.id {
        case "brs":
            return BoxPalette(
                bg: Color(hex: "D4A036"), topBand: Color(hex: "1B1D22"), stripe: Color(hex: "E30613"), stripe2: Color(hex: "F3D47E"),
                ink: Color(hex: "16181C"), subInk: Color(hex: "3D3014"),
                brand: "LEICA COLOR", headline: "BRASS", footLeft: "BRS", footRight: "GOLDEN 35",
                hasSprockets: false, showRedDot: true
            )
        case "cls":
            return BoxPalette(
                bg: Color(hex: "224A3E"), topBand: Color(hex: "121917"), stripe: Color(hex: "ECE4D2"), stripe2: Color(hex: "C84A2C"),
                ink: Color(hex: "F4F2EC"), subInk: Color(hex: "B6CEBF"),
                brand: "LEICA COLOR", headline: "CLASSIC", footLeft: "CLS", footRight: "CINE 35",
                hasSprockets: false, showRedDot: true
            )
        case "cnt":
            return BoxPalette(
                bg: Color(hex: "EAE3D7"), topBand: Color(hex: "C8604E"), stripe: Color(hex: "1E2228"), stripe2: Color(hex: "E59D84"),
                ink: Color(hex: "1A1C20"), subInk: Color(hex: "5C554D"),
                brand: "LEICA COLOR", headline: "MODERN", footLeft: "CNT", footRight: "NATURAL",
                hasSprockets: false, showRedDot: true
            )
        case "chr":
            return BoxPalette(
                bg: Color(hex: "B82328"), topBand: Color(hex: "191B20"), stripe: Color(hex: "EAB926"), stripe2: Color(hex: "F4ECE0"),
                ink: Color(hex: "FFF6E4"), subInk: Color(hex: "F3C878"),
                brand: "LEICA SLIDE", headline: "CHROME", footLeft: "CHR", footRight: "E-6 70s",
                hasSprockets: false, showRedDot: true
            )
        case "etn":
            return BoxPalette(
                bg: Color(hex: "222D3A"), topBand: Color(hex: "12171E"), stripe: Color(hex: "C97C3A"), stripe2: Color(hex: "7E93A8"),
                ink: Color(hex: "F3F6FA"), subInk: Color(hex: "A8B8C8"),
                brand: "LEICA COLOR", headline: "ETERNAL", footLeft: "ETN", footRight: "SLATE 400",
                hasSprockets: false, showRedDot: true
            )
        case "sel":
            return BoxPalette(
                bg: Color(hex: "DFD8CC"), topBand: Color(hex: "4C443C"), stripe: Color(hex: "9A8B78"), stripe2: Color(hex: "201E1C"),
                ink: Color(hex: "221E1A"), subInk: Color(hex: "5A5248"),
                brand: "LEICA MONO", headline: "SELENIUM", footLeft: "SEL", footRight: "SILVER B&W",
                hasSprockets: false, showRedDot: true
            )
        case "blu":
            return BoxPalette(
                bg: Color(hex: "23466E"), topBand: Color(hex: "13243A"), stripe: Color(hex: "7AB4E8"), stripe2: Color(hex: "DCEAF8"),
                ink: Color(hex: "F0F6FC"), subInk: Color(hex: "A8C8E8"),
                brand: "LEICA MONO", headline: "BLUE", footLeft: "BLU", footRight: "STEEL MONO",
                hasSprockets: false, showRedDot: true
            )
        case "sep":
            return BoxPalette(
                bg: Color(hex: "E4D2B7"), topBand: Color(hex: "6E482A"), stripe: Color(hex: "A87446"), stripe2: Color(hex: "2B1D12"),
                ink: Color(hex: "2A1C11"), subInk: Color(hex: "644830"),
                brand: "LEICA MONO", headline: "SEPIA", footLeft: "SEP", footRight: "ARCHIVAL",
                hasSprockets: false, showRedDot: true
            )
        case "bwh":
            return BoxPalette(
                bg: Color(hex: "171A1F"), topBand: Color(hex: "F2F4F8"), stripe: Color(hex: "E30613"), stripe2: Color(hex: "68707A"),
                ink: Color(hex: "F6F8FA"), subInk: Color(hex: "9AA2AC"),
                brand: "MONOCHROM", headline: "B&W HC", footLeft: "BWH", footRight: "HIGH CON",
                hasSprockets: false, showRedDot: true
            )
        case "g200":
            return BoxPalette(
                bg: Color(hex: "E6B01E"), topBand: Color(hex: "E6B01E"), stripe: Color(hex: "C42622"), stripe2: Color(hex: "1A1C20"),
                ink: Color(hex: "141618"), subInk: Color(hex: "3D2E0A"),
                brand: "Kodacolor", headline: "Gold 200", footLeft: "C-41", footRight: "135-36",
                hasSprockets: false, showRedDot: false
            )
        case "p400":
            return BoxPalette(
                bg: Color(hex: "E6DFD0"), topBand: Color(hex: "E69020"), stripe: Color(hex: "CC441A"), stripe2: Color(hex: "201E1C"),
                ink: Color(hex: "1A1C1E"), subInk: Color(hex: "544C40"),
                brand: "Kodak Professional", headline: "PORTRA 400", footLeft: "C-41", footRight: "ISO 400",
                hasSprockets: false, showRedDot: false
            )
        case "800t":
            return BoxPalette(
                bg: Color(hex: "D9232B"), topBand: Color(hex: "141418"), stripe: Color(hex: "141418"), stripe2: Color(hex: "48B0E2"),
                ink: Color(hex: "FFFFFF"), subInk: Color(hex: "FFE0DC"),
                brand: "CineStill", headline: "800T", footLeft: "ECN-2", footRight: "3200K",
                hasSprockets: true, showRedDot: false
            )
        default:
            return BoxPalette(
                bg: Color(hex: "262B33"), topBand: Color(hex: "16191F"), stripe: preset.accentColor, stripe2: Color.white.opacity(0.4),
                ink: .white, subInk: Color(hex: "A8B0B8"),
                brand: "LEICA", headline: preset.code, footLeft: preset.code, footRight: "35MM",
                hasSprockets: false, showRedDot: true
            )
        }
    }

    var body: some View {
        let p = pal
        let cr: CGFloat = compact ? 6 : 12
        ZStack {
            RoundedRectangle(cornerRadius: cr, style: .continuous)
                .fill(p.bg)

            if p.hasSprockets {
                // Iconic CineStill 800T 35mm perforated sprocket film card!
                VStack(spacing: 0) {
                    sprocketBar(count: compact ? 4 : 7)
                    Spacer()
                    VStack(spacing: compact ? 1 : 4) {
                        Text(p.brand)
                            .font(.system(size: compact ? 7.5 : 15, weight: .semibold))
                            .foregroundColor(p.ink)
                        Text(p.headline)
                            .font(.system(size: compact ? 14 : 44, weight: .heavy, design: .rounded))
                            .tracking(compact ? 0 : 1.0)
                            .foregroundColor(p.ink)
                        if !compact {
                            Rectangle()
                                .fill(Color.black.opacity(0.85))
                                .frame(width: size * 0.72, height: 18)
                                .overlay(
                                    Text("TUNGSTEN 3200K")
                                        .font(.system(size: 10, weight: .bold, design: .monospaced))
                                        .tracking(1.2)
                                        .foregroundColor(.white)
                                )
                                .padding(.top, 2)
                            Text("135 · 36 EXP")
                                .font(.system(size: 10, weight: .semibold, design: .monospaced))
                                .foregroundColor(p.subInk)
                                .padding(.top, 2)
                        }
                    }
                    Spacer()
                    sprocketBar(count: compact ? 4 : 7)
                }
            } else {
                // Authentic 35mm Film Packaging End-Tab Layout
                VStack(spacing: 0) {
                    // Top header band
                    HStack(spacing: 5) {
                        if p.showRedDot && !compact {
                            Circle()
                                .fill(Color.leicaRed)
                                .frame(width: 11, height: 11)
                        }
                        Text(p.brand)
                            .font(.system(size: compact ? 6.5 : 12, weight: .bold, design: .default))
                            .tracking(compact ? 0.2 : 1.1)
                            .foregroundColor(preset.id == "bwh" || preset.id == "g200" ? Color(hex: "141618") : Color.white.opacity(0.94))
                            .lineLimit(1)
                        Spacer(minLength: 0)
                        if !compact {
                            Text(p.footLeft)
                                .font(.system(size: 10, weight: .bold, design: .monospaced))
                                .foregroundColor(preset.id == "bwh" || preset.id == "g200" ? Color(hex: "30343A") : Color.white.opacity(0.70))
                        }
                    }
                    .padding(.horizontal, compact ? 5 : 14)
                    .frame(height: compact ? 14 : 38)
                    .background(p.topBand)

                    // Iconic dual packaging stripes
                    Rectangle().fill(p.stripe).frame(height: compact ? 3 : 8)
                    Rectangle().fill(p.stripe2).frame(height: compact ? 1.5 : 3)

                    Spacer(minLength: 2)

                    // Center Bold Packaging Typography
                    VStack(spacing: compact ? 0 : 6) {
                        if !compact {
                            Text(preset.code)
                                .font(.system(size: 42, weight: .heavy, design: .rounded))
                                .tracking(1.5)
                                .foregroundColor(p.ink)
                                .lineLimit(1)
                                .minimumScaleFactor(0.65)
                            Text(p.headline)
                                .font(.system(size: 13.5, weight: .bold))
                                .tracking(2.0)
                                .foregroundColor(p.subInk)
                        } else {
                            Text(preset.code)
                                .font(.system(size: 13, weight: .heavy, design: .rounded))
                                .foregroundColor(p.ink)
                                .lineLimit(1)
                                .minimumScaleFactor(0.6)
                        }
                    }
                    .padding(.horizontal, compact ? 3 : 10)

                    Spacer(minLength: 2)

                    // Bottom film carton end-tab spec strip
                    if !compact {
                        Rectangle()
                            .fill(p.ink.opacity(0.18))
                            .frame(height: 1)
                            .padding(.horizontal, 14)

                        HStack {
                            Text(preset.name)
                                .font(.system(size: 11, weight: .semibold))
                                .foregroundColor(p.ink.opacity(0.88))
                            Spacer()
                            Text(p.footRight)
                                .font(.system(size: 10, weight: .semibold, design: .monospaced))
                                .foregroundColor(p.subInk)
                        }
                        .padding(.horizontal, 14)
                        .padding(.vertical, 10)
                    }
                }
            }
        }
        .frame(width: size, height: size)
        .clipShape(RoundedRectangle(cornerRadius: cr, style: .continuous))
        .overlay(
            RoundedRectangle(cornerRadius: cr, style: .continuous)
                .stroke(isHero ? Color(hex: "434B56") : Color(hex: "232830"), lineWidth: compact ? 0.6 : 1.1)
        )
        .shadow(color: isHero ? Color.black.opacity(0.55) : .clear, radius: 14, y: 8)
    }

    private func sprocketBar(count: Int) -> some View {
        HStack(spacing: compact ? 4 : 10) {
            ForEach(0..<count, id: \.self) { _ in
                RoundedRectangle(cornerRadius: compact ? 1 : 2.5)
                    .fill(Color(hex: "141418"))
                    .frame(width: compact ? 6 : 16, height: compact ? 4 : 10)
            }
        }
        .frame(maxWidth: .infinity)
        .padding(.vertical, compact ? 3 : 9)
    }
}

/// Interactive Full-Width Before/After Split-Screen Preview (Pure Phone Color Preview — zero camera slot transfer!)
struct LookPreviewDetailView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    let preset: LeicaLookPreset
    var onApplyToPhoto: () -> Void

    @State private var splitRatio: CGFloat = 0.50
    @State private var sampleIndex: Int = 0
    @State private var origImage: UIImage? = nil
    @State private var styledImage: UIImage? = nil

    private var samplePhotos: [LocalPhoto] {
        Array(sync.allDisplayPhotos.prefix(3))
    }

    var body: some View {
        VStack(spacing: 0) {
            // Clean Minimalist Top Header
            ZStack {
                HStack(spacing: 9) {
                    Text(preset.name)
                        .font(.system(size: 18, weight: .semibold))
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

            // Full-Width Edge-to-Edge Split Comparison Canvas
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

                    Rectangle()
                        .fill(Color.white.opacity(0.75))
                        .frame(width: 1, height: h)
                        .position(x: divX, y: h / 2)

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
            .frame(height: 330)

            // 3 Sample Thumbnails Strip
            if !samplePhotos.isEmpty {
                HStack(spacing: 14) {
                    Spacer()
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
                    Spacer()
                }
                .padding(.vertical, 20)
            }

            Rectangle()
                .fill(Color.white.opacity(0.14))
                .frame(height: 0.7)
                .padding(.horizontal, 18)

            Text(preset.description)
                .font(.system(size: 15, weight: .regular))
                .lineSpacing(4.5)
                .multilineTextAlignment(.center)
                .foregroundColor(Color(hex: "8E8E93"))
                .padding(.horizontal, 26)
                .padding(.vertical, 26)

            Spacer(minLength: 10)

            // Pure Phone Editor CTA (zero camera slot UI!)
            Button(action: onApplyToPhoto) {
                Text("应用「\(preset.name)」调色")
                    .font(.system(size: 16, weight: .semibold))
                    .foregroundColor(.white)
                    .frame(maxWidth: .infinity)
                    .frame(height: 54)
                    .background(Color(hex: "4D5D6C"), in: RoundedRectangle(cornerRadius: 12, style: .continuous))
                    .overlay(
                        RoundedRectangle(cornerRadius: 12, style: .continuous)
                            .stroke(Color(hex: "738698"), lineWidth: 1)
                    )
            }
            .buttonStyle(.plain)
            .padding(.horizontal, 18)
            .padding(.bottom, 28)
        }
        .background(Color.black.ignoresSafeArea())
        .navigationBarHidden(true)
        .preferredColorScheme(.dark)
        .onAppear {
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
