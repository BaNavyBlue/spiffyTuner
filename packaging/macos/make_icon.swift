// Draws spiffyTuner.icns: the disc of a strobe tuner, in the display's green.
//   swift make_icon.swift spiffyTuner.icns
import AppKit

func draw(_ pixels: Int) -> Data {
   let bitmap = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: pixels, pixelsHigh: pixels,
      bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
      colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
   NSGraphicsContext.saveGraphicsState()
   NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: bitmap)
   let cg = NSGraphicsContext.current!.cgContext
   cg.scaleBy(x: CGFloat(pixels) / 1024, y: CGFloat(pixels) / 1024)

   // Apple's grid: the shape is 824 of the 1024 across
   let shape = NSBezierPath(roundedRect: NSRect(x: 100, y: 100, width: 824, height: 824), xRadius: 185, yRadius: 185)
   NSGradient(starting: NSColor(deviceRed: 0.17, green: 0.19, blue: 0.22, alpha: 1),
      ending: NSColor(deviceRed: 0.06, green: 0.07, blue: 0.08, alpha: 1))!.draw(in: shape, angle: -90)

   // Each ring has twice the segments of the one inside it. Small sizes leave
   // out the finest, which would only be grey there.
   let green = NSColor(deviceRed: 0.33, green: 0.85, blue: 0.54, alpha: 1)
   let rings: [(inner: CGFloat, outer: CGFloat, segments: Int)] = pixels < 64
      ? [(110, 215, 6), (240, 345, 12)]
      : [(105, 175, 6), (190, 260, 12), (275, 345, 24)]
   let centre = NSPoint(x: 512, y: 512)
   green.setFill()
   for ring in rings {
      let step = 360 / CGFloat(ring.segments)
      for i in 0 ..< ring.segments {
         // A lit segment straddles the top: the string is in tune
         let from = 90 - step / 4 + CGFloat(i) * step
         let segment = NSBezierPath()
         segment.appendArc(withCenter: centre, radius: ring.outer, startAngle: from, endAngle: from + step / 2)
         segment.appendArc(withCenter: centre, radius: ring.inner, startAngle: from + step / 2, endAngle: from, clockwise: true)
         segment.close()
         segment.fill()
      }
   }
   NSBezierPath(ovalIn: NSRect(x: 512 - 48, y: 512 - 48, width: 96, height: 96)).fill()
   NSGraphicsContext.restoreGraphicsState()
   return bitmap.representation(using: .png, properties: [:])!
}

let out = URL(fileURLWithPath: CommandLine.arguments[1])
let set = FileManager.default.temporaryDirectory.appendingPathComponent("spiffyTuner-\(getpid()).iconset")
try! FileManager.default.createDirectory(at: set, withIntermediateDirectories: true)
for points in [16, 32, 128, 256, 512] {
   try! draw(points).write(to: set.appendingPathComponent("icon_\(points)x\(points).png"))
   try! draw(points * 2).write(to: set.appendingPathComponent("icon_\(points)x\(points)@2x.png"))
}
let tool = Process()
tool.executableURL = URL(fileURLWithPath: "/usr/bin/iconutil")
tool.arguments = ["-c", "icns", "-o", out.path, set.path]
try! tool.run()
tool.waitUntilExit()
try? FileManager.default.removeItem(at: set)
exit(tool.terminationStatus)
