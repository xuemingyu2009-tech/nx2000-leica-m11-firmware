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

    var body: some Scene {
        WindowGroup {
            GalleryHomeView()
                .environmentObject(sync)
                .preferredColorScheme(.dark)
        }
    }
}
