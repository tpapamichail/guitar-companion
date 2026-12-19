// swift-compat: proves that the JUCE port's C++ codec and the Swift app agree on
// every persisted JSON document.
//
//   swift-compat generate <golden dir>   writes the golden files with the Swift encoder
//   swift-compat verify <golden dir>     fails (exit 1) when a golden file is stale or
//                                        a C++-written file in <golden dir>/cpp does not
//                                        decode to the expected Swift value
import AVFoundation
import Foundation
import GuitarCompanionCore

// MARK: - Reference values

/// Input for the "full" golden song: every key populated. The golden files are this
/// document decoded and re-encoded by the real Swift types.
let fullSongSource = #"""
{"id":"11111111-2222-4333-8444-555555555555","title":"Τίτλος \"quoted\" ü 🎸","artist":"A\\B","album":"Al",
 "durationSeconds":180.5,"sampleRate":44100,"sourceFileName":"source.mp3","originalPath":"/x/y.mp3",
 "artworkFileName":"artwork.jpg","dateImported":700000000.25,"lastPracticed":700000200,"isFavorite":true,
 "stems":{"instrumental":"stems/abc/instrumental.wav","vocals":"stems/abc/vocals.wav"},
 "separation":{"modelID":"zfturbo-vocals-v1","modelName":"M","quality":"balanced","date":700000100,"elapsedSeconds":2.07},
 "mixer":{"channels":{"vocals":{"volume":0.7,"pan":0,"isMuted":true,"isSoloed":false},
                      "instrumental":{"volume":1,"pan":-0.25,"isMuted":false,"isSoloed":true}},
          "masterVolume":0.9,"vocalLeveling":false,"stabilizeBacking":true},
 "loops":[{"id":"AAAAAAAA-0000-4000-8000-000000000001","name":"Loop 1","region":{"start":8,"end":16}},
          {"id":"AAAAAAAA-0000-4000-8000-000000000002","name":"Solo","region":{"start":30.125,"end":42.5}}],
 "practice":{"rate":0.75,"pitchSemitones":-2,"metronome":true,"countInBars":1,"clickVolume":0.1},
 "mixes":[{"id":"BBBBBBBB-0000-4000-8000-000000000001","name":"Mix 1",
           "channels":{"vocals":{"volume":0.3,"pan":0.5,"isMuted":false,"isSoloed":false}},
           "masterVolume":1,"stabilizeBacking":true,"vocalLeveling":false},
          {"id":"BBBBBBBB-0000-4000-8000-000000000002","name":"Old mix",
           "channels":{"instrumental":{"volume":2,"pan":-1,"isMuted":true,"isSoloed":true}},
           "masterVolume":0.8}],
 "analysis":{"version":5,"stemsFolder":"stems/abc","detectedBPM":120,"bpmConfidence":0.9,"detectedFirstBeat":0.5,
   "detectedBeats":[0.5,1,1.5],"detectedKey":{"tonic":7,"isMinor":false},"keyConfidence":0.8,
   "chords":[{"start":0,"end":2,"chord":{"root":7,"quality":""},"confidence":0.7},
             {"start":2,"end":4,"chord":{"root":0,"quality":"maj7","bass":4},"confidence":0.6},
             {"start":4,"end":5,"confidence":0.1},
             {"start":5,"end":6,"chord":{"root":9,"quality":"m7"},"confidence":0.45}],
   "detectedMeter":{"meter":"sixEight","offset":1,"division":3,"confidence":0.4},
   "meterOverride":"nine2232","bpmOverride":96,"firstBeatOverride":0.25,
   "keyOverride":{"tonic":4,"isMinor":true},"barOffset":2},
 "lyrics":"[00:01.00]Hello\n[00:02.50]Κόσμε \\ / \"end\"",
 "takes":[{"id":"CCCCCCCC-0000-4000-8000-000000000001","name":"Take 1",
           "fileName":"takes/CCCCCCCC-0000-4000-8000-000000000001.wav","date":700000300,
           "start":1.5,"end":9.25,"rate":0.75,"volume":0.5,"isMuted":true}]}
"""#

/// A document with only the required keys and a legacy `isMinor` chord, as written
/// by early versions of the Swift app. Written verbatim, never re-encoded.
let legacyMinimalSource = #"""
{
  "id" : "6F1C2D3E-0000-4000-8000-000000000001",
  "title" : "Old",
  "artist" : "",
  "album" : "",
  "durationSeconds" : 3,
  "sampleRate" : 44100,
  "sourceFileName" : "source.wav",
  "originalPath" : "\/x.wav",
  "dateImported" : 0,
  "analysis" : {
    "version" : 1,
    "stemsFolder" : "stems\/old",
    "detectedBPM" : 100,
    "bpmConfidence" : 0.5,
    "detectedFirstBeat" : 0.25,
    "keyConfidence" : 0.3,
    "chords" : [
      { "start" : 0, "end" : 2, "chord" : { "root" : 9, "isMinor" : true }, "confidence" : 0.9 }
    ],
    "barOffset" : 0
  }
}

"""#

func leadRig() -> RigSettings { .preset(.lead) }

func fullRig() -> RigSettings {
    var rig = RigSettings.preset(.crunch)
    rig.inputGainDB = -3.5
    rig.latencyNudgeMS = 12.25
    rig.inputChannel = 1
    rig.inputDeviceUID = "AppleUSBAudioEngine:Focusrite:1"
    rig.bufferFrames = 256
    rig.monitoring = false
    rig.plugin = PluginReference(AudioComponentDescription(
        componentType: 0x6175_6678, componentSubType: 0x6162_6364,
        componentManufacturer: 0x4465_6D6F, componentFlags: 0, componentFlagsMask: 0))
    return rig
}

/// Analyses whose click-track cache names the C++ port must reproduce byte for byte
/// (WP6b). Each covers a different input of the name: overrides, a wrapped negative
/// first beat, beat maps with and without a shift, meters, divisions, non-ASCII folders.
let clickNameSources: [String] = [
    #"{"version":5,"stemsFolder":"stems/a","detectedBPM":120,"bpmConfidence":0.9,"detectedFirstBeat":0.5,"keyConfidence":0,"chords":[],"barOffset":0}"#,
    #"{"version":5,"stemsFolder":"stems/a","detectedBPM":120,"bpmConfidence":0.9,"detectedFirstBeat":0.5,"keyConfidence":0,"chords":[],"bpmOverride":121,"barOffset":0}"#,
    #"{"version":5,"stemsFolder":"stems/a","detectedBPM":120,"bpmConfidence":0.9,"detectedFirstBeat":0.5,"keyConfidence":0,"chords":[],"firstBeatOverride":0,"barOffset":2}"#,
    #"{"version":5,"stemsFolder":"stems/b","detectedBPM":97.333333333,"bpmConfidence":0.5,"detectedFirstBeat":-0.3,"keyConfidence":0,"chords":[],"barOffset":0}"#,
    #"{"version":5,"stemsFolder":"stems/c","detectedBPM":118.7,"bpmConfidence":0.9,"detectedFirstBeat":0.25,"detectedBeats":[0.25,0.75,1.25,1.7,2.1,2.5,2.9,3.3,3.7],"keyConfidence":0,"chords":[],"barOffset":0}"#,
    #"{"version":5,"stemsFolder":"stems/c","detectedBPM":118.7,"bpmConfidence":0.9,"detectedFirstBeat":0.25,"detectedBeats":[0.25,0.75,1.25,1.7,2.1,2.5,2.9,3.3,3.7],"keyConfidence":0,"chords":[],"firstBeatOverride":0.123456789,"barOffset":3}"#,
    #"{"version":5,"stemsFolder":"stems/c","detectedBPM":118.7,"bpmConfidence":0.9,"detectedFirstBeat":0.25,"detectedBeats":[0.25,0.75,1.25,1.7,2.1,2.5,2.9,3.3,3.7],"keyConfidence":0,"chords":[],"bpmOverride":90,"barOffset":0}"#,
    #"{"version":5,"stemsFolder":"test","detectedBPM":120,"bpmConfidence":1,"detectedFirstBeat":0,"keyConfidence":0,"chords":[],"detectedMeter":{"meter":"nine2223","offset":1,"division":2,"confidence":0.9},"barOffset":0}"#,
    #"{"version":5,"stemsFolder":"test","detectedBPM":120,"bpmConfidence":1,"detectedFirstBeat":0,"keyConfidence":0,"chords":[],"detectedMeter":{"meter":"nine2223","offset":1,"division":2,"confidence":0.9},"meterOverride":"nine2232","firstBeatOverride":0,"barOffset":2}"#,
    #"{"version":5,"stemsFolder":"test","detectedBPM":120,"bpmConfidence":1,"detectedFirstBeat":0.1,"keyConfidence":0,"chords":[],"detectedMeter":{"meter":"sixEight","offset":-1,"division":0,"confidence":0},"barOffset":0}"#,
    #"{"version":5,"stemsFolder":"test","detectedBPM":80,"bpmConfidence":1,"detectedFirstBeat":-1.9,"keyConfidence":0,"chords":[],"detectedMeter":{"meter":"twelveEight","offset":5,"division":3,"confidence":0.8},"barOffset":0}"#,
    #"{"version":5,"stemsFolder":"stems/Τίτλος 🎸 \"x\"","detectedBPM":143.99999,"bpmConfidence":1,"detectedFirstBeat":12.34565,"keyConfidence":0,"chords":[],"meterOverride":"seven322","barOffset":0}"#,
    #"{"version":5,"stemsFolder":"","detectedBPM":0,"bpmConfidence":0,"detectedFirstBeat":0.5,"keyConfidence":0,"chords":[],"barOffset":0}"#,
]

/// `[{analysis, bpm, firstBeat, clickDivision, clickOffset, clickTrackFileName}]`.
func clickNames() throws -> Data {
    let rows: [[String: Any]] = try clickNameSources.enumerated().map { index, source in
        let analysis = try decode(SongAnalysis.self, Data(source.utf8), "click name source \(index)")
        return [
            "analysis": try JSONSerialization.jsonObject(with: try encoder(pretty: false).encode(analysis)),
            "bpm": analysis.bpm,
            "firstBeat": analysis.firstBeat,
            "clickDivision": analysis.clickDivision,
            "clickOffset": analysis.clickOffset,
            "clickTrackFileName": analysis.clickTrackFileName,
        ]
    }
    return try JSONSerialization.data(withJSONObject: rows, options: [.prettyPrinted, .sortedKeys])
}

// MARK: - Helpers

struct Failure: Error, CustomStringConvertible { let description: String }

func encoder(pretty: Bool) -> JSONEncoder {
    let e = JSONEncoder()
    e.outputFormatting = pretty ? [.prettyPrinted, .sortedKeys] : [.sortedKeys]
    return e
}

func decode<T: Decodable>(_ type: T.Type, _ data: Data, _ what: String) throws -> T {
    do { return try JSONDecoder().decode(T.self, from: data) } catch {
        throw Failure(description: "\(what): Swift could not decode it: \(error)")
    }
}

func fullSong() throws -> Song { try decode(Song.self, Data(fullSongSource.utf8), "reference song") }

/// Every key path of a JSON value, depth first. Array elements are entered, not removed.
func keyPaths(_ value: Any, prefix: [Any] = []) -> [[Any]] {
    if let object = value as? [String: Any] {
        return object.keys.sorted().flatMap { key in [prefix + [key]] + keyPaths(object[key]!, prefix: prefix + [key]) }
    }
    if let array = value as? [Any] {
        return array.enumerated().flatMap { keyPaths($0.element, prefix: prefix + [$0.offset]) }
    }
    return []
}

/// `value` with the key at `path` removed (`replacement == nil`) or replaced.
func editing(_ value: Any, at path: ArraySlice<Any>, replacement: Any?) -> Any {
    guard let head = path.first else { return value }
    if var object = value as? [String: Any], let key = head as? String {
        if path.count == 1 {
            object[key] = replacement
        } else {
            object[key] = editing(object[key]!, at: path.dropFirst(), replacement: replacement)
        }
        return object
    }
    if var array = value as? [Any], let index = head as? Int {
        array[index] = editing(array[index], at: path.dropFirst(), replacement: replacement)
        return array
    }
    return value
}

/// For each key path of the full song: does the Swift decoder still accept the
/// document when that key is removed, or when its value is `null`?
func keyTable(_ document: Data) throws -> Data {
    let root = try JSONSerialization.jsonObject(with: document)
    func decodes(_ edited: Any) -> Bool {
        guard let data = try? JSONSerialization.data(withJSONObject: edited) else { return false }
        return (try? JSONDecoder().decode(Song.self, from: data)) != nil
    }
    let rows: [[String: Any]] = keyPaths(root).map { path in
        [
            "path": path,
            "removable": decodes(editing(root, at: path[...], replacement: nil)),
            "nullable": decodes(editing(root, at: path[...], replacement: NSNull())),
        ]
    }
    return try JSONSerialization.data(withJSONObject: rows, options: [.prettyPrinted, .sortedKeys])
}

func goldenFiles() throws -> [(name: String, data: Data)] {
    let song = try fullSong()
    let compact = try encoder(pretty: false).encode(song)
    _ = try decode(Song.self, Data(legacyMinimalSource.utf8), "legacy minimal song")
    return [
        ("song-full.json", try encoder(pretty: true).encode(song) + Data("\n".utf8)),
        ("song-full.compact.json", compact),
        ("song-full.keys.json", try keyTable(compact) + Data("\n".utf8)),
        ("song-legacy-minimal.json", Data(legacyMinimalSource.utf8)),
        ("rig-lead.json", try encoder(pretty: true).encode(leadRig()) + Data("\n".utf8)),
        ("rig-full.json", try encoder(pretty: true).encode(fullRig()) + Data("\n".utf8)),
        ("click-names.json", try clickNames() + Data("\n".utf8)),
    ]
}

// MARK: - Commands

func generate(_ dir: URL) throws {
    try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
    for file in try goldenFiles() {
        try file.data.write(to: dir.appendingPathComponent(file.name))
        print("wrote \(file.name)")
    }
}

func verify(_ dir: URL) throws -> [String] {
    var failures: [String] = []
    func check(_ what: String, _ body: () throws -> Bool) {
        do {
            if try body() { print("ok   \(what)") } else { failures.append(what); print("FAIL \(what)") }
        } catch {
            failures.append("\(what): \(error)"); print("FAIL \(what): \(error)")
        }
    }
    for file in try goldenFiles() {
        check("golden \(file.name) matches the Swift encoder (run.sh generate if not)") {
            (try? Data(contentsOf: dir.appendingPathComponent(file.name))) == file.data
        }
    }
    let cpp = dir.appendingPathComponent("cpp")
    func read(_ name: String) throws -> Data { try Data(contentsOf: cpp.appendingPathComponent(name)) }
    check("cpp/song-full.json decodes to the reference song") {
        try decode(Song.self, try read("song-full.json"), "cpp/song-full.json") == (try fullSong())
    }
    check("cpp/song-legacy-minimal.json decodes to the legacy song") {
        let expected = try decode(Song.self, Data(legacyMinimalSource.utf8), "legacy")
        return try decode(Song.self, try read("song-legacy-minimal.json"), "cpp/song-legacy-minimal.json") == expected
    }
    check("cpp/rig-lead.json decodes to the lead preset") {
        try decode(RigSettings.self, try read("rig-lead.json"), "cpp/rig-lead.json") == leadRig()
    }
    check("cpp/rig-full.json decodes to the full rig (JUCE-only keys ignored)") {
        try decode(RigSettings.self, try read("rig-full.json"), "cpp/rig-full.json") == fullRig()
    }
    return failures
}

let arguments = CommandLine.arguments
guard arguments.count == 3, ["generate", "verify"].contains(arguments[1]) else {
    FileHandle.standardError.write(Data("usage: swift-compat generate|verify <golden dir>\n".utf8))
    exit(2)
}
let dir = URL(fileURLWithPath: arguments[2], isDirectory: true)
do {
    if arguments[1] == "generate" {
        try generate(dir)
    } else {
        let failures = try verify(dir)
        if !failures.isEmpty {
            FileHandle.standardError.write(Data("swift-compat: \(failures.count) check(s) failed\n".utf8))
            exit(1)
        }
        print("swift-compat: all checks passed")
    }
} catch {
    FileHandle.standardError.write(Data("swift-compat: \(error)\n".utf8))
    exit(1)
}
