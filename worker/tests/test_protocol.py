import json

import pytest

from gc_worker.protocol import ProtocolError, decode_request, encode_event


def test_decode_valid_separate_request():
    line = json.dumps({
        "type": "separate", "id": "job-1", "input": "/tmp/a.wav",
        "output_dir": "/tmp/out", "model": "zfturbo-vocals-v1",
    })
    req = decode_request(line)
    assert req["type"] == "separate"
    assert req["id"] == "job-1"
    assert req["model"] == "zfturbo-vocals-v1"


def test_decode_rejects_invalid_json():
    with pytest.raises(ProtocolError, match="invalid JSON"):
        decode_request("{not json")


def test_decode_rejects_unknown_type():
    with pytest.raises(ProtocolError, match="unknown request type"):
        decode_request(json.dumps({"type": "rm -rf", "id": "x"}))


def test_decode_requires_id():
    with pytest.raises(ProtocolError, match="id"):
        decode_request(json.dumps({"type": "hello"}))


def test_decode_separate_requires_absolute_paths():
    line = json.dumps({"type": "separate", "id": "1", "input": "relative.wav",
                       "output_dir": "/tmp/out", "model": "m"})
    with pytest.raises(ProtocolError, match="absolute"):
        decode_request(line)


def test_decode_separate_requires_fields():
    line = json.dumps({"type": "separate", "id": "1", "input": "/a.wav"})
    with pytest.raises(ProtocolError, match="output_dir"):
        decode_request(line)


def test_encode_event_is_single_line_json():
    out = encode_event({"type": "progress", "id": "1", "fraction": 0.5, "msg": "a\nb"})
    assert out.endswith("\n")
    assert out.count("\n") == 1
    assert json.loads(out)["fraction"] == 0.5
