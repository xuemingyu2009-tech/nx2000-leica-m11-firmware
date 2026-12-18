import SwiftUI
import UIKit

final class LeicaFOTOSAppDelegate: NSObject, UIApplicationDelegate {
    func application(
        _ application: UIApplication,
        handleEventsForBackgroundURLSession identifier: String,
        completionHandler: @escaping () -> Void
    ) {
        if identifier == BackgroundSyncManager.bgSessionID {
            Task { @MainActor in
                BackgroundSyncManager.shared.setBackgroundCompletionHandler(completionHandler)
            }
        } else {
            completionHandler()
        }
    }
}

@main
struct LeicaFOTOSApp: App {
    @UIApplicationDelegateAdaptor(LeicaFOTOSAppDelegate.self) var appDelegate
    @StateObject private var sync = BackgroundSyncManager.shared
    @Environment(\.scenePhase) private var scenePhase

    var body: some Scene {
        WindowGroup {
            GalleryHomeView()
                .environmentObject(sync)
                .preferredColorScheme(.dark)
                .onChange(of: scenePhase) { _, newPhase in
                    if newPhase == .active {
                        sync.handleAppBecameActive()
                    }
                }
        }
    }
}
