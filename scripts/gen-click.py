#!/usr/bin/env python3
"""The Wii app's button click: real key hits cut from the owner's creamy-keyboard recording.

Usage: gen-click.py --cut <recording.wav>   cuts the three hits into assets/sounds/click{,2,3}.wav
       gen-click.py --pcm <data_dir>        writes the Wii's click.pcm, click2.pcm and click3.pcm from them
       gen-click.py <out_dir>               writes click.wav (one press) and click-hold.wav (a held arrow)
click.wav is the press sound (the owner's pick); click2/click3 are two other hits that held repeats mix in.
Stdlib only. The asserts check the lengths and levels.
"""
import os
import random
import struct
import sys
import wave

RATE = 48000
PEAK = 0.7                      # fixed level, about -3 dBFS (approved in round 6)
HITS_MS = (1650, 490, 1120)     # peaks in the recording: the chosen click first, then two neighbours
PRE, LENGTH = 24, 48 * 40       # from 0.5 ms before the peak, 40 ms long (each ends before the next key)
FADE_OUT = 48 * 4               # 4 ms, so the cut never pops
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
NAMES = ("click", "click2", "click3")


def read_mono(path):
    w = wave.open(path)
    assert w.getframerate() == RATE, "expects 48 kHz"
    raw, width, ch = w.readframes(w.getnframes()), w.getsampwidth(), w.getnchannels()
    v = struct.unpack("<%d%s" % (len(raw) // width, {2: "h", 4: "i"}[width]), raw)
    full = float(2 ** (8 * width - 1))
    return [sum(v[i:i + ch]) / ch / full for i in range(0, len(v), ch)]


def write_wav(path, samples):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", round(max(-1, min(1, x)) * 32767)) for x in samples))


def write_pcm(path, samples):
    """What libgui's OGC driver plays: 16-bit big-endian stereo at 48 kHz, padded to 32 bytes for ASND."""
    data = b"".join(struct.pack(">hh", v, v) for v in (round(max(-1, min(1, x)) * 32767) for x in samples))
    with open(path, "wb") as f:
        f.write(data + b"\0" * (-len(data) % 32))


def cut(recording):
    x = read_mono(recording)
    for name, ms in zip(NAMES, HITS_MS):
        around = range(int((ms - 10) * RATE / 1000), int((ms + 10) * RATE / 1000))
        peak_at = max(around, key=lambda k: abs(x[k]))
        seg = x[peak_at - PRE:peak_at - PRE + LENGTH]
        for i in range(LENGTH - FADE_OUT, LENGTH):
            seg[i] *= (LENGTH - 1 - i) / FADE_OUT
        p = max(abs(v) for v in seg)
        write_wav(os.path.join(ROOT, "assets", "sounds", name + ".wav"), [v / p * PEAK for v in seg])


def hits():
    return [read_mono(os.path.join(ROOT, "assets", "sounds", n + ".wav")) for n in NAMES]


def hold(clicks, seconds=1.6):
    """A held arrow as the app plays it: one press, ~1/3 s pause, then 15 clicks/s, each a random hit 0-10% quieter."""
    rng = random.Random(7)
    starts, t = [0.0], 1 / 3
    while t < seconds:
        starts.append(t)
        t += 1 / 15
    buf = [0.0] * (int(RATE * seconds) + LENGTH)
    for k, start in enumerate(starts):
        c, vol = (clicks[0], 1.0) if k == 0 else (rng.choice(clicks), rng.uniform(0.9, 1.0))
        o = int(start * RATE)
        for i, v in enumerate(c):
            buf[o + i] += v * vol
    return buf


if __name__ == "__main__":
    if sys.argv[1:2] == ["--cut"]:
        cut(sys.argv[2])
    clicks = hits()
    for c in clicks:
        assert len(c) == LENGTH, "each hit is 40 ms"
        assert abs(max(abs(v) for v in c) - PEAK) < 0.01, "each hit peaks at the fixed level"
    if sys.argv[1:2] == ["--pcm"]:
        for name, c in zip(NAMES, clicks):
            write_pcm(os.path.join(sys.argv[2], name + ".pcm"), c)
    elif sys.argv[1:2] != ["--cut"]:
        write_wav(os.path.join(sys.argv[1], "click.wav"), clicks[0])
        write_wav(os.path.join(sys.argv[1], "click-hold.wav"), hold(clicks))
    print("hits: " + ", ".join(f"{n} ({ms} ms in the recording)" for n, ms in zip(NAMES, HITS_MS)))
