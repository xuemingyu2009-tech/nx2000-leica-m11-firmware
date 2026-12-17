import SwiftUI

/// 1:1 Recreation of Official Leica FOTOS Camera & Sync Settings (19_M11-P_相机详细设置.jpg)
/// Full-width matte graphite rows (#262628) on #1C1C1E background with uppercase Leica section headers.
struct SettingsView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss

    @State private var hostInput: String = ""
    @State private var showCopiedAlert: Bool = false

    private let bgCharcoal = Color(hex: "1C1C1E")
    private let rowGraphite = Color(hex: "262628")
    private let headerBar = Color(hex: "18181A")

    var body: some View {
        VStack(spacing: 0) {
            // Exact 19_M11-P Top Nav Bar:  <    Camera Settings    X
            ZStack {
                Text("Camera Settings")
                    .font(.system(size: 17, weight: .semibold))
                    .foregroundColor(.white)

                HStack {
                    Button { dismiss() } label: {
                        Image(systemName: "chevron.left")
                            .font(.system(size: 19, weight: .light))
                            .foregroundColor(.white)
                            .frame(width: 44, height: 44, alignment: .leading)
                    }
                    .buttonStyle(.plain)

                    Spacer()

                    Button { dismiss() } label: {
                        Image(systemName: "xmark")
                            .font(.system(size: 18, weight: .light))
                            .foregroundColor(.white)
                            .frame(width: 44, height: 44, alignment: .trailing)
                    }
                    .buttonStyle(.plain)
                }
            }
            .padding(.horizontal, 16)
            .frame(height: 54)
            .background(headerBar)

            ScrollView(showsIndicators: false) {
                VStack(alignment: .leading, spacing: 0) {
                    // Featured top row (exact match to "Leica Content Credentials >" in 19_M11-P)
                    flatRow(title: "Leica Content Credentials") {
                        Text("Signed")
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    .padding(.top, 1)

                    // Section 1: BACKGROUND AUTO-SYNC
                    sectionTitle("BACKGROUND AUTO-SYNC")

                    flatToggleRow(title: "Silent Auto-Download", isOn: $sync.autoSilentDownload)
                    rowDivider
                    flatToggleRow(title: "Save to Apple Photos", isOn: $sync.autoSaveToApplePhotos)
                    rowDivider
                    flatRow(title: "Download Scope", action: cycleScope) {
                        Text(scopeLabel)
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    rowDivider
                    flatRow(title: "File Format") {
                        // Exact outlined DNG/JPG stacked badge from 19_M11-P!
                        VStack(spacing: 0) {
                            Text("SRW")
                                .font(.system(size: 8.5, weight: .semibold))
                            Text("JPG")
                                .font(.system(size: 8.5, weight: .semibold))
                        }
                        .foregroundColor(Color(hex: "A8A8AE"))
                        .padding(.horizontal, 5)
                        .padding(.vertical, 2)
                        .overlay(
                            RoundedRectangle(cornerRadius: 3.5, style: .continuous)
                                .stroke(Color(hex: "7E7E84"), lineWidth: 1)
                        )
                    }

                    // Section 2: WI-FI CONNECTION (Shared with ESP32 Remote)
                    sectionTitle("WI-FI CONNECTION")

                    flatRow(title: "Camera Wi-Fi SSID") {
                        Text(sync.cameraInfo.ssid)
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    rowDivider
                    flatRow(title: "Hotspot Password", action: {
                        UIPasteboard.general.string = "NxEsp32-783264"
                        showCopiedAlert = true
                        sync.showToast("Wi-Fi password copied")
                    }) {
                        Text(showCopiedAlert ? "Copied" : "NxEsp32-783264")
                            .font(.system(size: 15, weight: .regular, design: .monospaced))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    rowDivider
                    flatRow(title: "Camera Address") {
                        Text(hostInput.replacingOccurrences(of: "http://", with: ""))
                            .font(.system(size: 15, weight: .regular, design: .monospaced))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    rowDivider
                    flatRow(title: "Connection Status", action: {
                        sync.cameraHost = hostInput
                        Task { await sync.refreshAll(manual: true) }
                    }) {
                        Text(sync.isConnected ? "Connected" : "Reconnect")
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(sync.isConnected ? .white : Color(hex: "8E8E93"))
                    }

                    // Section 3: CAMERA
                    sectionTitle("CAMERA")

                    flatRow(title: "Camera Body") {
                        Text("LEICA M11-P")
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    rowDivider
                    flatRow(title: "M-Mount Lens") {
                        Text(sync.cameraInfo.lens)
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                            .lineLimit(1)
                    }
                    rowDivider
                    flatRow(title: "Installed Leica Looks") {
                        Text("\(sync.cameraInfo.installed_looks) / 6")
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    rowDivider
                    flatRow(title: "Battery") {
                        HStack(spacing: 8) {
                            Text("\(sync.cameraInfo.battery)%")
                                .font(.system(size: 15, weight: .regular))
                                .foregroundColor(Color(hex: "8E8E93"))
                            LeicaBatteryBarsIcon(percent: sync.cameraInfo.battery, activeColor: Color(hex: "8E8E93"))
                        }
                    }

                    Text("Shared Wi-Fi hotspot NX2000-ESP32 keeps your ESP32 shutter dial & GPS active while iOS Background URLSession silently transfers new photos.")
                        .font(.system(size: 12, weight: .regular))
                        .foregroundColor(Color(hex: "7E7E84"))
                        .padding(.horizontal, 16)
                        .padding(.vertical, 18)
                }
            }
            .background(bgCharcoal)
        }
        .background(bgCharcoal.ignoresSafeArea())
        .preferredColorScheme(.dark)
        .onAppear {
            hostInput = sync.cameraHost
        }
    }

    private var scopeLabel: String {
        switch sync.syncScope {
        case .allNew: return "All New"
        case .filmOnly: return "Film Rolls"
        case .cameraOnly: return "Camera JPG"
        }
    }

    private func cycleScope() {
        let all = AutoSyncScope.allCases
        if let idx = all.firstIndex(of: sync.syncScope) {
            sync.syncScope = all[(idx + 1) % all.count]
        }
    }

    private func sectionTitle(_ title: String) -> some View {
        Text(title)
            .font(.system(size: 12, weight: .regular))
            .tracking(0.6)
            .foregroundColor(Color(hex: "8E8E93"))
            .padding(.horizontal, 16)
            .padding(.top, 24)
            .padding(.bottom, 10)
    }

    private var rowDivider: some View {
        Rectangle()
            .fill(bgCharcoal)
            .frame(height: 1)
    }

    private func flatRow<Trailing: View>(
        title: String,
        action: (() -> Void)? = nil,
        @ViewBuilder trailing: () -> Trailing
    ) -> some View {
        let content = HStack(spacing: 12) {
            Text(title)
                .font(.system(size: 16, weight: .regular))
                .foregroundColor(.white)
            Spacer()
            trailing()
            Image(systemName: "chevron.right")
                .font(.system(size: 13, weight: .light))
                .foregroundColor(Color(hex: "8E8E93"))
        }
        .padding(.horizontal, 16)
        .frame(height: 54)
        .background(rowGraphite)

        return Group {
            if let action {
                Button(action: action) { content }
                    .buttonStyle(.plain)
            } else {
                content
            }
        }
    }

    private func flatToggleRow(title: String, isOn: Binding<Bool>) -> some View {
        HStack {
            Text(title)
                .font(.system(size: 16, weight: .regular))
                .foregroundColor(.white)
            Spacer()
            Toggle("", isOn: isOn)
                .labelsHidden()
                .tint(.leicaRed)
        }
        .padding(.horizontal, 16)
        .frame(height: 54)
        .background(rowGraphite)
    }
}
