import Foundation
import Testing
@testable import GuitarCompanionCore

@Suite struct WorkerProtocolTests {
    func decode(_ json: String) -> WorkerEvent { WorkerEvent.decode(line: Data(json.utf8)) }

    @Test func encodesSeparateRequestAsSingleJSONLine() throws {
        let req = WorkerRequest.separate(id: "j1", input: URL(fileURLWithPath: "/a b/song.mp3"),
                                         outputDir: URL(fileURLWithPath: "/out"), modelID: "m")
        let line = try req.encodedLine()
        #expect(line.last == UInt8(ascii: "\n"))
        #expect(line.filter { $0 == UInt8(ascii: "\n") }.count == 1)
        let obj = try JSONSerialization.jsonObject(with: line) as! [String: String]
        #expect(obj == ["type": "separate", "id": "j1", "input": "/a b/song.mp3",
                        "output_dir": "/out", "model": "m"])
    }

    @Test func encodesCancelAndHello() throws {
        let cancel = try JSONSerialization.jsonObject(with: WorkerRequest.cancel(id: "j").encodedLine()) as! [String: String]
        #expect(cancel == ["type": "cancel", "id": "j"])
        let hello = try JSONSerialization.jsonObject(with: WorkerRequest.hello(id: "h").encodedLine()) as! [String: String]
        #expect(hello == ["type": "hello", "id": "h"])
    }

    @Test func decodesHello() {
        #expect(decode(#"{"type":"hello","id":"h","protocol":1,"worker_version":"0.1.0","mlx_device":"gpu:0","separator_version":"0.1.20"}"#)
                == .hello(id: "h", info: WorkerInfo(protocolVersion: 1, device: "gpu:0", separatorVersion: "0.1.20")))
    }

    @Test func decodesProgressAndStatus() {
        #expect(decode(#"{"type":"progress","id":"j","stage":"separating","fraction":0.25}"#) == .progress(id: "j", stage: .separating, fraction: 0.25))
        #expect(decode(#"{"type":"progress","id":"j","stage":"downloading_model","fraction":0.5}"#) == .progress(id: "j", stage: .downloadingModel, fraction: 0.5))
        #expect(decode(#"{"type":"status","id":"j","stage":"downloading_model"}"#) == .status(id: "j", stage: .downloadingModel))
    }

    @Test func decodesResultIntoStemURLs() {
        let ev = decode(#"{"type":"result","id":"j","stems":{"vocals":"/o/vocals.wav","instrumental":"/o/instrumental.wav"},"elapsed_s":3.5}"#)
        #expect(ev == .result(id: "j", stems: [.vocals: URL(fileURLWithPath: "/o/vocals.wav"),
                                                .instrumental: URL(fileURLWithPath: "/o/instrumental.wav")],
                              elapsed: 3.5))
    }

    @Test func decodesErrorsAndCancellation() {
        #expect(decode(#"{"type":"error","id":"j","code":"busy","message":"m"}"#) == .error(id: "j", code: "busy", message: "m"))
        #expect(decode(#"{"type":"error","id":null,"code":"protocol_error","message":"x"}"#) == .error(id: nil, code: "protocol_error", message: "x"))
        #expect(decode(#"{"type":"cancelled","id":"j"}"#) == .cancelled(id: "j"))
    }

    @Test func decodesModelList() {
        let ev = decode(#"{"type":"models","id":"l","models":[{"id":"zf","display_name":"ZF","architecture":"MelBand-RoFormer","mode":"vocals","stems":["vocals","instrumental"],"quality_tiers":["fast"],"approx_download_mb":68,"license_note":"n","installed":true}]}"#)
        guard case .models(let id, let models) = ev else { Issue.record("got \(ev)"); return }
        #expect(id == "l")
        #expect(models == [SeparationModel(id: "zf", displayName: "ZF", architecture: "MelBand-RoFormer",
                                           mode: .vocals, stems: [.vocals, .instrumental], qualityTiers: [.fast],
                                           approxDownloadMB: 68, licenseNote: "n", isInstalled: true)])
    }

    @Test func decodesConversionAndAvailability() {
        let ev = decode(#"{"type":"models","id":"l","models":[{"id":"sw","display_name":"SW","architecture":"BS-RoFormer","mode":"band6","stems":["vocals","drums","bass","guitar","piano","other"],"quality_tiers":["balanced"],"approx_download_mb":700,"license_note":"","installed":false,"requires_conversion":true,"available":false}]}"#)
        guard case .models(_, let models) = ev else { Issue.record("got \(ev)"); return }
        #expect(models.first?.requiresConversion == true)
        #expect(models.first?.isAvailable == false)
        #expect(models.first?.stems.count == 6)
    }

    @Test func decodesStudioQualityAndPersistsSeparation() throws {
        let ev = decode(#"{"type":"models","id":"l","models":[{"id":"studio-band6","display_name":"Studio","architecture":"Ensemble","mode":"band6","stems":["vocals","drums","bass","guitar","piano","other"],"quality_tiers":["studio"],"approx_download_mb":1996,"license_note":"","installed":false,"requires_conversion":true,"available":true}]}"#)
        guard case .models(_, let models) = ev else { Issue.record("got \(ev)"); return }
        let tier = try #require(models.first?.qualityTiers.first)
        let record = SeparationRecord(modelID: "studio-band6", modelName: "Studio", quality: tier,
                                      date: Date(), elapsedSeconds: 30)
        let restored = try JSONDecoder().decode(SeparationRecord.self, from: JSONEncoder().encode(record))
        #expect(restored.quality.rawValue == "studio")
    }

    @Test func malformedLineBecomesUnknown() {
        #expect(decode("not json") == .unknown("not json"))
        #expect(decode(#"{"type":"surprise","id":"x"}"#) == .unknown(#"{"type":"surprise","id":"x"}"#))
    }
}

@Suite struct LineBufferTests {
    @Test func splitsCompleteLinesAndKeepsRemainder() {
        var buffer = LineBuffer()
        #expect(buffer.append(Data("ab\ncd".utf8)) == [Data("ab".utf8)])
        #expect(buffer.append(Data("e\n\nf\n".utf8)) == [Data("cde".utf8), Data("f".utf8)])
    }
}
