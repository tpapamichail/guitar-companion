// swift-compat: proves that the JUCE port's C++ codec and the Swift app agree on
// every persisted JSON document.
//
//   swift-compat generate <golden dir>   writes the golden files with the Swift encoder
//   swift-compat verify <golden dir>     fails (exit 1) when a golden file is stale or
//                                        a C++-written file in <golden dir>/cpp does not
//                                        decode to the expected Swift value
//
// It also writes golden/library.sqlite with the Swift LibraryStore and checks that the
// C++-written golden/cpp/library.sqlite opens in the Swift app with the same content
// and the same stored columns.
import AVFoundation
import Foundation
import GuitarCompanionCore
import SQLite3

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


// MARK: - Library database (plan §4.1)

/// Practice sessions of the golden library (kept in sync with LibraryCompatTests.cpp).
func goldenSessions() -> [PracticeSession] {
    [
        PracticeSession(id: UUID(uuidString: "DDDDDDDD-0000-4000-8000-000000000002")!, songID: nil,
                        start: Date(timeIntervalSinceReferenceDate: 699_999_000.5), seconds: 12),
        PracticeSession(id: UUID(uuidString: "DDDDDDDD-0000-4000-8000-000000000001")!,
                        songID: UUID(uuidString: "11111111-2222-4333-8444-555555555555")!,
                        start: Date(timeIntervalSinceReferenceDate: 700_000_500.25), seconds: 95.5),
    ]
}

/// A row whose document does not decode: both apps must skip it (same SQL as the C++ test).
let brokenRowSQL = """
    INSERT INTO songs (id, title, artist, date_imported, last_practiced, favorite, document) \
    VALUES ('DEADBEEF-0000-4000-8000-000000000000', 'Broken', '', 2000000000, NULL, 0, \
    CAST('{"id":"broken"}' AS BLOB));
    """

func goldenSongs() throws -> [Song] {
    [try fullSong(), try decode(Song.self, Data(legacyMinimalSource.utf8), "legacy minimal song")]
}

/// Runs `body` on a raw connection to `url`.
func withDatabase<T>(_ url: URL, _ body: (OpaquePointer?) throws -> T) throws -> T {
    var db: OpaquePointer?
    guard sqlite3_open_v2(url.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK else {
        sqlite3_close(db)
        throw Failure(description: "cannot open \(url.lastPathComponent)")
    }
    defer { sqlite3_close(db) }
    return try body(db)
}

/// Every row of `sql`, each column as text ("NULL" for SQL NULL).
func rows(_ url: URL, _ sql: String) throws -> [[String]] {
    try withDatabase(url) { db in
        var statement: OpaquePointer?
        guard sqlite3_prepare_v2(db, sql, -1, &statement, nil) == SQLITE_OK else {
            throw Failure(description: String(cString: sqlite3_errmsg(db)))
        }
        defer { sqlite3_finalize(statement) }
        var result: [[String]] = []
        while sqlite3_step(statement) == SQLITE_ROW {
            result.append((0..<sqlite3_column_count(statement)).map { column in
                sqlite3_column_text(statement, column).map { String(cString: $0) } ?? "NULL"
            })
        }
        return result
    }
}

/// What both apps must store identically, except the JSON documents (key order may differ).
func storedColumns(_ url: URL) throws -> [[String]] {
    try rows(url, "SELECT type, name, sql FROM sqlite_master ORDER BY rowid")
        + rows(url, "SELECT id, title, artist, quote(date_imported), quote(last_practiced), favorite, typeof(document) FROM songs ORDER BY id")
        + rows(url, "SELECT id, quote(song_id), quote(start), quote(seconds) FROM practice_sessions ORDER BY id")
        + rows(url, "PRAGMA journal_mode").prefix(1)
}

func makeTemporaryDirectory() throws -> URL {
    let url = FileManager.default.temporaryDirectory.appendingPathComponent("swift-compat-\(UUID().uuidString)")
    try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
    return url
}

/// The golden library written by the Swift LibraryStore, as a single file (the store
/// is closed, so SQLite has checkpointed and removed the WAL).
func swiftLibrary() throws -> Data {
    let dir = try makeTemporaryDirectory()
    defer { try? FileManager.default.removeItem(at: dir) }
    let url = dir.appendingPathComponent("library.sqlite")
    do {
        let store = try LibraryStore(databaseURL: url)
        for song in try goldenSongs() { try store.upsert(song) }
        for session in goldenSessions() { try store.record(session) }
    }
    try withDatabase(url) { db in
        guard sqlite3_exec(db, brokenRowSQL, nil, nil, nil) == SQLITE_OK else {
            throw Failure(description: String(cString: sqlite3_errmsg(db)))
        }
    }
    return try Data(contentsOf: url)
}

/// Opens a copy of `file` with the Swift LibraryStore and checks its content.
func checkLibrary(_ file: URL, storedLike reference: URL? = nil) throws -> Bool {
    let dir = try makeTemporaryDirectory()
    defer { try? FileManager.default.removeItem(at: dir) }
    let copy = dir.appendingPathComponent("library.sqlite")
    try FileManager.default.copyItem(at: file, to: copy)
    if let reference {
        let referenceCopy = dir.appendingPathComponent("reference.sqlite")
        try FileManager.default.copyItem(at: reference, to: referenceCopy)
        let (mine, theirs) = (try storedColumns(copy), try storedColumns(referenceCopy))
        guard mine == theirs else {
            throw Failure(description: "stored columns differ:\n\(mine)\nexpected:\n\(theirs)")
        }
    }
    let store = try LibraryStore(databaseURL: copy)
    let songs = try store.allSongs()
    guard songs == (try goldenSongs()) else {
        throw Failure(description: "songs differ: \(songs.map(\.title))")
    }
    guard try store.sessions() == goldenSessions(),
          try store.sessions(since: Date(timeIntervalSinceReferenceDate: 700_000_000)) == [goldenSessions()[1]] else {
        throw Failure(description: "practice sessions differ: \(try store.sessions())")
    }
    return true
}

// MARK: - Analysis estimates (WP6a)

/// The Swift estimators on deterministic synthetic signals. The C++ port reads
/// golden/analysis-estimates.json and compares within tolerances: Accelerate and
/// pffft round differently, so `verify` does not byte-check this file.
struct EstimateRow: Encodable {
    struct Segment: Encodable { let start: Double; let end: Double; let chord: String?; let confidence: Double }
    struct Key: Encodable { let tonic: Int; let isMinor: Bool; let confidence: Double }
    struct MeterRow: Encodable { let meter: String; let offset: Int; let division: Int; let confidence: Double }
    let name: String
    var bpm: Double? = nil
    var confidence: Double? = nil
    var firstBeat: Double? = nil
    var beats: [Double]? = nil
    var key: Key? = nil
    var chords: [Segment]? = nil
    var meter: MeterRow? = nil
}

enum Signals {
    static let sr = 44_100.0

    static func clickTrack(bpm: Double, firstBeat: Double, seconds: Double) -> [Float] {
        var x = [Float](repeating: 0, count: Int(seconds * sr))
        var t = firstBeat, n = 0
        while t < seconds {
            let start = Int(t * sr)
            let freq: Float = n % 4 == 0 ? 1_500 : 1_000
            for i in 0..<Int(0.03 * sr) where start + i < x.count {
                let tt = Float(i) / Float(sr)
                x[start + i] += 0.8 * sin(2 * .pi * freq * tt) * exp(-tt * 120)
            }
            t += 60 / bpm; n += 1
        }
        return x
    }

    static func hits(_ beats: [Double]) -> [Float] {
        var samples = [Float](repeating: 0, count: Int((beats.last! + 0.2) * sr))
        for (i, time) in beats.enumerated() {
            let start = Int((time * sr).rounded())
            let level: Float = i.isMultiple(of: 4) ? 0.9 : 0.6
            for j in 0..<1200 {
                let t = Float(j) / Float(sr)
                samples[start + j] += level * sin(2 * .pi * 1000 * t) * exp(-120 * t)
            }
        }
        return samples
    }

    static func notes(_ midi: [Int], seconds: Double) -> [Float] {
        let count = Int(seconds * sr)
        var x = [Float](repeating: 0, count: count)
        for m in midi {
            let f = 440 * pow(2, Float(m - 69) / 12)
            for h in 1...4 {
                let amp = 0.15 / Float(h)
                let w = 2 * Float.pi * f * Float(h) / Float(sr)
                for i in 0..<count { x[i] += amp * sin(w * Float(i)) }
            }
        }
        let fade = Int(0.01 * sr)
        for i in 0..<fade { x[i] *= Float(i) / Float(fade); x[count - 1 - i] *= Float(i) / Float(fade) }
        return x
    }

    static func strum(_ notes: [Int], seconds: Double) -> [Float] {
        var samples = [Float](repeating: 0, count: Int(seconds * sr))
        for (string, midi) in notes.enumerated() {
            let start = Int(Double(string) * 0.009 * sr)
            let frequency = 440 * pow(2, Double(midi - 69) / 12)
            for i in start..<samples.count {
                let t = Double(i - start) / sr
                let phase = 2 * Double.pi * frequency * t
                let tone = sin(phase) + 0.6 * sin(2 * phase) + 0.4 * sin(3 * phase) + 0.2 * sin(5 * phase)
                samples[i] += Float(0.08 * exp(-3 * t) * tone)
            }
        }
        return samples
    }

    /// MeterTests.swift `analyse` drum stem, 22.05 kHz.
    static func meterDrums(units: Int, accents: [Int], period: Double, pickup: Int) -> [Float] {
        let rate = 22_050.0
        let count = max(24, units * 5)
        return (0..<Int(Double(count) * period * rate)).map { i in
            let time = Double(i) / rate - 0.08
            guard time >= 0 else { return 0 }
            let n = Int(time / period)
            let phase = time - Double(n) * period
            guard phase < 0.05 else { return 0 }
            let pos = (n + units - pickup) % units
            let level = pos == 0 ? 0.95 : accents.contains(pos) ? 0.6 : 0.24
            return Float(level * exp(-95 * phase) * sin(2 * .pi * 450 * phase))
        }
    }
}

func tempoRow(_ name: String, _ signal: [Float]) -> EstimateRow {
    let tempo = TempoEstimator.estimate(signal, sampleRate: Signals.sr)
    return EstimateRow(name: name, bpm: tempo.bpm, confidence: tempo.confidence, firstBeat: tempo.firstBeat,
                       beats: tempo.beats)
}

func chordRow(_ name: String, _ signal: [Float], beats: [Double]?) -> EstimateRow {
    let segments = ChordEstimator.estimate(signal, sampleRate: Signals.sr, beatTimes: beats)
    let key = KeyEstimator.estimate(signal, sampleRate: Signals.sr)
    return EstimateRow(name: name,
                       key: .init(tonic: key.key.tonic, isMinor: key.key.isMinor, confidence: key.confidence),
                       chords: segments.map { .init(start: $0.start, end: $0.end, chord: $0.chord?.name,
                                                    confidence: $0.confidence) })
}

func analysisEstimates() throws -> Data {
    var tempoChange = [0.2]
    for i in 0..<48 { tempoChange.append(tempoChange.last! + (i < 16 ? 0.5 : (i < 32 ? 0.42 : 0.56))) }
    let pad = [[48, 60, 64, 67], [43, 59, 62, 67], [45, 60, 64, 69], [41, 60, 65, 69]]
        .flatMap { Signals.notes($0, seconds: 2) }
    let sevenths = [[48, 52, 55, 59], [45, 52, 55, 60, 64], [50, 57, 62, 64], [50, 57, 62, 67],
                    [50, 57, 62, 66], [43, 47, 50, 55, 59, 65], [28, 48, 55, 59, 64]]
        .flatMap { Signals.strum($0, seconds: 1) }
    var rows = [
        tempoRow("click-120", Signals.clickTrack(bpm: 120, firstBeat: 0.25, seconds: 20)),
        tempoRow("click-75", Signals.clickTrack(bpm: 75, firstBeat: 0, seconds: 20)),
        tempoRow("tempo-change", Signals.hits(tempoChange)),
        chordRow("pad", pad, beats: nil),
        chordRow("pad-grid", pad, beats: stride(from: 0.0, to: 8, by: 0.5).map { $0 }),
        chordRow("sevenths", sevenths, beats: nil),
        chordRow("sevenths-grid", sevenths, beats: (0..<7).map(Double.init)),
    ]
    // MeterEstimator is internal; go through AudioAnalyzer with a stem file.
    let dir = try makeTemporaryDirectory()
    defer { try? FileManager.default.removeItem(at: dir) }
    let drums = Signals.meterDrums(units: 7, accents: [3, 5], period: 0.38, pickup: 1)
    let url = dir.appendingPathComponent("drums.wav")
    let format = AVAudioFormat(standardFormatWithSampleRate: 22_050, channels: 2)!
    let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(drums.count))!
    buffer.frameLength = AVAudioFrameCount(drums.count)
    for (i, sample) in drums.enumerated() {
        buffer.floatChannelData![0][i] = sample
        buffer.floatChannelData![1][i] = sample
    }
    let settings: [String: Any] = [AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: 22_050.0,
                                   AVNumberOfChannelsKey: 2, AVLinearPCMBitDepthKey: 32, AVLinearPCMIsFloatKey: true]
    try AVAudioFile(forWriting: url, settings: settings, commonFormat: .pcmFormatFloat32, interleaved: false)
        .write(from: buffer)
    let song = try AudioAnalyzer.analyze(stems: [.drums: url], stemsFolder: "test")
    rows.append(EstimateRow(name: "meter-7-8", bpm: song.detectedBPM, confidence: song.bpmConfidence,
                            firstBeat: song.detectedFirstBeat, beats: song.detectedBeats,
                            meter: song.detectedMeter.map { .init(meter: $0.meter.rawValue, offset: $0.offset,
                                                                  division: $0.division, confidence: $0.confidence) }))
    return try encoder(pretty: true).encode(rows) + Data("\n".utf8)
}

// MARK: - Commands

func generate(_ dir: URL) throws {
    try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
    for file in try goldenFiles() {
        try file.data.write(to: dir.appendingPathComponent(file.name))
        print("wrote \(file.name)")
    }
    try swiftLibrary().write(to: dir.appendingPathComponent("library.sqlite"))
    print("wrote library.sqlite")
    try analysisEstimates().write(to: dir.appendingPathComponent("analysis-estimates.json"))
    print("wrote analysis-estimates.json")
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
    func golden(_ name: String) -> URL { dir.appendingPathComponent(name) }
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
    // A SQLite file is not byte-reproducible across SQLite versions, so the Swift
    // library is checked by content and stored columns instead of bytes.
    check("golden library.sqlite stores what the Swift LibraryStore writes and reads back (run.sh generate if not)") {
        let dir = try makeTemporaryDirectory()
        defer { try? FileManager.default.removeItem(at: dir) }
        let fresh = dir.appendingPathComponent("fresh.sqlite")
        try swiftLibrary().write(to: fresh)
        return try checkLibrary(fresh) && checkLibrary(golden("library.sqlite"), storedLike: fresh)
    }
    check("cpp/library.sqlite opens in the Swift app with the same content and columns") {
        try checkLibrary(cpp.appendingPathComponent("library.sqlite"), storedLike: golden("library.sqlite"))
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
