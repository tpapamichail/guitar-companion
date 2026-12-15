import wave
from pathlib import Path

import numpy as np
import pytest

from gc_worker.stem_mix import mix_wavs


def write(path: Path, samples: np.ndarray, rate: int = 44100) -> None:
    pcm = np.round(np.clip(samples, -1, 1) * 32767).astype("<i2")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(samples.shape[1])
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm.tobytes())


def read(path: Path):
    with wave.open(str(path)) as w:
        data = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2")
        return data.reshape(-1, w.getnchannels()).astype(np.float64) / 32767, w.getframerate()


def test_mix_sums_sources_sample_by_sample(tmp_path):
    a = np.array([[0.1, -0.2], [0.3, 0.0], [-0.1, 0.25]])
    b = np.array([[0.2, 0.1], [-0.1, 0.4], [0.05, 0.05]])
    write(tmp_path / "a.wav", a)
    write(tmp_path / "b.wav", b)
    mix_wavs([tmp_path / "a.wav", tmp_path / "b.wav"], tmp_path / "mix.wav")
    mixed, rate = read(tmp_path / "mix.wav")
    assert rate == 44100
    assert np.allclose(mixed, a + b, atol=2 / 32767)


def test_mix_only_attenuates_when_the_sum_would_clip(tmp_path):
    a = np.array([[0.8, 0.1], [0.2, 0.1]])
    write(tmp_path / "a.wav", a)
    write(tmp_path / "b.wav", a)
    mix_wavs([tmp_path / "a.wav", tmp_path / "b.wav"], tmp_path / "mix.wav")
    mixed, _ = read(tmp_path / "mix.wav")
    assert np.abs(mixed).max() == pytest.approx(1.0, abs=2 / 32767)
    assert np.allclose(mixed, (a + a) / 1.6, atol=2 / 32767)


def test_mix_rejects_mismatched_formats(tmp_path):
    write(tmp_path / "a.wav", np.zeros((4, 2)), rate=44100)
    write(tmp_path / "b.wav", np.zeros((4, 2)), rate=48000)
    with pytest.raises(ValueError):
        mix_wavs([tmp_path / "a.wav", tmp_path / "b.wav"], tmp_path / "mix.wav")
    assert not (tmp_path / "mix.wav").exists()


def write_raw(path: Path, samples: np.ndarray, fmt_tag: int, bits: int, rate: int = 48000,
              extensible: bool = False) -> None:
    """Writes a WAV the stdlib ``wave`` module cannot: float or 24-bit PCM."""
    import struct
    channels = samples.shape[1]
    if fmt_tag == 3:
        data = samples.astype("<f4").tobytes()
    else:
        ints = np.round(samples * (2 ** (bits - 1) - 1)).astype("<i4")
        data = b"".join(int(v).to_bytes(bits // 8, "little", signed=True) for v in ints.reshape(-1))
    block = channels * bits // 8
    if extensible:
        guid = struct.pack("<H", fmt_tag) + b"\x00\x00\x00\x00\x10\x00\x80\x00\x00\xaa\x00\x38\x9b\x71"
        fmt = struct.pack("<HHIIHHHHI", 0xFFFE, channels, rate, rate * block, block, bits,
                          22, bits, 3) + guid
    else:
        fmt = struct.pack("<HHIIHH", fmt_tag, channels, rate, rate * block, block, bits)
    chunks = b"fmt " + struct.pack("<I", len(fmt)) + fmt
    if fmt_tag == 3:
        chunks += b"fact" + struct.pack("<II", 4, samples.shape[0])
    chunks += b"data" + struct.pack("<I", len(data)) + data
    path.write_bytes(b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks)


def read_header(path: Path):
    import struct
    raw = path.read_bytes()
    i = raw.index(b"fmt ") + 8
    tag, channels, rate = struct.unpack("<HHI", raw[i:i + 8])
    bits = struct.unpack("<H", raw[i + 14:i + 16])[0]
    if tag == 0xFFFE:
        tag = struct.unpack("<H", raw[i + 24:i + 26])[0]
    return tag, channels, rate, bits, raw[raw.index(b"data") + 8:]


@pytest.mark.parametrize("extensible", [False, True])
def test_mix_float32_stems_stays_float32(tmp_path, extensible):
    a = np.array([[0.1, -0.2], [0.3, 0.0], [-0.1, 0.25]])
    b = np.array([[0.2, 0.1], [-0.1, 0.4], [0.05, 0.05]])
    write_raw(tmp_path / "a.wav", a, 3, 32, extensible=extensible)
    write_raw(tmp_path / "b.wav", b, 3, 32, extensible=extensible)
    mix_wavs([tmp_path / "a.wav", tmp_path / "b.wav"], tmp_path / "mix.wav")
    tag, channels, rate, bits, data = read_header(tmp_path / "mix.wav")
    assert (tag, channels, rate, bits) == (3, 2, 48000, 32)
    assert np.allclose(np.frombuffer(data, "<f4").reshape(-1, 2), a + b, atol=1e-6)


def test_mix_24_bit_stems_stays_24_bit(tmp_path):
    a = np.array([[0.1, -0.2], [0.3, 0.0]])
    write_raw(tmp_path / "a.wav", a, 1, 24)
    write_raw(tmp_path / "b.wav", a, 1, 24)
    mix_wavs([tmp_path / "a.wav", tmp_path / "b.wav"], tmp_path / "mix.wav")
    tag, channels, rate, bits, data = read_header(tmp_path / "mix.wav")
    assert (tag, channels, rate, bits) == (1, 2, 48000, 24)
    ints = [int.from_bytes(data[i:i + 3], "little", signed=True) for i in range(0, len(data), 3)]
    assert np.allclose(np.array(ints).reshape(-1, 2) / (2 ** 23 - 1), a + a, atol=2 / 2 ** 23)
