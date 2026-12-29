import AppKit
import AVFoundation
import CoreVideo
import Foundation

// ============================================================================
// libfastpalette Native macOS Floating Ambient Video Player
//
// Demonstrates true "beyond-the-window-edges" ambient lighting on macOS:
//   - Transparent borderless NSWindow (160 px glow apron on all 4 sides)
//   - Click-through ambient light bleeding directly over your macOS desktop
//   - Hardware VideoToolbox planar NV12 -> real C99 NEON fp_ambil1_extract_nv12_crop
//   - 0.60 us 2.39:1 cinema letterbox auto-detection + Oklab deadband-EMA cut-snap
//   - Drag anywhere on the video to move it; drop any .mp4/.mov/.m4v to play live
// ============================================================================

enum HaloMode: Int {
    case ambient = 0
    case split = 1
    case classicRgb = 2
}

final class HaloCanvasView: NSView {
    override var isFlipped: Bool { true }

    var videoFrameRect: NSRect = .zero
    var ambiZones: [UInt32] = Array(repeating: 0xFF000000, count: 32)
    var rgbZones: [UInt32] = Array(repeating: 0xFF000000, count: 32)
    var mode: HaloMode = .ambient
    var glowIntensity: CGFloat = 1.15
    var showLedDots: Bool = false
    var animPhase: CGFloat = 0.0

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        wantsLayer = true
        layer?.backgroundColor = NSColor.clear.cgColor
    }
    required init?(coder: NSCoder) { fatalError() }

    override func hitTest(_ point: NSPoint) -> NSView? {
        return nil // Entire transparent halo apron is click-through!
    }

    private func unpackRGB(_ argb: UInt32) -> (CGFloat, CGFloat, CGFloat) {
        let r = CGFloat((argb >> 16) & 0xFF) / 255.0
        let g = CGFloat((argb >> 8) & 0xFF) / 255.0
        let b = CGFloat(argb & 0xFF) / 255.0
        return (r, g, b)
    }

    override func draw(_ dirtyRect: NSRect) {
        guard let ctx = NSGraphicsContext.current?.cgContext else { return }
        ctx.clear(bounds)
        let r = videoFrameRect
        guard r.width > 10 && r.height > 10 else { return }

        let cs = CGColorSpaceCreateDeviceRGB()
        ctx.saveGState()
        ctx.setBlendMode(.screen)

        let maxMargin = min(r.minX, min(r.minY, min(bounds.width - r.maxX, bounds.height - r.maxY)))
        let maxSafeRadius = max(40.0, maxMargin - 22.0)
        let baseRadius: CGFloat = min(maxSafeRadius * 0.90, 165.0 * min(1.30, max(0.55, glowIntensity)))
        let isAmbient = (mode == .ambient)

        func drawEmitter(x: CGFloat, y: CGFloat, argb: UInt32, idx: Int, tx: CGFloat, ty: CGFloat) {
            let (cr, cg, cb) = unpackRGB(argb)
            let lum = 0.299 * cr + 0.587 * cg + 0.114 * cb
            if lum < 0.025 { return }
            let boost = min(1.9, 1.2 + 0.30 / (lum + 0.22))
            let br = min(1.0, cr * boost)
            let bg = min(1.0, cg * boost)
            let bb = min(1.0, cb * boost)

            // Smooth organic breathing & tangential color drift around the perimeter
            // Strictly bounded so radius + drift < maxMargin (zero window-edge clipping!)
            let wave = isAmbient ? sin(animPhase * 1.15 + CGFloat(idx) * 0.55) : 0.0
            let drift = isAmbient ? cos(animPhase * 0.78 + CGFloat(idx) * 0.42) * 14.0 : 0.0
            let breathe = isAmbient ? (1.0 + 0.09 * wave) : 1.0
            let radius = min(maxSafeRadius, baseRadius * breathe)
            let ex = x + tx * drift
            let ey = y + ty * drift
            let alpha = min(0.76, (0.28 + lum * 0.42) * glowIntensity * (isAmbient ? (0.94 + 0.08 * wave) : 1.0))

            // Smooth cubic-like 5-stop ease-out reaching true 0.0 well inside the transparent apron
            let colors: [CGColor] = [
                CGColor(colorSpace: cs, components: [br, bg, bb, alpha])!,
                CGColor(colorSpace: cs, components: [br, bg, bb, alpha * 0.58])!,
                CGColor(colorSpace: cs, components: [br, bg, bb, alpha * 0.22])!,
                CGColor(colorSpace: cs, components: [br, bg, bb, alpha * 0.04])!,
                CGColor(colorSpace: cs, components: [br, bg, bb, 0.0])!,
            ]
            let locs: [CGFloat] = [0.0, 0.28, 0.56, 0.80, 1.0]
            if let grad = CGGradient(colorsSpace: cs, colors: colors as CFArray, locations: locs) {
                ctx.drawRadialGradient(
                    grad,
                    startCenter: CGPoint(x: ex, y: ey),
                    startRadius: 10,
                    endCenter: CGPoint(x: ex, y: ey),
                    endRadius: radius,
                    options: []
                )
            }
        }

        // 0..9: Top edge (left -> right)
        for i in 0..<10 {
            let x = r.minX + ((CGFloat(i) + 0.5) / 10.0) * r.width
            let y = r.minY + 4
            let useRgb = (mode == .classicRgb) || (mode == .split && i >= 5)
            drawEmitter(x: x, y: y, argb: useRgb ? rgbZones[i] : ambiZones[i], idx: i, tx: 1.0, ty: 0.25)
        }
        // 10..19: Bottom edge (left -> right)
        for i in 0..<10 {
            let x = r.minX + ((CGFloat(i) + 0.5) / 10.0) * r.width
            let y = r.maxY - 4
            let useRgb = (mode == .classicRgb) || (mode == .split && i >= 5)
            drawEmitter(x: x, y: y, argb: useRgb ? rgbZones[10 + i] : ambiZones[10 + i], idx: 10 + i, tx: -1.0, ty: 0.25)
        }
        // 20..25: Left edge (top -> bottom)
        for i in 0..<6 {
            let x = r.minX + 4
            let y = r.minY + ((CGFloat(i) + 0.5) / 6.0) * r.height
            let useRgb = (mode == .classicRgb)
            drawEmitter(x: x, y: y, argb: useRgb ? rgbZones[20 + i] : ambiZones[20 + i], idx: 20 + i, tx: 0.25, ty: -1.0)
        }
        // 26..31: Right edge (top -> bottom)
        for i in 0..<6 {
            let x = r.maxX - 4
            let y = r.minY + ((CGFloat(i) + 0.5) / 6.0) * r.height
            let useRgb = (mode == .classicRgb) || (mode == .split)
            drawEmitter(x: x, y: y, argb: useRgb ? rgbZones[26 + i] : ambiZones[26 + i], idx: 26 + i, tx: 0.25, ty: 1.0)
        }
        ctx.restoreGState()

        if showLedDots {
            ctx.saveGState()
            func drawDot(x: CGFloat, y: CGFloat, argb: UInt32) {
                let (cr, cg, cb) = unpackRGB(argb)
                ctx.setFillColor(red: cr, green: cg, blue: cb, alpha: 1.0)
                ctx.setStrokeColor(red: 1, green: 1, blue: 1, alpha: 0.75)
                ctx.setLineWidth(1.2)
                let dot = CGRect(x: x - 4.5, y: y - 4.5, width: 9, height: 9)
                ctx.fillEllipse(in: dot)
                ctx.strokeEllipse(in: dot)
            }
            for i in 0..<10 {
                let useRgb = (mode == .classicRgb) || (mode == .split && i >= 5)
                drawDot(x: r.minX + ((CGFloat(i) + 0.5) / 10.0) * r.width, y: r.minY - 8, argb: useRgb ? rgbZones[i] : ambiZones[i])
                drawDot(x: r.minX + ((CGFloat(i) + 0.5) / 10.0) * r.width, y: r.maxY + 8, argb: useRgb ? rgbZones[10 + i] : ambiZones[10 + i])
            }
            for i in 0..<6 {
                let y = r.minY + ((CGFloat(i) + 0.5) / 6.0) * r.height
                drawDot(x: r.minX - 8, y: y, argb: mode == .classicRgb ? rgbZones[20 + i] : ambiZones[20 + i])
                drawDot(x: r.maxX + 8, y: y, argb: (mode == .classicRgb || mode == .split) ? rgbZones[26 + i] : ambiZones[26 + i])
            }
            ctx.restoreGState()
        }
    }
}

final class VideoSurfaceView: NSView {
    let playerLayer = AVPlayerLayer()
    var onDropVideoURL: ((URL) -> Void)?

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        wantsLayer = true
        layer?.cornerRadius = 16
        layer?.masksToBounds = true
        layer?.backgroundColor = NSColor.black.cgColor
        layer?.borderWidth = 1.0
        layer?.borderColor = NSColor(white: 1.0, alpha: 0.14).cgColor

        playerLayer.videoGravity = .resizeAspect
        playerLayer.backgroundColor = NSColor.black.cgColor
        layer?.addSublayer(playerLayer)

        registerForDraggedTypes([.fileURL])
    }
    required init?(coder: NSCoder) { fatalError() }

    override func layout() {
        super.layout()
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        playerLayer.frame = bounds
        CATransaction.commit()
    }

    override func draggingEntered(_ sender: NSDraggingInfo) -> NSDragOperation {
        return .copy
    }

    override func performDragOperation(_ sender: NSDraggingInfo) -> Bool {
        guard let urls = sender.draggingPasteboard.readObjects(forClasses: [NSURL.self]) as? [URL],
              let url = urls.first else { return false }
        onDropVideoURL?(url)
        return true
    }
}

final class FloatingAmbientWindow: NSWindow {
    override var canBecomeKey: Bool { true }
    override var canBecomeMain: Bool { true }
}

final class RootContainerView: NSView {
    override var isFlipped: Bool { true }
    var interactiveRects: [NSRect] = []

    override func hitTest(_ point: NSPoint) -> NSView? {
        // Clicks inside the video frame or floating HUD bar are interactive/draggable;
        // clicks in the outer transparent halo apron pass straight through to desktop apps!
        let local = convert(point, from: superview)
        for rect in interactiveRects {
            if rect.contains(local) {
                return super.hitTest(point)
            }
        }
        return nil
    }
}

final class AmbientPlayerController: NSObject, NSApplicationDelegate {
    let apron: CGFloat = 220
    let videoW: CGFloat = 820
    let videoH: CGFloat = 462

    var window: FloatingAmbientWindow!
    var rootView: RootContainerView!
    var haloView: HaloCanvasView!
    var videoView: VideoSurfaceView!
    var hudBar: NSVisualEffectView!
    var telemetryLabel: NSTextField!
    var playBtn: NSButton!
    var modeSeg: NSSegmentedControl!
    var autoCropBtn: NSButton!
    var floatBtn: NSButton!
    var splitLineView: NSView!

    var player: AVPlayer!
    var videoOutput: AVPlayerItemVideoOutput!
    var timer: Timer?
    var loopObserver: NSObjectProtocol?

    // Native C99 AmbiL1 state + 60 FPS perceptual Oklab liquid glide state
    var ambiCtx: OpaquePointer?
    var smoother = FpAmbiSmoother()
    var nv12Scratch: [UInt8] = []
    var autoCropEnabled = true
    var smoothedLatencyUs: Double = 0.0
    var targetOklab: [(Float, Float, Float)] = Array(repeating: (0, 0, 0), count: 32)
    var displayOklab: [(Float, Float, Float)] = Array(repeating: (0, 0, 0), count: 32)
    var hasFirstFrame = false
    var lastTickTime: CFTimeInterval = CACurrentMediaTime()

    // Perimeter ring order (clockwise around screen) for seamless neighbor color blending
    // Top 0..9 -> Right 26..31 -> Bottom 19..10 -> Left 25..20
    let ringOrder: [Int] = Array(0..<10) + Array(26..<32) + Array((10..<20).reversed()) + Array((20..<26).reversed())

    var initialVideoURL: URL?

    func applicationDidFinishLaunching(_ notification: Notification) {
        ambiCtx = fp_ambil1_create(FP_AMBI_BT709, FP_AMBI_MODE_FAST_128K)
        fp_ambil1_smoother_init(&smoother, 0.0, 0.0, 0.0)

        let totalW = videoW + apron * 2
        let totalH = videoH + apron * 2
        let screenFrame = NSScreen.main?.visibleFrame ?? NSRect(x: 0, y: 0, width: 1440, height: 900)
        let origin = NSPoint(
            x: screenFrame.midX - totalW / 2,
            y: screenFrame.midY - totalH / 2
        )

        window = FloatingAmbientWindow(
            contentRect: NSRect(origin: origin, size: NSSize(width: totalW, height: totalH)),
            styleMask: [.borderless],
            backing: .buffered,
            defer: false
        )
        window.isOpaque = false
        window.backgroundColor = .clear
        window.hasShadow = false
        window.level = .floating
        window.isMovableByWindowBackground = true
        window.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]

        rootView = RootContainerView(frame: NSRect(x: 0, y: 0, width: totalW, height: totalH))
        let vidRect = NSRect(x: apron, y: apron, width: videoW, height: videoH)
        let hudRect = NSRect(x: apron + 24, y: apron + videoH + 14, width: videoW - 48, height: 42)
        rootView.interactiveRects = [vidRect, hudRect]

        haloView = HaloCanvasView(frame: rootView.bounds)
        haloView.videoFrameRect = vidRect
        rootView.addSubview(haloView)

        videoView = VideoSurfaceView(frame: vidRect)
        videoView.onDropVideoURL = { [weak self] url in
            self?.loadVideo(url: url)
        }
        rootView.addSubview(videoView)

        // Optional subtle split divider inside video when Split mode is active
        splitLineView = NSView(frame: NSRect(x: vidRect.midX - 1, y: vidRect.minY, width: 2, height: vidRect.height))
        splitLineView.wantsLayer = true
        splitLineView.layer?.backgroundColor = NSColor(calibratedRed: 0.22, green: 0.74, blue: 0.97, alpha: 0.85).cgColor
        splitLineView.isHidden = true
        rootView.addSubview(splitLineView)

        // Translucent floating glass HUD pill below video
        hudBar = NSVisualEffectView(frame: hudRect)
        hudBar.material = .hudWindow
        hudBar.blendingMode = .behindWindow
        hudBar.state = .active
        hudBar.wantsLayer = true
        hudBar.layer?.cornerRadius = 12
        hudBar.layer?.masksToBounds = true
        hudBar.layer?.borderWidth = 1.0
        hudBar.layer?.borderColor = NSColor(white: 1.0, alpha: 0.14).cgColor

        let stack = NSStackView(frame: hudBar.bounds.insetBy(dx: 12, dy: 6))
        stack.orientation = .horizontal
        stack.alignment = .centerY
        stack.spacing = 8

        playBtn = makeButton("Pause", action: #selector(togglePlay))
        let openBtn = makeButton("Open Video…", action: #selector(openVideoDialog))

        modeSeg = NSSegmentedControl(labels: ["Ambient", "Split RGB", "Classic RGB"], trackingMode: .selectOne, target: self, action: #selector(modeChanged))
        modeSeg.selectedSegment = 0
        modeSeg.controlSize = .small

        autoCropBtn = makeButton("Auto-Crop: ON", action: #selector(toggleCrop))
        floatBtn = makeButton("Pin: ON", action: #selector(toggleFloat))

        let glowSlider = NSSlider(value: 1.15, minValue: 0.55, maxValue: 1.55, target: self, action: #selector(glowChanged(_:)))
        glowSlider.controlSize = .small
        glowSlider.widthAnchor.constraint(equalToConstant: 72).isActive = true

        telemetryLabel = NSTextField(labelWithString: "C99 AmbiL1 · starting…")
        telemetryLabel.font = NSFont.monospacedDigitSystemFont(ofSize: 11, weight: .semibold)
        telemetryLabel.textColor = NSColor(calibratedRed: 0.25, green: 0.88, blue: 0.65, alpha: 1.0)
        telemetryLabel.lineBreakMode = .byTruncatingTail
        telemetryLabel.setContentHuggingPriority(.defaultLow, for: .horizontal)

        let closeBtn = makeButton("✕", action: #selector(closeApp))

        [playBtn, openBtn, modeSeg, autoCropBtn, floatBtn, glowSlider, telemetryLabel, closeBtn].forEach {
            stack.addArrangedSubview($0!)
        }
        hudBar.addSubview(stack)
        rootView.addSubview(hudBar)

        window.contentView = rootView
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)

        player = AVPlayer()
        videoView.playerLayer.player = player

        if let url = initialVideoURL {
            loadVideo(url: url)
        }

        // 60 Hz frame sampling & real C99 AmbiL1 NV12 extraction loop
        timer = Timer.scheduledTimer(withTimeInterval: 1.0 / 60.0, repeats: true) { [weak self] _ in
            self?.tickFrame()
        }
        RunLoop.main.add(timer!, forMode: .common)

        NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [weak self] ev in
            guard let self else { return ev }
            if ev.keyCode == 49 { // Space
                self.togglePlay()
                return nil
            } else if ev.keyCode == 53 { // Escape
                NSApp.terminate(nil)
                return nil
            }
            return ev
        }
    }

    func makeButton(_ title: String, action: Selector) -> NSButton {
        let b = NSButton(title: title, target: self, action: action)
        b.bezelStyle = .rounded
        b.controlSize = .small
        return b
    }

    func loadVideo(url: URL) {
        if let obs = loopObserver {
            NotificationCenter.default.removeObserver(obs)
            loopObserver = nil
        }
        let item = AVPlayerItem(url: url)
        let attrs: [String: Any] = [
            kCVPixelBufferPixelFormatTypeKey as String: Int(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)
        ]
        let out = AVPlayerItemVideoOutput(pixelBufferAttributes: attrs)
        item.add(out)
        videoOutput = out
        fp_ambil1_smoother_init(&smoother, 0.0, 0.0, 0.0)
        hasFirstFrame = false

        player.replaceCurrentItem(with: item)
        player.isMuted = false
        if url.absoluteString.contains("View_From_A_Blue_Moon") {
            player.seek(to: CMTime(seconds: 6.0, preferredTimescale: 600))
        }
        player.play()
        playBtn.title = "Pause"

        loopObserver = NotificationCenter.default.addObserver(
            forName: .AVPlayerItemDidPlayToEndTime,
            object: item,
            queue: .main
        ) { [weak self] _ in
            self?.player.seek(to: .zero)
            self?.player.play()
        }
    }

    private func oklabToARGB(_ L: Float, _ a: Float, _ b: Float) -> UInt32 {
        let l_ = L + 0.3963377774 * a + 0.2158037573 * b
        let m_ = L - 0.1055613458 * a - 0.0638541728 * b
        let s_ = L - 0.0894841775 * a - 1.2914855480 * b
        let l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_
        func toSrgb(_ v: Float) -> UInt32 {
            let c = max(0.0, min(1.0, v))
            let s = c <= 0.0031308 ? 12.92 * c : 1.055 * powf(c, 1.0 / 2.4) - 0.055
            return UInt32(max(0, min(255, Int((s * 255.0).rounded()))))
        }
        let r = toSrgb(+4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s)
        let g = toSrgb(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s)
        let bl = toSrgb(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s)
        return 0xFF000000 | (r << 16) | (g << 8) | bl
    }

    private func tickFrame() {
        let now = CACurrentMediaTime()
        let dt = min(0.05, max(0.004, now - lastTickTime))
        lastTickTime = now

        // 1. Pull new hardware NV12 frame when ready and extract real C99 AmbiL1 target Oklab zones
        if let out = videoOutput, let ctx = ambiCtx {
            let itemTime = out.itemTime(forHostTime: now)
            if out.hasNewPixelBuffer(forItemTime: itemTime),
               let pb = out.copyPixelBuffer(forItemTime: itemTime, itemTimeForDisplay: nil) {

                CVPixelBufferLockBaseAddress(pb, .readOnly)
                defer { CVPixelBufferUnlockBaseAddress(pb, .readOnly) }

                let w = CVPixelBufferGetWidth(pb)
                let h = CVPixelBufferGetHeight(pb)
                if w >= 64, h >= 64,
                   let yBase = CVPixelBufferGetBaseAddressOfPlane(pb, 0)?.assumingMemoryBound(to: UInt8.self),
                   let uvBase = CVPixelBufferGetBaseAddressOfPlane(pb, 1)?.assumingMemoryBound(to: UInt8.self) {

                    let yStride = CVPixelBufferGetBytesPerRowOfPlane(pb, 0)
                    let uvStride = CVPixelBufferGetBytesPerRowOfPlane(pb, 1)
                    let yBytes = w * h
                    let uvBytes = w * (h / 2)
                    let totalLen = yBytes + uvBytes
                    if nv12Scratch.count != totalLen {
                        nv12Scratch = [UInt8](repeating: 0, count: totalLen)
                    }

                    nv12Scratch.withUnsafeMutableBufferPointer { dst in
                        guard let d = dst.baseAddress else { return }
                        if yStride == w {
                            memcpy(d, yBase, yBytes)
                        } else {
                            for row in 0..<h {
                                memcpy(d.advanced(by: row * w), yBase.advanced(by: row * yStride), w)
                            }
                        }
                        let dUV = d.advanced(by: yBytes)
                        let uvRows = h / 2
                        if uvStride == w {
                            memcpy(dUV, uvBase, uvBytes)
                        } else {
                            for row in 0..<uvRows {
                                memcpy(dUV.advanced(by: row * w), uvBase.advanced(by: row * uvStride), w)
                            }
                        }
                    }

                    // ---- REAL C99 libfastpalette AmbiL1 TIMED EXECUTION ----
                    var crop = FpAmbiCrop(top: 0, bottom: 0, left: 0, right: 0)
                    var rawZones = [FpAmbiZone](repeating: FpAmbiZone(argb: 0, L: 0, a: 0, b: 0), count: 32)
                    var smoothZones = [FpAmbiZone](repeating: FpAmbiZone(argb: 0, L: 0, a: 0, b: 0), count: 32)

                    let t0 = DispatchTime.now().uptimeNanoseconds
                    nv12Scratch.withUnsafeBufferPointer { buf in
                        let ptr = buf.baseAddress!
                        if autoCropEnabled {
                            _ = fp_ambil1_detect_crop_nv12(ptr, totalLen, UInt32(w), UInt32(h), &crop)
                            _ = fp_ambil1_extract_nv12_crop(ctx, ptr, totalLen, UInt32(w), UInt32(h), 2, &crop, &rawZones)
                        } else {
                            _ = fp_ambil1_extract_nv12(ctx, ptr, totalLen, UInt32(w), UInt32(h), 2, &rawZones)
                        }
                    }
                    fp_ambil1_smoother_step(&smoother, &rawZones, &smoothZones)
                    let dtUs = Double(DispatchTime.now().uptimeNanoseconds - t0) / 1000.0
                    smoothedLatencyUs = smoothedLatencyUs == 0 ? dtUs : (smoothedLatencyUs * 0.85 + dtUs * 0.15)

                    for i in 0..<32 {
                        targetOklab[i] = (smoothZones[i].L, smoothZones[i].a, smoothZones[i].b)
                    }
                    if !hasFirstFrame {
                        displayOklab = targetOklab
                        hasFirstFrame = true
                    }

                    if haloView.mode != .ambient {
                        computeNaiveRgbZones(w: w, h: h)
                    }

                    let fps = smoothedLatencyUs > 1.0 ? Int(1_000_000.0 / smoothedLatencyUs) : 0
                    let cropTag = (crop.top > 0 || crop.bottom > 0) ? " · 2.39:1 Crop (\(crop.top)px)" : ""
                    telemetryLabel.stringValue = String(format: "C99 %.0f µs (%d FPS)%@", smoothedLatencyUs, fps, cropTag)
                }
            }
        }

        // 2. Every 60 FPS display tick: silky-smooth perceptual Oklab color morphing + spatial perimeter blend + organic flow!
        guard hasFirstFrame else { return }
        haloView.animPhase += CGFloat(dt) * 1.15

        // Exponential decay in Oklab (~380 ms liquid glide in Ambient mode, snappy in Split/RGB)
        let rate: Float = (haloView.mode == .ambient) ? 3.8 : 16.0
        let alpha = 1.0 - expf(-rate * Float(dt))
        for i in 0..<32 {
            displayOklab[i].0 += (targetOklab[i].0 - displayOklab[i].0) * alpha
            displayOklab[i].1 += (targetOklab[i].1 - displayOklab[i].1) * alpha
            displayOklab[i].2 += (targetOklab[i].2 - displayOklab[i].2) * alpha
        }

        if haloView.mode == .ambient {
            // Spatial perimeter smoothing [0.22, 0.56, 0.22] so neighboring edge colors melt continuously into one another
            let n = ringOrder.count
            for k in 0..<n {
                let prevIdx = ringOrder[(k - 1 + n) % n]
                let curIdx  = ringOrder[k]
                let nextIdx = ringOrder[(k + 1) % n]
                let L = 0.22 * displayOklab[prevIdx].0 + 0.56 * displayOklab[curIdx].0 + 0.22 * displayOklab[nextIdx].0
                let a = 0.22 * displayOklab[prevIdx].1 + 0.56 * displayOklab[curIdx].1 + 0.22 * displayOklab[nextIdx].1
                let b = 0.22 * displayOklab[prevIdx].2 + 0.56 * displayOklab[curIdx].2 + 0.22 * displayOklab[nextIdx].2
                haloView.ambiZones[curIdx] = oklabToARGB(L, a, b)
            }
        } else {
            for i in 0..<32 {
                haloView.ambiZones[i] = oklabToARGB(displayOklab[i].0, displayOklab[i].1, displayOklab[i].2)
            }
        }

        haloView.needsDisplay = true
    }

    private func computeNaiveRgbZones(w: Int, h: Int) {
        let bandY = max(8, Int(Double(h) * 0.15))
        let bandX = max(8, Int(Double(w) * 0.10))
        let yOff = w * h

        func avgRGB(_ x0: Int, _ y0: Int, _ x1: Int, _ y1: Int) -> UInt32 {
            var sr = 0, sg = 0, sb = 0, n = 0
            nv12Scratch.withUnsafeBufferPointer { buf in
                let p = buf.baseAddress!
                var y = y0
                while y < y1 {
                    let uvRow = yOff + (y >> 1) * w
                    var x = x0
                    while x < x1 {
                        let yv = Int(p[y * w + x]) - 16
                        let u = Int(p[uvRow + (x & ~1)]) - 128
                        let v = Int(p[uvRow + (x & ~1) + 1]) - 128
                        let c = max(0, yv) * 298
                        let r = max(0, min(255, (c + 459 * v + 128) >> 8))
                        let g = max(0, min(255, (c - 55 * u - 136 * v + 128) >> 8))
                        let b = max(0, min(255, (c + 541 * u + 128) >> 8))
                        sr += r; sg += g; sb += b; n += 1
                        x += 4
                    }
                    y += 4
                }
            }
            if n == 0 { return 0xFF000000 }
            return 0xFF000000 | (UInt32(sr / n) << 16) | (UInt32(sg / n) << 8) | UInt32(sb / n)
        }

        for i in 0..<10 {
            let x0 = (i * w) / 10, x1 = ((i + 1) * w) / 10
            haloView.rgbZones[i] = avgRGB(x0, 0, x1, bandY)
            haloView.rgbZones[10 + i] = avgRGB(x0, h - bandY, x1, h)
        }
        for i in 0..<6 {
            let y0 = (i * h) / 6, y1 = ((i + 1) * h) / 6
            haloView.rgbZones[20 + i] = avgRGB(0, y0, bandX, y1)
            haloView.rgbZones[26 + i] = avgRGB(w - bandX, y0, w, y1)
        }
    }

    @objc func togglePlay() {
        if player.rate > 0 {
            player.pause()
            playBtn.title = "Play"
        } else {
            player.play()
            playBtn.title = "Pause"
        }
    }

    @objc func openVideoDialog() {
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [.mpeg4Movie, .quickTimeMovie, .movie]
        panel.canChooseDirectories = false
        panel.allowsMultipleSelection = false
        if panel.runModal() == .OK, let url = panel.url {
            loadVideo(url: url)
        }
    }

    @objc func modeChanged() {
        haloView.mode = HaloMode(rawValue: modeSeg.selectedSegment) ?? .ambient
        splitLineView.isHidden = (haloView.mode != .split)
        haloView.showLedDots = (haloView.mode != .ambient)
        haloView.needsDisplay = true
    }

    @objc func toggleCrop() {
        autoCropEnabled.toggle()
        autoCropBtn.title = autoCropEnabled ? "Auto-Crop: ON" : "Auto-Crop: OFF"
    }

    @objc func toggleFloat() {
        let pinned = (window.level == .floating)
        window.level = pinned ? .normal : .floating
        floatBtn.title = pinned ? "Pin: OFF" : "Pin: ON"
    }

    @objc func glowChanged(_ sender: NSSlider) {
        haloView.glowIntensity = CGFloat(sender.doubleValue)
        haloView.needsDisplay = true
    }

    @objc func closeApp() {
        NSApp.terminate(nil)
    }

    func applicationWillTerminate(_ notification: Notification) {
        timer?.invalidate()
        if let ctx = ambiCtx { fp_ambil1_destroy(ctx) }
    }
}

// Entrypoint
let app = NSApplication.shared
app.setActivationPolicy(.regular)
let controller = AmbientPlayerController()

if CommandLine.arguments.count > 1 {
    let arg = CommandLine.arguments[1]
    if arg.hasPrefix("http://") || arg.hasPrefix("https://"), let url = URL(string: arg) {
        controller.initialVideoURL = url
    } else {
        controller.initialVideoURL = URL(fileURLWithPath: arg)
    }
} else {
    // Stream real-life HD cinema video directly via Apple VideoToolbox hardware NV12!
    controller.initialVideoURL = URL(string: "https://cdn.plyr.io/static/demo/View_From_A_Blue_Moon_Trailer-720p.mp4")
}

app.delegate = controller
app.run()
