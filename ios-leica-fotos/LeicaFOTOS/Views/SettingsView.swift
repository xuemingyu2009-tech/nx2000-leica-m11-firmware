import SwiftUI

struct SettingsView: View {
    @EnvironmentObject var sync: BackgroundSyncManager
    @Environment(\.dismiss) private var dismiss
    @State private var hostDraft: String = ""

    var body: some View {
        NavigationStack {
            Form {
                Section("相机 Wi-Fi 边拍边传连接") {
                    HStack {
                        Text("相机热点 SSID")
                        Spacer()
                        Text("NX2000-ESP32")
                            .font(.system(.body, design: .monospaced))
                            .foregroundColor(.gray)
                    }
                    HStack {
                        Text("热点密码")
                        Spacer()
                        Button {
                            UIPasteboard.general.string = "NxEsp32-783264"
                            sync.showToast("已复制热点密码 NxEsp32-783264")
                        } label: {
                            Label("NxEsp32-783264", systemImage: "doc.on.doc")
                                .font(.system(.footnote, design: .monospaced))
                                .foregroundColor(.leicaRed)
                        }
                    }
                    HStack {
                        Text("相机地址")
                        TextField("http://192.168.0.1", text: $hostDraft)
                            .multilineTextAlignment(.trailing)
                            .autocorrectionDisabled()
                            .textInputAutocapitalization(.never)
                            .font(.system(.body, design: .monospaced))
                    }
                    Button("应用并重新连接") {
                        sync.cameraHost = hostDraft.isEmpty ? "http://192.168.0.1" : hostDraft
                        Task { await sync.refreshAll(manual: true) }
                    }
                    .foregroundColor(.leicaRed)
                }

                Section {
                    Toggle("后台静默自动下载新照片", isOn: $sync.autoSilentDownload)
                        .tint(.leicaRed)
                    Toggle("下载后自动写入 iPhone 系统相册", isOn: $sync.autoSaveToApplePhotos)
                        .tint(.leicaRed)
                    Picker("静默下载范围", selection: $sync.syncScope) {
                        ForEach(AutoSyncScope.allCases) { s in
                            Text(s.rawValue).tag(s)
                        }
                    }
                } header: {
                    Text("后台静默传输")
                } footer: {
                    Text("连接 NX2000-ESP32 后，你的 ESP32 快门拨盘/GPS 与手机传输共用同一条相机后台热点，拍摄时新照片会通过 iOS Background URLSession 自动静默下载并保留完整 M 口镜头与 GPS EXIF。")
                }

                Section("当前联机状态") {
                    LabeledContent("连接状态", value: sync.isConnected ? "已连接" : "未连接")
                    LabeledContent("机身", value: "\(sync.cameraInfo.camera) (\(sync.cameraInfo.body))")
                    LabeledContent("镜头", value: sync.cameraInfo.lens)
                    LabeledContent("当前胶卷", value: sync.cameraInfo.film)
                    LabeledContent("电量", value: "\(sync.cameraInfo.battery)%")
                }
            }
            .scrollContentBackground(.hidden)
            .background(Color.black.ignoresSafeArea())
            .navigationTitle("连接与传输设置")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    Button("完成") { dismiss() }
                        .foregroundColor(.leicaRed)
                }
            }
            .onAppear {
                hostDraft = sync.cameraHost
            }
        }
        .preferredColorScheme(.dark)
    }
}
