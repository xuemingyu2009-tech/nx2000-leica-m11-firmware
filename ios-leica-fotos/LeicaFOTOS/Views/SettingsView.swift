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
                Text("相机设置")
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
                    flatRow(title: "徕卡内容凭证") {
                        Text("已签名")
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    .padding(.top, 1)

                    // Section 1: 后台静默传输
                    sectionTitle("后台静默传输")

                    flatToggleRow(title: "静默自动下载", isOn: $sync.autoSilentDownload)
                    rowDivider
                    flatToggleRow(title: "自动保存到系统相册", isOn: $sync.autoSaveToApplePhotos)
                    rowDivider
                    flatToggleRow(title: "归类到「Leica M11」相簿", isOn: $sync.saveToLeicaAlbum)
                    rowDivider
                    flatRow(title: "下载范围", action: cycleScope) {
                        Text(scopeLabel)
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    rowDivider
                    flatRow(title: "文件格式") {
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

                    // Section 1B: 手机时间戳与位置信息同步 (Phone Geotagging & Clock Sync)
                    sectionTitle("时间戳与位置信息")

                    flatToggleRow(title: "自动同步手机时间与 GPS 到相机", isOn: $sync.syncPhoneTimeAndGeoToCamera)
                    rowDivider
                    flatToggleRow(title: "导入时自动写入手机时间与定位", isOn: $sync.stampGeoAndTimeOnImport)
                    rowDivider
                    flatRow(title: "立即同步到相机", action: {
                        Task { await sync.syncPhoneGeoToCamera(manual: true) }
                    }) {
                        Text(sync.lastGeoSyncSummary)
                            .font(.system(size: 13.5, weight: .regular))
                            .foregroundColor(sync.isConnected ? .white : Color(hex: "8E8E93"))
                            .lineLimit(1)
                    }

                    // Section 2: WI-FI 连接 (Shared with ESP32 Remote)
                    sectionTitle("WI-FI 连接")

                    flatRow(title: "相机 Wi-Fi 名称") {
                        Text(sync.cameraInfo.ssid)
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    rowDivider
                    flatRow(title: "热点密码", action: {
                        UIPasteboard.general.string = "NxEsp32-783264"
                        showCopiedAlert = true
                        sync.showToast("已复制 Wi-Fi 密码")
                    }) {
                        Text(showCopiedAlert ? "已复制" : "NxEsp32-783264")
                            .font(.system(size: 15, weight: .regular, design: .monospaced))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    rowDivider
                    HStack(spacing: 12) {
                        Text("相机地址")
                            .font(.system(size: 16, weight: .regular))
                            .foregroundColor(.white)
                        Spacer()
                        TextField("http://192.168.0.1", text: $hostInput)
                            .font(.system(size: 14.5, weight: .regular, design: .monospaced))
                            .foregroundColor(.white)
                            .multilineTextAlignment(.trailing)
                            .autocorrectionDisabled(true)
                            .textInputAutocapitalization(.never)
                            .keyboardType(.URL)
                            .submitLabel(.done)
                            .onSubmit {
                                let cleaned = hostInput.trimmingCharacters(in: .whitespacesAndNewlines)
                                if !cleaned.isEmpty {
                                    sync.cameraHost = cleaned.hasPrefix("http") ? cleaned : "http://\(cleaned)"
                                    hostInput = sync.cameraHost
                                    sync.connectManually()
                                }
                            }
                    }
                    .padding(.horizontal, 16)
                    .frame(height: 54)
                    .background(rowGraphite)
                    rowDivider
                    flatRow(title: "连接状态", action: {
                        sync.cameraHost = hostInput
                        sync.connectManually()
                    }) {
                        Text(sync.connectionStatusText)
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(sync.isConnected ? .white : Color(hex: "8E8E93"))
                    }

                    // Section 3: 相机信息
                    sectionTitle("相机信息")

                    flatRow(title: "机身型号") {
                        Text("LEICA M11-P")
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                    }
                    rowDivider
                    flatRow(title: "M 卡口镜头") {
                        Text(sync.cameraInfo.lens)
                            .font(.system(size: 15, weight: .regular))
                            .foregroundColor(Color(hex: "8E8E93"))
                            .lineLimit(1)
                    }
                    rowDivider
                    flatRow(title: "电池电量") {
                        HStack(spacing: 8) {
                            Text("\(sync.cameraInfo.battery)%")
                                .font(.system(size: 15, weight: .regular))
                                .foregroundColor(Color(hex: "8E8E93"))
                            LeicaBatteryBarsIcon(percent: sync.cameraInfo.battery, activeColor: Color(hex: "8E8E93"))
                        }
                    }

                    Text("打开 App 即自动尝试连接相机，断开时每 5 秒自动重试。共用热点 NX2000-ESP32 可在保持 ESP32 快门拨盘与 GPS 在线的同时，通过 iOS 后台会话静默同步新拍照片。")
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
        sync.syncScope.rawValue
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
