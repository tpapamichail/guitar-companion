// Draws the app icon and writes Resources/AppIcon.icns.
//
//   swift scripts/make-icon.swift
//
// A guitar pick over separated waveform "stems" on a graphite–teal squircle.
// Drawn with Core Graphics so it is reproducible and needs no design tools.
import AppKit

let root = URL(fileURLWithPath: CommandLine.arguments[0]).deletingLastPathComponent().deletingLastPathComponent()
let iconset = FileManager.default.temporaryDirectory.appendingPathComponent("AppIcon.iconset")
try? FileManager.default.removeItem(at: iconset)
try FileManager.default.createDirectory(at: iconset, withIntermediateDirectories: true)

let teal = NSColor(srgbRed: 0.10, green: 0.68, blue: 0.62, alpha: 1)

func draw(size: CGFloat) -> NSBitmapImageRep {
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: Int(size), pixelsHigh: Int(size), bitsPerSample: 8,
                               samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB,
                               bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    let s = size / 1024
    // macOS icon grid: 824 pt body centred in 1024 with a soft shadow.
    let body = NSRect(x: 100 * s, y: 100 * s, width: 824 * s, height: 824 * s)
    let squircle = NSBezierPath(roundedRect: body, xRadius: 185 * s, yRadius: 185 * s)
    NSGraphicsContext.saveGraphicsState()
    let shadow = NSShadow()
    shadow.shadowColor = NSColor.black.withAlphaComponent(0.35)
    shadow.shadowBlurRadius = 24 * s
    shadow.shadowOffset = NSSize(width: 0, height: -10 * s)
    shadow.set()
    NSColor.black.setFill()
    squircle.fill()
    NSGraphicsContext.restoreGraphicsState()
    NSGradient(colors: [NSColor(srgbRed: 0.13, green: 0.15, blue: 0.17, alpha: 1),
                        NSColor(srgbRed: 0.05, green: 0.30, blue: 0.29, alpha: 1)])!
        .draw(in: squircle, angle: -60)

    // Stems: five horizontal waveform bands.
    squircle.addClip()
    let colors: [NSColor] = [teal, teal.withAlphaComponent(0.75), .white.withAlphaComponent(0.55),
                             teal.withAlphaComponent(0.55), .white.withAlphaComponent(0.35)]
    for (lane, color) in colors.enumerated() {
        let centreY = (300 + CGFloat(lane) * 105) * s
        let path = NSBezierPath()
        path.lineWidth = 14 * s
        path.lineCapStyle = .round
        color.setStroke()
        var x: CGFloat = 190
        var seed = UInt32(lane * 7919 + 17)
        while x <= 834 {
            seed = seed &* 1_103_515_245 &+ 12_345
            let amplitude = (CGFloat(seed % 1000) / 1000 * 0.8 + 0.2) * 34 * (lane == 0 ? 1.3 : 1)
            path.move(to: NSPoint(x: x * s, y: centreY - amplitude * s))
            path.line(to: NSPoint(x: x * s, y: centreY + amplitude * s))
            x += 26
        }
        path.stroke()
    }

    // Guitar pick, slightly rotated, over the stems.
    let pick = NSBezierPath()
    pick.move(to: NSPoint(x: 512, y: 250))
    pick.curve(to: NSPoint(x: 300, y: 640), controlPoint1: NSPoint(x: 420, y: 330), controlPoint2: NSPoint(x: 300, y: 500))
    pick.curve(to: NSPoint(x: 724, y: 640), controlPoint1: NSPoint(x: 300, y: 800), controlPoint2: NSPoint(x: 724, y: 800))
    pick.curve(to: NSPoint(x: 512, y: 250), controlPoint1: NSPoint(x: 724, y: 500), controlPoint2: NSPoint(x: 604, y: 330))
    pick.close()
    var transform = AffineTransform(translationByX: 512 * s, byY: 530 * s)
    transform.rotate(byDegrees: -12)
    transform.scale(s * 0.78)
    transform.translate(x: -512, y: -530)
    pick.transform(using: transform)
    NSGraphicsContext.saveGraphicsState()
    let glow = NSShadow()
    glow.shadowColor = NSColor.black.withAlphaComponent(0.45)
    glow.shadowBlurRadius = 30 * s
    glow.shadowOffset = NSSize(width: 0, height: -12 * s)
    glow.set()
    NSGradient(colors: [NSColor(srgbRed: 0.98, green: 0.98, blue: 0.96, alpha: 1),
                        NSColor(srgbRed: 0.80, green: 0.93, blue: 0.90, alpha: 1)])!.draw(in: pick, angle: -90)
    NSGraphicsContext.restoreGraphicsState()
    // One teal waveform across the pick: the extracted part.
    let line = NSBezierPath()
    line.lineWidth = 22 * s
    line.lineCapStyle = .round
    line.lineJoinStyle = .round
    let points: [(CGFloat, CGFloat)] = [(390, 560), (440, 560), (470, 640), (510, 470), (550, 620), (585, 540), (635, 560)]
    for (i, p) in points.enumerated() {
        let point = transform.transform(NSPoint(x: p.0, y: p.1))
        i == 0 ? line.move(to: point) : line.line(to: point)
    }
    NSColor(srgbRed: 0.05, green: 0.45, blue: 0.42, alpha: 1).setStroke()
    line.stroke()
    NSGraphicsContext.restoreGraphicsState()
    return rep
}

for points in [16, 32, 128, 256, 512] {
    for scale in [1, 2] {
        let pixels = CGFloat(points * scale)
        let name = scale == 1 ? "icon_\(points)x\(points).png" : "icon_\(points)x\(points)@2x.png"
        try draw(size: pixels).representation(using: .png, properties: [:])!
            .write(to: iconset.appendingPathComponent(name))
    }
}
let resources = root.appendingPathComponent("Resources")
try FileManager.default.createDirectory(at: resources, withIntermediateDirectories: true)
let output = resources.appendingPathComponent("AppIcon.icns")
let iconutil = Process()
iconutil.executableURL = URL(fileURLWithPath: "/usr/bin/iconutil")
iconutil.arguments = ["--convert", "icns", "--output", output.path, iconset.path]
try iconutil.run()
iconutil.waitUntilExit()
guard iconutil.terminationStatus == 0 else { fatalError("iconutil failed") }
try draw(size: 1024).representation(using: .png, properties: [:])!
    .write(to: resources.appendingPathComponent("AppIcon-1024.png"))
try? FileManager.default.removeItem(at: iconset)
print("Wrote \(output.path)")
