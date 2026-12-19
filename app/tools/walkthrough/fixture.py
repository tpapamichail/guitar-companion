"""Synthetic practice song for the debug walkthrough: 120 BPM in 4/4, the
chords C G Am F (one bar each), a drum click, bass, guitar strums and a sung
melody. Standard library only. Also imported by stub_worker.py, which returns
the parts as stems.

    python3 fixture.py <out.wav> [seconds]
"""
import math
import struct
import sys
import wave

RATE = 44100
BPM = 120.0
BEAT = 60.0 / BPM
# Root (MIDI) and triad of each bar: C, G, Am, F.
CHORDS = [(48, (60, 64, 67)), (43, (55, 59, 62)), (45, (57, 60, 64)), (41, (53, 57, 60))]
MELODY = [72, 74, 76, 79, 76, 74, 72, 71]


def hz(midi):
    return 440.0 * 2 ** ((midi - 69) / 12)


def chord_at(t):
    return CHORDS[int(t / (4 * BEAT)) % len(CHORDS)]


def stem_sample(stem, t):
    beat_t = t % BEAT
    root, triad = chord_at(t)
    if stem == "drums":
        if beat_t < 0.03:
            return 0.5 * math.sin(2 * math.pi * 1800 * t) * (1 - beat_t / 0.03)
        if beat_t < 0.12:
            return 0.4 * math.sin(2 * math.pi * 60 * t) * math.exp(-30 * beat_t)
        return 0.0
    if stem == "bass":
        return 0.25 * math.sin(2 * math.pi * hz(root) * t) * math.exp(-1.5 * beat_t)
    if stem == "guitar":
        env = math.exp(-3.0 * beat_t)
        return env * sum(0.08 * math.sin(2 * math.pi * hz(n) * t) for n in triad)
    if stem == "vocals":
        note = MELODY[int(t / BEAT) % len(MELODY)]
        vibrato = 1 + 0.004 * math.sin(2 * math.pi * 5 * t)
        return 0.18 * math.sin(2 * math.pi * hz(note) * vibrato * t) * (0.6 + 0.4 * math.sin(math.pi * beat_t / BEAT))
    if stem == "piano":
        return 0.05 * math.sin(2 * math.pi * hz(triad[0] + 12) * t) * math.exp(-2 * beat_t)
    return 0.0  # other


def render(stems, seconds):
    frames = int(seconds * RATE)
    return [max(-1.0, min(1.0, sum(stem_sample(s, i / RATE) for s in stems))) for i in range(frames)]


def write(path, samples):
    with wave.open(path, "wb") as out:
        out.setnchannels(2)
        out.setsampwidth(2)
        out.setframerate(RATE)
        data = bytearray()
        for x in samples:
            v = int(x * 32767)
            data += struct.pack("<hh", v, v)
        out.writeframes(bytes(data))


MIX = ("drums", "bass", "guitar", "vocals", "piano")

if __name__ == "__main__":
    seconds = float(sys.argv[2]) if len(sys.argv) > 2 else 20.0
    write(sys.argv[1], render(MIX, seconds))
