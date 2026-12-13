/*
The app: its scene shows the launcher (LauncherViewController, or on the
Apple TV TVLauncherViewController), which imports the game's data and
starts the game. Once started, the game opens a window of its own (SDL's)
over the launcher's, and the process ends with it.
*/

import UIKit

@main
final class AppDelegate: UIResponder, UIApplicationDelegate {
  func application(
    _ application: UIApplication,
    didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?
  ) -> Bool {
    /* made on the first start, as the Android launcher does */
    GameData.makeFolders()
    return true
  }

  func application(
    _ application: UIApplication, configurationForConnecting connectingSceneSession: UISceneSession,
    options: UIScene.ConnectionOptions
  ) -> UISceneConfiguration {
    return UISceneConfiguration(name: "Default", sessionRole: connectingSceneSession.role)
  }
}

final class SceneDelegate: UIResponder, UIWindowSceneDelegate {
  var window: UIWindow?

  func scene(
    _ scene: UIScene, willConnectTo session: UISceneSession, options connectionOptions: UIScene.ConnectionOptions
  ) {
    guard let scene = scene as? UIWindowScene else { return }
    let window = UIWindow(windowScene: scene)
    #if os(tvOS)
    window.rootViewController = TVLauncherViewController()
    #else
    window.rootViewController = LauncherViewController()
    #endif
    window.makeKeyAndVisible()
    self.window = window
    /* (the app started from an invite link) */
    open(connectionOptions.urlContexts)
  }

  func scene(_ scene: UIScene, openURLContexts URLContexts: Set<UIOpenURLContext>) {
    open(URLContexts)
  }

  private func open(_ contexts: Set<UIOpenURLContext>) {
    guard let link = contexts.first?.url, link.scheme?.lowercased() == "halo" else { return }
    Game.open(link.absoluteString)
    #if os(iOS)
    (window?.rootViewController as? LauncherViewController)?.inviteChanged()
    #endif
  }
}

/* The game's data folder: the app's Documents folder, which iOS keeps and
the Files app shows, laid out as the Android build's (chupathingyce's
port/android/README.md, "Game data"): assets_halo with the disc's maps in
maps, the disc's movies in bink and the Halo PC maps in ce, md and pc;
save, logs and config.toml.

tvOS gives an app no Documents folder to keep: there it is a folder in the
app's caches, which the system may empty when the TV runs short of room
(never while the app runs), and the maps are imported again. */
enum GameData {
  static let folders = ["assets_halo/maps", "assets_halo/ce", "assets_halo/md", "assets_halo/pc", "save", "logs"]

  /* what a disc's maps and movies take, with room to spare */
  static let spaceNeeded: Int64 = 2_200_000_000

  static var root: URL {
    #if os(tvOS)
    FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("ChupathingyCE")
    #else
    FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    #endif
  }

  static func makeFolders() {
    for name in folders {
      try? FileManager.default.createDirectory(
        at: root.appendingPathComponent(name), withIntermediateDirectories: true)
    }
  }

  /* whether the disc's maps are in place: assets_halo/maps/ui.map is the one
  the game needs first (maps/ui.map before 0.9.3, which the game moves) */
  static var ready: Bool {
    FileManager.default.fileExists(atPath: root.appendingPathComponent("assets_halo/maps/ui.map").path)
      || FileManager.default.fileExists(atPath: root.appendingPathComponent("maps/ui.map").path)
  }

  static var availableSpace: Int64 {
    #if os(tvOS)
    /* (tvOS has no "for important usage": the volume's free space) */
    let values = try? root.resourceValues(forKeys: [.volumeAvailableCapacityKey])
    return Int64(values?.volumeAvailableCapacity ?? 0)
    #else
    let values = try? root.resourceValues(forKeys: [.volumeAvailableCapacityForImportantUsageKey])
    return values?.volumeAvailableCapacityForImportantUsage ?? 0
    #endif
  }
}

enum Game {
  /* the invite link the launcher holds until Play, if any */
  private(set) static var invite: String?

  /* an invite link the app was opened with: the running game's at once,
  else the game starts with it */
  static func open(_ link: String) {
    if halo_ios_open_link(link) != 0 { return }
    invite = link
    halo_ios_set_invite(link)
  }

  /* Starts the game (halo_ios_run, port/ios/src/ios_main.c) on the main
  thread. It does not return once the game is running; failed is called
  with the reason it could not start. It runs as a run loop block, not the
  main queue's: a main-queue block that never returns would hold the queue,
  and the GameController framework tells SDL of controllers through it (SDL's
  event pump runs the run loop, which drains the queue only outside its
  blocks). */
  static func start(failed: @escaping (String) -> Void) {
    let mainLoop = CFRunLoopGetMain()
    CFRunLoopPerformBlock(mainLoop, CFRunLoopMode.commonModes.rawValue) {
      let hardwareId = UIDevice.current.identifierForVendor?.uuidString ?? ""
      var error = [CChar](repeating: 0, count: 1024)
      _ = halo_ios_run(GameData.root.path, hardwareId, &error, Int32(error.count))
      failed(String(cString: error))
    }
    CFRunLoopWakeUp(mainLoop)
  }
}
