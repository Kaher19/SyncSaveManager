#!/usr/bin/env python3
"""Synthesizes the Wii app's button click: a soft, low "thock" like a lubed mechanical key.

Original sound, made from sines and filtered noise (no samples, no libgui or Nintendo sounds).
Usage: gen-click.py <out_dir>          writes click.wav (one press) and click-hold.wav (a held arrow).
       gen-click.py --pcm <data_dir>    writes the Wii's click.pcm plus click_lo.pcm / click_hi.pcm
                                        (pitch -3% / +3%, for held repeats).
Stdlib only. The asserts at the end check the spec's limits.
"""
import math
import random
import struct
import sys
import wave

RATE = 48000
LENGTH_S = 0.038   # dry click; the echo adds ECHO_DELAY_S
PEAK = 0.7         # fixed level, about -3 dBFS (round 6: "a bit higher" than 0.5)

# Tone parameters. Approved by the user on 2026-12-08 (round 6); change only with a new listening review.
# Round 2 (user: "deeper and softer, nearer to a keyboard click"): a faint switch tick, then the
# bottom-out thud a few ms later, like a real key.
TICK_GAIN, TICK_DECAY_S = 0.12, 0.0015   # switch actuation: tiny, dull
THOCK_DELAY_S = 0.004                    # keycap hits bottom this long after the tick
BODY_HZ = (260.0, 185.0)   # main "thock", gliding down as the key bottoms out
BODY_DECAY_S = 0.011
MID_HZ = 620.0             # plate / case resonance
MID_GAIN, MID_DECAY_S = 0.22, 0.0035
NOISE_GAIN, NOISE_DECAY_S = 0.14, 0.002
NOISE_LOWPASS_HZ = 1400.0  # soft transient, no sharp high click
ATTACK_S = 0.0018          # spec: under 2 ms
# Round 5 (user: "round 2 as the base, and an echo rather than a reverb, even if it runs a few ms longer"):
# round 2's tone plus one darker copy of itself, close behind.
ECHO_DELAY_S = 0.028       # far enough to hear as an echo, short enough to stay one "click"
ECHO_GAIN = 0.35
ECHO_LOWPASS_HZ = 900.0    # the echo is duller than the click, as a wall would return it


def click(pitch=1.0, volume=1.0, seed=1):
    rng = random.Random(seed)
    n = int(RATE * LENGTH_S)
    a = math.exp(-2 * math.pi * NOISE_LOWPASS_HZ / RATE)  # one-pole low-pass
    lp = 0.0
    phase_body = phase_mid = 0.0
    out = []
    for i in range(n):
        t0 = i / RATE
        lp = (1 - a) * rng.uniform(-1, 1) + a * lp
        s = TICK_GAIN * 4 * lp * math.exp(-t0 / TICK_DECAY_S) * min(1.0, t0 / 0.0003)
        t = t0 - THOCK_DELAY_S
        if t >= 0:
            glide = BODY_HZ[1] + (BODY_HZ[0] - BODY_HZ[1]) * math.exp(-t / 0.006)
            phase_body += 2 * math.pi * glide * pitch / RATE
            phase_mid += 2 * math.pi * MID_HZ * pitch / RATE
            s += min(1.0, t / ATTACK_S) * (
                math.sin(phase_body) * math.exp(-t / BODY_DECAY_S)
                + MID_GAIN * math.sin(phase_mid) * math.exp(-t / MID_DECAY_S)
                + NOISE_GAIN * 4 * lp * math.exp(-t / NOISE_DECAY_S))
        s *= min(1.0, (n - 1 - i) / (0.004 * RATE))  # 4 ms fade-out, no tail pop
        out.append(s)
    out = echo(out)
    peak = max(abs(x) for x in out)
    return [x / peak * PEAK * volume for x in out]


def echo(dry):
    """One delayed, low-passed copy of the click."""
    d = int(ECHO_DELAY_S * RATE)
    a = math.exp(-2 * math.pi * ECHO_LOWPASS_HZ / RATE)
    out = dry + [0.0] * d
    lp = 0.0
    for i, x in enumerate(dry):
        lp = (1 - a) * x + a * lp
        out[i + d] += ECHO_GAIN * lp
    return out


def hold(seconds=1.6):
    """A held arrow: one press, ~1/3 s pause, then 15 clicks/s with +-3% pitch, +-10% volume."""
    rng = random.Random(7)
    buf = [0.0] * int(RATE * (seconds + ECHO_DELAY_S))
    starts = [0.0]
    t = 1 / 3
    while t < seconds - LENGTH_S:
        starts.append(t)
        t += 1 / 15
    for k, start in enumerate(starts):
        pitch = 1 if k == 0 else 1 + rng.uniform(-0.03, 0.03)
        vol = 1 if k == 0 else 1 + rng.uniform(-0.10, 0.10)
        c = click(pitch, vol, seed=k + 1)
        o = int(start * RATE)
        for i, x in enumerate(c):
            buf[o + i] += x
    return buf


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


def band_energy(samples, lo, hi):
    """Share of energy between lo and hi Hz (naive DFT; the click is short)."""
    n = len(samples)
    total = band = 0.0
    for k in range(1, n // 2):
        re = sum(x * math.cos(2 * math.pi * k * i / n) for i, x in enumerate(samples))
        im = sum(x * math.sin(2 * math.pi * k * i / n) for i, x in enumerate(samples))
        e = re * re + im * im
        total += e
        if lo <= k * RATE / n <= hi:
            band += e
    return band / total


if __name__ == "__main__":
    if sys.argv[1:2] == ["--pcm"]:
        for name, pitch in (("click", 1.0), ("click_lo", 0.97), ("click_hi", 1.03)):
            write_pcm(f"{sys.argv[2]}/{name}.pcm", click(pitch))
        sys.exit(0)
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    c = click()
    write_wav(f"{out}/click.wav", c)
    write_wav(f"{out}/click-hold.wav", hold())

    assert LENGTH_S < 1 / 15, "the dry click must end before the next held repeat"
    assert ATTACK_S < 0.002, "thud attack must be under 2 ms"
    share = band_energy(c, 150, 1500)
    assert share > 0.8, f"most energy must sit in 150-1500 Hz (no sharp highs), got {share:.2f}"
    print(f"click: {LENGTH_S * 1000:.0f} ms + echo at {ECHO_DELAY_S * 1000:.0f} ms = {len(c) / RATE * 1000:.0f} ms, thud attack {ATTACK_S * 1000:.1f} ms, {share:.0%} energy in 150-1500 Hz")
