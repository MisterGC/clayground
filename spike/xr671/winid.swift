// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): prints "<window id> <width>x<height> <title>" for every
// on-screen window of the app whose name contains the argument, largest
// first, so run.sh can take a picture of the simulator's window alone
// (screencapture -l <id>) and never of the rest of the screen.
import CoreGraphics
import Foundation

let want = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "Meta XR Simulator"
let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly, .excludeDesktopElements], kCGNullWindowID) as? [[String: Any]] ?? []
var rows: [(Int, Int, Int, String)] = []
for w in list {
    guard let owner = w[kCGWindowOwnerName as String] as? String, owner.contains(want),
          let id = w[kCGWindowNumber as String] as? Int,
          let b = w[kCGWindowBounds as String] as? [String: Any],
          let width = b["Width"] as? Int, let height = b["Height"] as? Int else { continue }
    rows.append((id, width, height, w[kCGWindowName as String] as? String ?? ""))
}
for r in rows.sorted(by: { $0.1 * $0.2 > $1.1 * $1.2 }) {
    print("\(r.0) \(r.1)x\(r.2) \(r.3)")
}
