// Records one app window plus that app's audio to an MP4 (H.264 + AAC) through ScreenCaptureKit.
// Usage: window_recorder <pid> <out.mp4> <seconds> [width height [fps [video-Mbps [top-inset-points]]]]
// Needs Screen Recording permission for the calling terminal. Unlike `ffmpeg -f avfoundation`,
// it captures the application's own audio, so no loopback device is required.
import AppKit
import AVFoundation
import CoreMedia
import ScreenCaptureKit

let args = Array(CommandLine.arguments.dropFirst())
guard args.count >= 3, let pid = pid_t(args[0]), let seconds = Double(args[2]) else {
    FileHandle.standardError.write("usage: window_recorder <pid> <out.mp4> <seconds> [width height [fps [video-Mbps [top-inset-points]]]]\n".data(using: .utf8)!)
    exit(2)
}
_ = NSApplication.shared // CoreGraphics must be initialised before ScreenCaptureKit runs in a CLI
let outURL = URL(fileURLWithPath: args[1])
let outW = args.count >= 5 ? Int(args[3])! : 1280
let outH = args.count >= 5 ? Int(args[4])! : 720
let fps = args.count >= 6 ? Int(args[5])! : 30
let mbps = args.count >= 7 ? Int(args[6])! : 2
let topInset = args.count >= 8 ? Double(args[7])! : 0 // e.g. the notch strip of a fullscreen window

final class Recorder: NSObject, SCStreamOutput, SCStreamDelegate {
    let writer: AVAssetWriter
    let video: AVAssetWriterInput
    let audio: AVAssetWriterInput
    var started = false
    var frames = 0, audioBuffers = 0
    init(url: URL) throws {
        try? FileManager.default.removeItem(at: url)
        writer = try AVAssetWriter(outputURL: url, fileType: .mp4)
        video = AVAssetWriterInput(mediaType: .video, outputSettings: [
            AVVideoCodecKey: AVVideoCodecType.h264, AVVideoWidthKey: outW, AVVideoHeightKey: outH,
            AVVideoCompressionPropertiesKey: [AVVideoAverageBitRateKey: mbps * 1_000_000,
                                              AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel,
                                              AVVideoMaxKeyFrameIntervalKey: fps * 2]])
        audio = AVAssetWriterInput(mediaType: .audio, outputSettings: [
            AVFormatIDKey: kAudioFormatMPEG4AAC, AVNumberOfChannelsKey: 2,
            AVSampleRateKey: 48000, AVEncoderBitRateKey: 256_000])
        video.expectsMediaDataInRealTime = true
        audio.expectsMediaDataInRealTime = true
        writer.add(video); writer.add(audio)
    }
    func stream(_ stream: SCStream, didOutputSampleBuffer sb: CMSampleBuffer, of type: SCStreamOutputType) {
        guard sb.isValid else { return }
        if type == .screen {
            guard let atts = CMSampleBufferGetSampleAttachmentsArray(sb, createIfNecessary: false) as? [[SCStreamFrameInfo: Any]],
                  let raw = atts.first?[.status] as? Int, SCFrameStatus(rawValue: raw) == .complete else { return }
        }
        if !started {
            guard type == .screen else { return }
            writer.startWriting()
            writer.startSession(atSourceTime: sb.presentationTimeStamp)
            started = true
        }
        if type == .screen, video.isReadyForMoreMediaData { video.append(sb); frames += 1 }
        if type == .audio, audio.isReadyForMoreMediaData { audio.append(sb); audioBuffers += 1 }
    }
    func stream(_ stream: SCStream, didStopWithError error: Error) { print("stream stopped: \(error)") }
}

Task {
    do {
        let content = try await SCShareableContent.excludingDesktopWindows(false, onScreenWindowsOnly: true)
        guard let window = content.windows.filter({ $0.owningApplication?.processID == pid && $0.frame.width >= 320 })
                .max(by: { $0.frame.width * $0.frame.height < $1.frame.width * $1.frame.height }) else { print("window not found"); exit(1) }
        let cfg = SCStreamConfiguration()
        cfg.width = outW; cfg.height = outH
        cfg.minimumFrameInterval = CMTime(value: 1, timescale: CMTimeScale(fps))
        cfg.capturesAudio = true
        cfg.sampleRate = 48000; cfg.channelCount = 2
        cfg.showsCursor = false
        if topInset > 0 {
            cfg.sourceRect = CGRect(x: 0, y: topInset, width: window.frame.width, height: window.frame.height - topInset)
        }
        cfg.pixelFormat = kCVPixelFormatType_32BGRA
        let rec = try Recorder(url: outURL)
        let stream = SCStream(filter: SCContentFilter(desktopIndependentWindow: window), configuration: cfg, delegate: rec)
        let q = DispatchQueue(label: "rec")
        try stream.addStreamOutput(rec, type: .screen, sampleHandlerQueue: q)
        try stream.addStreamOutput(rec, type: .audio, sampleHandlerQueue: q)
        try await stream.startCapture()
        print("recording window \(window.windowID) \(window.frame) for \(seconds)s")
        fflush(stdout)
        try await Task.sleep(nanoseconds: UInt64(seconds * 1e9))
        try await stream.stopCapture()
        q.sync {}
        rec.video.markAsFinished(); rec.audio.markAsFinished()
        await rec.writer.finishWriting()
        print("done: \(rec.frames) video frames, \(rec.audioBuffers) audio buffers, status \(rec.writer.status.rawValue)")
        exit(0)
    } catch { print("error: \(error)"); exit(1) }
}
RunLoop.main.run()
