// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#671): compares two pictures of the same size, pixel by pixel.
//   swift imgdiff.swift a.png b.png [x y w h] [diff.png]
// Prints how many pixels in the rectangle (default: all) differ by more than
// 24 of 255 in any channel, their share, and the largest difference; with a
// fifth argument writes the differing pixels white on black.
import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

func load(_ p: String) -> (Int, Int, [UInt8]) {
    guard let src = CGImageSourceCreateWithURL(URL(fileURLWithPath: p) as CFURL, nil),
          let img = CGImageSourceCreateImageAtIndex(src, 0, nil) else { fatalError("cannot read \(p)") }
    let w = img.width, h = img.height
    var px = [UInt8](repeating: 0, count: w * h * 4)
    let ctx = CGContext(data: &px, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
                        space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    ctx.draw(img, in: CGRect(x: 0, y: 0, width: w, height: h))
    return (w, h, px)
}
let a = CommandLine.arguments
let (w, h, pa) = load(a[1]); let (w2, h2, pb) = load(a[2])
guard w == w2 && h == h2 else { print("sizes differ: \(w)x\(h) and \(w2)x\(h2)"); exit(1) }
var rx = 0, ry = 0, rw = w, rh = h
if a.count >= 7 { rx = Int(a[3])!; ry = Int(a[4])!; rw = Int(a[5])!; rh = Int(a[6])! }
var n = 0, maxd = 0
var mask = [UInt8](repeating: 0, count: w * h * 4)
for y in ry..<min(h, ry + rh) {
    for x in rx..<min(w, rx + rw) {
        let i = (y * w + x) * 4
        var d = 0
        for c in 0..<3 { d = max(d, abs(Int(pa[i + c]) - Int(pb[i + c]))) }
        maxd = max(maxd, d)
        if d > 24 { n += 1; mask[i] = 255; mask[i + 1] = 255; mask[i + 2] = 255 }
        mask[i + 3] = 255
    }
}
let total = rw * rh
print("differing \(n) of \(total) (\(String(format: "%.3f", 100.0 * Double(n) / Double(total)))%), largest difference \(maxd)")
if a.count == 8 || a.count == 4 {
    let out = a.count == 8 ? a[7] : a[3]
    let ctx = CGContext(data: &mask, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
                        space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    let dst = CGImageDestinationCreateWithURL(URL(fileURLWithPath: out) as CFURL, UTType.png.identifier as CFString, 1, nil)!
    CGImageDestinationAddImage(dst, ctx.makeImage()!, nil)
    CGImageDestinationFinalize(dst)
}
