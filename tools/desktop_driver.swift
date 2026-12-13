// Desktop QA driver for the RG98 preview window.
// Posts system-level CGEvents (the HID path a physical keyboard and mouse use).
// Usage: desktop_driver <pid> <command>...
//   click X Y      logical 640x480 coordinates inside the window content
//   down KEY       hold a key            up KEY       release a key
//   tap KEY MS     press and release     wait SEC     sleep
//   shot PATH      capture the window to PNG
// Keys: left right up down space shift escape return backspace tab f1 f2 f3 f4 f5 f6 f7 f10 f11 and the letters a-z
// Requires Accessibility permission for the calling terminal.
import AppKit
import CoreGraphics

let args = Array(CommandLine.arguments.dropFirst())
guard let first = args.first, let pid = pid_t(first),
      let app = NSRunningApplication(processIdentifier: pid) else {
    FileHandle.standardError.write("usage: desktop_driver <pid> <command>...\n".data(using: .utf8)!)
    exit(2)
}

struct Window { let id: CGWindowID; let bounds: CGRect }
func findWindow() -> Window? {
    let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as? [[String: Any]] ?? []
    for w in list where (w[kCGWindowOwnerPID as String] as? pid_t) == pid {
        guard let b = w[kCGWindowBounds as String] as? [String: CGFloat],
              let id = w[kCGWindowNumber as String] as? CGWindowID,
              (b["Width"] ?? 0) >= 320, (b["Height"] ?? 0) >= 240 else { continue }
        return Window(id: id, bounds: CGRect(x: b["X"]!, y: b["Y"]!, width: b["Width"]!, height: b["Height"]!))
    }
    return nil
}
func pause(_ s: Double) { usleep(useconds_t(s * 1_000_000)) }

let keys: [String: CGKeyCode] = ["left": 123, "right": 124, "down": 125, "up": 126, "space": 49,
                                 "shift": 56, "escape": 53, "return": 36, "tab": 48,
                                 "f1": 122, "f5": 96, "f2": 120, "f3": 99, "f4": 118, "f6": 97, "f7": 98, "f10": 109, "f11": 103,
                                 "backspace": 51, "a": 0, "s": 1, "d": 2, "f": 3, "h": 4, "g": 5, "z": 6,
                                 "x": 7, "c": 8, "v": 9, "b": 11, "q": 12, "w": 13, "e": 14, "r": 15,
                                 "y": 16, "t": 17, "o": 31, "u": 32, "i": 34, "p": 35, "l": 37, "j": 38,
                                 "k": 40, "n": 45, "m": 46]
func key(_ name: String, _ down: Bool) {
    let commandChord = name.hasPrefix("cmd+")
    let keyName = commandChord ? String(name.dropFirst(4)) : name
    guard let code = keys[keyName] else { print("unknown key \(name)"); exit(2) }
    let event = CGEvent(keyboardEventSource: nil, virtualKey: code, keyDown: down)
    if commandChord { event?.flags = .maskCommand }
    event?.post(tap: .cghidEventTap)
}

_ = app.activate()
pause(0.8)
guard let window = findWindow() else { print("window not found"); exit(1) }
print("window \(window.id) \(window.bounds)")
// A first click on the title bar gives the window key focus so content clicks are not absorbed.
let titlePoint = CGPoint(x: window.bounds.midX, y: window.bounds.minY + 10)
for t in [CGEventType.leftMouseDown, .leftMouseUp] {
    CGEvent(mouseEventSource: nil, mouseType: t, mouseCursorPosition: titlePoint, mouseButton: .left)?
        .post(tap: .cghidEventTap)
    pause(0.06)
}
pause(0.3)

var i = 1
func next() -> String { defer { i += 1 }; return args[i] }
while i < args.count {
    switch next() {
    case "click":
        let x = CGFloat(Double(next())!), y = CGFloat(Double(next())!)
        guard let w = findWindow() else { print("window lost"); exit(1) }
        // Menus keep the 640x480 logical aspect, centred with side or top bars in other
        // window shapes. A fullscreen window covers its screen and has no title bar.
        let fullscreen = NSScreen.screens.contains { $0.frame.size == w.bounds.size }
        let title: CGFloat = fullscreen ? 0 : 32
        let contentW = w.bounds.width, contentH = w.bounds.height - title
        let scale = min(contentW / 640, contentH / 480)
        let left = (contentW - 640 * scale) / 2, top = (contentH - 480 * scale) / 2
        let p = CGPoint(x: w.bounds.minX + left + x * scale,
                        y: w.bounds.minY + title + top + y * scale)
        for t in [CGEventType.mouseMoved, .leftMouseDown, .leftMouseUp] {
            CGEvent(mouseEventSource: nil, mouseType: t, mouseCursorPosition: p, mouseButton: .left)?
                .post(tap: .cghidEventTap)
            pause(0.06)
        }
        pause(0.4)
    case "down": key(next(), true)
    case "up": key(next(), false)
    case "tap":
        let name = next(), ms = Double(next())!
        key(name, true); pause(ms / 1000); key(name, false)
    case "wait": pause(Double(next())!)
    case "shot":
        let path = next()
        guard let w = findWindow() else { print("window lost"); exit(1) }
        let task = Process()
        task.executableURL = URL(fileURLWithPath: "/usr/sbin/screencapture")
        task.arguments = ["-x", "-o", "-l\(w.id)", path]
        try task.run(); task.waitUntilExit()
        print("shot \(path)")
    case let other:
        print("unknown command \(other)"); exit(2)
    }
    fflush(stdout)
}
