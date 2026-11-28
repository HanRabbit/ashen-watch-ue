#!/usr/bin/env python3
"""Bake the AshWatch atmosphere audio and star texture without network access.

Outputs are deterministic PCM WAV files plus one equirectangular RGBA star map.
The importer consumes this folder via UnrealEditor-Cmd -run=pythonscript.
"""
from __future__ import annotations

import argparse
import json
import math
import random
import struct
import wave
import zlib
from array import array
from pathlib import Path

SR = 44100
TAU = math.tau

LOOPS = {
    "wind": ("AMB_Wind", 16.0),
    "fire": ("AMB_Fire", 10.0),
    "chapel": ("AMB_Chapel", 16.0),
    "tension": ("AMB_Tension", 10.0),
    "grey": ("AMB_GreyDrone", 8.0),
    "wraith": ("AMB_WraithScrape", 6.0),
}

CUES = {
    "pickup": "SFX_Pickup",
    "deny": "SFX_Deny",
    "repair": "SFX_Repair",
    "door": "SFX_Door",
    "gate": "SFX_Gate",
    "bolt": "SFX_Bolt",
    "pour": "SFX_Pour",
    "light": "SFX_Light",
    "snuff": "SFX_Snuff",
    "eat": "SFX_Eat",
    "chest": "SFX_Chest",
    "duskWarn": "SFX_DuskWarn",
    "ring": "SFX_Ring",
    "bell": "SFX_Bell",
    "greyAlert": "SFX_GreyAlert",
    "greyWindup": "SFX_GreyWindup",
    "greyStrike": "SFX_GreyStrike",
    "wraithAlert": "SFX_WraithAlert",
    "wraithWindup": "SFX_WraithWindup",
    "wraithStrike": "SFX_WraithStrike",
    "recoil": "SFX_Recoil",
    "bang": "SFX_Bang",
    "doorBurst": "SFX_DoorBurst",
    "hurt": "SFX_Hurt",
    "wind-chain-rattle": "SFX_WindChain_Rattle",
    "wind-chain-gust": "SFX_WindChain_Gust",
    "wind-chain-hook": "SFX_WindChain_Hook",
    "footstep-stone-1": "SFX_Footstep_Stone_01",
    "footstep-stone-2": "SFX_Footstep_Stone_02",
    "footstep-stone-3": "SFX_Footstep_Stone_03",
    "footstep-wood-1": "SFX_Footstep_Wood_01",
    "footstep-wood-2": "SFX_Footstep_Wood_02",
    "footstep-wood-3": "SFX_Footstep_Wood_03",
    "footstep-mud-1": "SFX_Footstep_Mud_01",
    "footstep-mud-2": "SFX_Footstep_Mud_02",
    "footstep-mud-3": "SFX_Footstep_Mud_03",
}


def zeros(duration: float) -> list[float]:
    return [0.0] * max(1, int(duration * SR))


def noise(duration: float, seed: int) -> list[float]:
    rng = random.Random(seed)
    return [rng.uniform(-1.0, 1.0) for _ in range(max(1, int(duration * SR)))]


def one_pole_lowpass(src: list[float], cutoff: float) -> list[float]:
    a = 1.0 - math.exp(-TAU * cutoff / SR)
    out = [0.0] * len(src)
    state = 0.0
    for i, x in enumerate(src):
        state += a * (x - state)
        out[i] = state
    return out


def circular_lowpass(src: list[float], cutoff: float) -> list[float]:
    a = 1.0 - math.exp(-TAU * cutoff / SR)
    n = len(src)
    state = 0.0
    for _ in range(2):
        out = [0.0] * n
        for i in range(n):
            state += a * (src[i] - state)
            out[i] = state
        src = out
    return src


def highpass(src: list[float], cutoff: float) -> list[float]:
    lp = one_pole_lowpass(src, cutoff)
    return [x - y for x, y in zip(src, lp)]


def bandpass_biquad(src: list[float], center: float, q: float) -> list[float]:
    w0 = TAU * center / SR
    alpha = math.sin(w0) / (2.0 * max(0.05, q))
    b0, b2 = alpha, -alpha
    a0, a1, a2 = 1.0 + alpha, -2.0 * math.cos(w0), 1.0 - alpha
    b0, b2, a1, a2 = b0 / a0, b2 / a0, a1 / a0, a2 / a0
    out = [0.0] * len(src)
    x1 = x2 = y1 = y2 = 0.0
    for i, x0 in enumerate(src):
        y0 = b0 * x0 + b2 * x2 - a1 * y1 - a2 * y2
        out[i] = y0
        x2, x1 = x1, x0
        y2, y1 = y1, y0
    return out


def add_at(dst: list[float], src: list[float], start: float) -> None:
    i0 = int(start * SR)
    if i0 >= len(dst):
        return
    count = min(len(src), len(dst) - i0)
    for i in range(count):
        dst[i0 + i] += src[i]


def tone(duration: float, frequency: float, amp: float, kind: str = "sine",
         slide_to: float | None = None, attack: float = 0.004, decay: float = 0.16) -> list[float]:
    n = max(1, int(duration * SR))
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / SR
        f = frequency if slide_to is None else frequency * math.pow(slide_to / frequency, t / duration)
        phase += TAU * f / SR
        wave = math.sin(phase)
        if kind == "triangle":
            wave = 2.0 / math.pi * math.asin(math.sin(phase))
        elif kind == "square":
            wave = 1.0 if math.sin(phase) >= 0.0 else -1.0
        elif kind == "saw":
            frac = (phase / TAU) % 1.0
            wave = 2.0 * frac - 1.0
        env = (1.0 - math.exp(-t / max(1e-5, attack))) * math.exp(-t / max(1e-5, decay))
        out[i] = wave * env * amp
    return out


def noise_hit(duration: float, seed: int, center: float, q: float, amp: float,
              attack: float = 0.004, decay: float | None = None) -> list[float]:
    src = noise(duration, seed)
    src = bandpass_biquad(src, center, q)
    decay = decay or duration * 0.38
    n = len(src)
    peak = max(1e-9, max(abs(x) for x in src))
    for i in range(n):
        t = i / SR
        env = (1.0 - math.exp(-t / max(1e-5, attack))) * math.exp(-t / decay)
        src[i] = src[i] / peak * amp * env
    return src


def metal_click(duration: float, base: float, amp: float, seed: int) -> list[float]:
    out = noise_hit(min(0.08, duration), seed, 1900.0, 1.8, amp * 0.75, attack=0.0015, decay=0.018)
    for k, mode_amp, decay in ((1.0, 0.55, 0.16), (2.01, 0.24, 0.10), (2.74, 0.13, 0.075), (4.32, 0.07, 0.045)):
        add_at(out, tone(duration, base * k, amp * mode_amp, attack=0.0015, decay=decay), 0.0)
    return out[: int(duration * SR)]


def save_wav(path: Path, channels: list[list[float]], normalize_peak: float = 0.84) -> None:
    if not channels:
        raise ValueError("no channels")
    n = min(len(c) for c in channels)
    peak = max(1e-12, max(abs(sample) for c in channels for sample in c[:n]))
    scale = normalize_peak / peak
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as f:
        f.setnchannels(len(channels))
        f.setsampwidth(2)
        f.setframerate(SR)
        frames = bytearray()
        for i in range(n):
            for c in channels:
                v = max(-1.0, min(1.0, c[i] * scale))
                frames += struct.pack("<h", int(round(v * 32767.0)))
        f.writeframes(frames)
    print(f"WAV {path.name} {n / SR:.2f}s x{len(channels)}")


def fade_edges(x: list[float], seconds: float = 0.012) -> None:
    n = min(len(x), max(1, int(seconds * SR)))
    for i in range(n):
        f = i / n
        x[i] *= f
        x[-1 - i] *= f


def loop_wind(duration: float) -> list[list[float]]:
    channels = []
    for ch, seed in enumerate((1101, 4409)):
        src = noise(duration, seed)
        body = circular_lowpass(src, 360.0 + 75.0 * ch)
        gust = circular_lowpass(noise(duration, seed + 17), 780.0)
        out = [0.0] * len(src)
        for i in range(len(out)):
            t = i / SR
            slow = 0.52 + 0.22 * math.sin(TAU * 2.0 * t / duration + 0.7 * ch) + 0.10 * math.sin(TAU * 5.0 * t / duration + 2.1)
            high = 0.18 + 0.13 * math.sin(TAU * 7.0 * t / duration + 1.3 * ch)
            whistle = 0.025 * math.sin(TAU * 311.0 * t + 0.4 * math.sin(TAU * 3.0 * t / duration))
            out[i] = body[i] * slow + gust[i] * high + whistle
        channels.append(out)
    return channels


def loop_fire(duration: float) -> list[list[float]]:
    channels = []
    for ch, seed in enumerate((2203, 7717)):
        n = int(duration * SR)
        rumble = circular_lowpass(noise(duration, seed), 150.0)
        air = circular_lowpass(noise(duration, seed + 2), 1250.0)
        out = [rumble[i] * 0.26 + air[i] * 0.045 for i in range(n)]
        rng = random.Random(seed + 31)
        for _ in range(72):
            start = rng.random() * duration
            dur = rng.uniform(0.025, 0.11)
            click = noise_hit(dur, rng.randrange(1 << 30), rng.uniform(950, 3200), rng.uniform(1.2, 4.2), rng.uniform(0.025, 0.09), decay=dur * 0.22)
            i0 = int(start * SR)
            for i, v in enumerate(click):
                out[(i0 + i) % n] += v
        for i in range(n):
            t = i / SR
            out[i] += 0.035 * math.sin(TAU * 55.0 * t) * (0.55 + 0.25 * math.sin(TAU * 3.0 * t / duration))
        channels.append(out)
    return channels


def loop_chapel(duration: float) -> list[float]:
    n = int(duration * SR)
    room = circular_lowpass(noise(duration, 9081), 220.0)
    air = circular_lowpass(noise(duration, 9082), 900.0)
    out = [room[i] * 0.18 + air[i] * 0.025 for i in range(n)]
    rng = random.Random(9083)
    for _ in range(11):
        start = rng.random() * duration
        base = rng.choice((146.8, 196.0, 220.0, 293.7))
        source = tone(rng.uniform(1.3, 3.1), base, rng.uniform(0.012, 0.034), attack=0.01, decay=1.1)
        i0 = int(start * SR)
        for i, v in enumerate(source):
            out[(i0 + i) % n] += v
    return out


def loop_tension(duration: float) -> list[float]:
    n = int(duration * SR)
    bass = circular_lowpass(noise(duration, 4001), 90.0)
    out = [bass[i] * 0.08 for i in range(n)]
    for i in range(n):
        t = i / SR
        out[i] += 0.09 * math.sin(TAU * 55.0 * t + 0.3 * math.sin(TAU * 2.0 * t / duration))
        out[i] += 0.035 * math.sin(TAU * 82.5 * t + 1.1)
        out[i] *= 0.88 + 0.12 * math.sin(TAU * 1.0 * t / duration)
    return out


def loop_grey(duration: float) -> list[float]:
    n = int(duration * SR)
    body = circular_lowpass(noise(duration, 5001), 75.0)
    out = [body[i] * 0.10 for i in range(n)]
    for i in range(n):
        t = i / SR
        out[i] += 0.12 * math.sin(TAU * 43.0 * t) + 0.06 * math.sin(TAU * 57.0 * t + 0.4)
        out[i] *= 0.72 + 0.28 * math.sin(TAU * 1.0 * t / duration)
    return out


def loop_wraith(duration: float) -> list[float]:
    n = int(duration * SR)
    src = noise(duration, 6001)
    scrape = circular_lowpass(src, 3600.0)
    body = circular_lowpass(noise(duration, 6002), 700.0)
    out = [0.0] * n
    for i2 in range(n):
        t = i2 / SR
        mod = 0.35 + 0.65 * (0.5 + 0.5 * math.sin(TAU * 7.0 * t))
        out[i2] = (scrape[i2] * 0.16 + body[i2] * 0.025) * mod
    return out


def cue_pickup() -> list[float]:
    out = zeros(0.40)
    add_at(out, tone(0.25, 523.25, 0.24, "triangle", decay=0.11), 0.0)
    add_at(out, tone(0.30, 783.99, 0.20, "triangle", decay=0.13), 0.07)
    return out


def cue_deny() -> list[float]:
    out = zeros(0.20)
    add_at(out, tone(0.16, 150.0, 0.16, "square", decay=0.08), 0.0)
    return out


def cue_repair() -> list[float]:
    out = zeros(0.62)
    for i in range(3):
        add_at(out, metal_click(0.20, 315.0 + i * 32.0, 0.24, 700 + i), i * 0.17)
        add_at(out, noise_hit(0.08, 900 + i, 2100.0, 3.0, 0.15, decay=0.025), i * 0.17)
    return out


def cue_door() -> list[float]:
    out = zeros(0.62)
    src = noise_hit(0.48, 110, 270.0, 2.5, 0.23, attack=0.06, decay=0.24)
    add_at(out, src, 0.0)
    add_at(out, noise_hit(0.09, 111, 220.0, 1.2, 0.30, decay=0.025), 0.41)
    return out


def cue_gate() -> list[float]:
    out = zeros(0.90)
    add_at(out, noise_hit(0.68, 210, 1450.0, 4.5, 0.20, attack=0.05, decay=0.32), 0.0)
    add_at(out, tone(0.55, 700.0, 0.055, "saw", slide_to=1120.0, decay=0.45), 0.03)
    add_at(out, metal_click(0.25, 880.0, 0.30, 211), 0.58)
    return out


def cue_bolt() -> list[float]:
    out = zeros(0.42)
    add_at(out, noise_hit(0.22, 301, 1750.0, 4.0, 0.20, decay=0.05), 0.0)
    add_at(out, tone(0.18, 240.0, 0.18, "square", decay=0.05), 0.16)
    add_at(out, noise_hit(0.10, 302, 450.0, 1.2, 0.28, decay=0.035), 0.16)
    return out


def cue_pour() -> list[float]:
    out = zeros(0.90)
    src = noise(0.75, 401)
    src = bandpass_biquad(src, 980.0, 2.2)
    for i in range(len(src)):
        t = i / SR
        src[i] *= min(1.0, t / 0.12) * max(0.0, 1.0 - t / 0.75) * (0.75 + 0.25 * math.sin(TAU * 9.0 * t))
    add_at(out, src, 0.0)
    return out


def cue_light() -> list[float]:
    out = zeros(0.42)
    add_at(out, noise_hit(0.28, 501, 3600.0, 1.0, 0.16, attack=0.008, decay=0.09), 0.0)
    add_at(out, tone(0.18, 900.0, 0.07, decay=0.06), 0.05)
    return out


def cue_snuff() -> list[float]:
    out = zeros(0.36)
    add_at(out, noise_hit(0.32, 601, 1000.0, 0.9, 0.18, attack=0.02, decay=0.11), 0.0)
    return out


def cue_eat() -> list[float]:
    out = zeros(0.42)
    add_at(out, noise_hit(0.12, 701, 650.0, 1.1, 0.18, decay=0.045), 0.0)
    add_at(out, noise_hit(0.12, 702, 560.0, 1.1, 0.16, decay=0.045), 0.22)
    return out


def cue_chest() -> list[float]:
    out = zeros(1.85)
    add_at(out, noise_hit(0.58, 801, 430.0, 4.0, 0.26, attack=0.03, decay=0.24), 0.0)
    add_at(out, tone(1.35, 196.0, 0.18, "triangle", decay=0.75), 0.42)
    add_at(out, tone(1.50, 293.66, 0.14, decay=0.72), 0.46)
    add_at(out, noise_hit(0.14, 802, 320.0, 1.2, 0.30, decay=0.06), 0.42)
    return out


def cue_dusk_warn() -> list[float]:
    out = zeros(1.70)
    add_at(out, tone(0.62, 329.63, 0.14, decay=0.38), 0.0)
    add_at(out, tone(0.90, 261.63, 0.14, decay=0.50), 0.40)
    return out


def cue_ring() -> list[float]:
    out = zeros(2.10)
    add_at(out, noise_hit(0.08, 901, 2400.0, 1.0, 0.15, decay=0.02), 0.0)
    add_at(out, tone(1.60, 410.0, 0.18, "triangle", decay=0.75), 0.0)
    add_at(out, tone(1.20, 1105.0, 0.08, decay=0.48), 0.01)
    return out


def cue_bell() -> list[float]:
    out = zeros(5.8)
    for i in range(3):
        for mode, amp, decay in ((0.5, 0.16, 2.0), (1.0, 0.25, 1.8), (2.01, 0.12, 1.3), (2.74, 0.08, 1.0), (4.16, 0.04, 0.6)):
            add_at(out, tone(5.0, 220.0 * mode, amp, decay=decay), i * 1.25)
    return out


def cue_grey_alert() -> list[float]:
    out = zeros(0.50)
    add_at(out, noise_hit(0.38, 1001, 520.0, 3.2, 0.34, attack=0.08, decay=0.18), 0.0)
    return out


def cue_grey_windup() -> list[float]:
    out = zeros(1.0)
    add_at(out, noise_hit(0.88, 1002, 310.0, 4.0, 0.30, attack=0.45, decay=0.40), 0.0)
    add_at(out, tone(0.88, 70.0, 0.13, "saw", slide_to=140.0, attack=0.35, decay=0.55), 0.0)
    return out


def cue_grey_strike() -> list[float]:
    out = zeros(0.40)
    add_at(out, noise_hit(0.26, 1003, 720.0, 1.2, 0.42, decay=0.08), 0.0)
    add_at(out, tone(0.25, 75.0, 0.26, decay=0.10), 0.0)
    return out


def cue_wraith_alert() -> list[float]:
    out = zeros(0.58)
    for i in range(3):
        add_at(out, noise_hit(0.13, 1100 + i, 3300.0 + 180 * i, 1.1, 0.17, attack=0.003, decay=0.035), i * 0.13)
    return out


def cue_wraith_windup() -> list[float]:
    out = zeros(1.25)
    for i in range(6):
        add_at(out, noise_hit(0.16, 1200 + i, 3900.0 - 260 * i, 5.0, 0.22, decay=0.045), i * 0.17)
    return out


def cue_wraith_strike() -> list[float]:
    out = zeros(0.55)
    add_at(out, noise_hit(0.22, 1300, 2400.0, 1.0, 0.34, decay=0.06), 0.0)
    add_at(out, noise_hit(0.18, 1301, 320.0, 1.0, 0.26, decay=0.05), 0.05)
    return out


def cue_recoil() -> list[float]:
    out = zeros(0.55)
    add_at(out, noise_hit(0.48, 1401, 2400.0, 2.2, 0.22, attack=0.01, decay=0.18), 0.0)
    return out


def cue_bang() -> list[float]:
    out = zeros(0.45)
    add_at(out, noise_hit(0.18, 1501, 190.0, 1.0, 0.68, decay=0.06), 0.0)
    add_at(out, tone(0.28, 62.0, 0.40, decay=0.12), 0.0)
    return out


def cue_door_burst() -> list[float]:
    out = zeros(0.95)
    add_at(out, noise_hit(0.55, 1601, 700.0, 1.0, 0.62, decay=0.18), 0.0)
    add_at(out, tone(0.48, 48.0, 0.52, decay=0.16), 0.0)
    return out


def cue_hurt() -> list[float]:
    out = zeros(0.50)
    add_at(out, tone(0.32, 190.0, 0.22, "saw", slide_to=70.0, decay=0.16), 0.0)
    add_at(out, noise_hit(0.15, 1701, 850.0, 1.0, 0.28, decay=0.05), 0.0)
    return out


def cue_windchain_rattle() -> list[float]:
    out = zeros(0.78)
    for delay, level in ((0.0, 1.0), (0.23, 0.67)):
        add_at(out, noise_hit(0.10, 1801, 1390.0, 1.4, 0.28 * level, attack=0.002, decay=0.025), delay)
        add_at(out, tone(0.12, 1131.0, 0.15 * level, decay=0.055), delay)
        add_at(out, tone(0.08, 1823.0, 0.08 * level, decay=0.032), delay + 0.005)
        add_at(out, noise_hit(0.08, 1802, 500.0, 1.0, 0.12 * level, attack=0.003, decay=0.02), delay)
    return out


def cue_windchain_gust() -> list[float]:
    out = zeros(1.20)
    src = noise(0.98, 1901)
    src = bandpass_biquad(src, 570.0, 0.8)
    n = len(src)
    for i in range(n):
        t = i / SR
        src[i] *= min(1.0, t / 0.22) * max(0.0, 1.0 - max(0.0, t - 0.72) / 0.26)
    add_at(out, src, 0.0)
    return out


def cue_windchain_hook() -> list[float]:
    out = zeros(0.22)
    add_at(out, noise_hit(0.07, 2001, 1460.0, 1.8, 0.25, attack=0.001, decay=0.012), 0.0)
    add_at(out, metal_click(0.18, 1420.0, 0.18, 2002), 0.0)
    return out


def cue_stone_step(index: int) -> list[float]:
    out = zeros(0.20)
    add_at(out, noise_hit(0.09, 3000 + index, 1450.0 + index * 260.0, 1.35, 0.38, attack=0.0015, decay=0.022), 0.0)
    add_at(out, noise_hit(0.06, 3100 + index, 420.0, 1.0, 0.12, decay=0.018), 0.004)
    return out


def cue_wood_step(index: int) -> list[float]:
    out = zeros(0.24)
    add_at(out, noise_hit(0.11, 3200 + index, 420.0 + index * 70.0, 0.9, 0.32, attack=0.002, decay=0.03), 0.0)
    add_at(out, tone(0.11, 95.0 + index * 12.0, 0.20, decay=0.045), 0.0)
    return out


def cue_mud_step(index: int) -> list[float]:
    out = zeros(0.30)
    wet = noise(0.24, 3300 + index)
    wet = bandpass_biquad(wet, 430.0 + index * 90.0, 0.72)
    n = len(wet)
    peak = max(1e-8, max(abs(x) for x in wet))
    for i in range(n):
        t = i / SR
        env = min(1.0, t / 0.006) * max(0.0, 1.0 - t / 0.24)
        gurgle = 0.72 + 0.28 * math.sin(TAU * (16.0 + index * 2.2) * t + 0.8)
        wet[i] = wet[i] / peak * 0.36 * env * gurgle
    add_at(out, wet, 0.0)
    add_at(out, noise_hit(0.16, 3400 + index, 250.0 + index * 28.0, 1.1, 0.18, attack=0.004, decay=0.055), 0.0)
    add_at(out, noise_hit(0.09, 3500 + index, 2300.0, 1.4, 0.07, attack=0.002, decay=0.018), 0.012)
    return out


def write_png_rgba(path: Path, pixels: bytearray, width: int, height: int) -> None:
    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)
        raw.extend(pixels[y * stride:(y + 1) * stride])

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)
    print(f"PNG {path.name} {width}x{height}")


def smoothstep(a: float, b: float, x: float) -> float:
    if a == b:
        return 1.0 if x >= b else 0.0
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3.0 - 2.0 * t)


def write_glow_png(path: Path, size: int = 128) -> None:
    pixels = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            u = (x + 0.5) / size * 2.0 - 1.0
            v = (y + 0.5) / size * 2.0 - 1.0
            d = min(1.0, math.hypot(u, v))
            alpha = (1.0 - d) ** 2.4
            core = max(0.0, 1.0 - d / 0.22) ** 2.0
            i = (y * size + x) * 4
            pixels[i] = 255
            pixels[i + 1] = 255
            pixels[i + 2] = 255
            pixels[i + 3] = min(255, int(255 * min(1.0, alpha + core * 0.35)))
    write_png_rgba(path, pixels, size, size)


def write_smoke_png(path: Path, size: int = 256) -> None:
    pixels = bytearray(size * size * 4)
    rng = random.Random(77)
    waves = [(1 + rng.random() * 4, 1 + rng.random() * 4, rng.random() * TAU, 0.5 + rng.random() * 0.5) for _ in range(6)]
    for y in range(size):
        for x in range(size):
            u = (x + 0.5) / size * 2.0 - 1.0
            v = (y + 0.5) / size * 2.0 - 1.0
            d = math.hypot(u, v)
            n = 0.0
            for fx, fy, ph, amp in waves:
                n += amp * math.cos(u * fx * 3.0 + ph) * math.cos(v * fy * 3.0 + ph * 1.7)
            n = n / len(waves) * 0.5 + 0.5
            fall = max(0.0, 1.0 - d)
            a = (fall ** 1.8) * (0.45 + 0.55 * n)
            i = (y * size + x) * 4
            shade = 210 + int(45 * n)
            pixels[i] = shade
            pixels[i + 1] = shade
            pixels[i + 2] = shade
            pixels[i + 3] = min(255, int(255 * a))
    write_png_rgba(path, pixels, size, size)


def write_flame_png(path: Path, width: int = 256, height: int = 512) -> None:
    pixels = bytearray(width * height * 4)
    for y in range(height):
        v = 1.0 - (y + 0.5) / height
        for x in range(width):
            u = (x + 0.5) / width
            t = v
            drift = math.sin(t * 8.0 + 0.4) * 0.045 + math.sin(t * 19.0 + 1.7) * 0.018
            xc = u - 0.5 - drift * (1.0 - t)
            width_here = 0.32 * (1.0 - t) + 0.018 * t
            body = 1.0 - smoothstep(width_here * 0.18, width_here, abs(xc))
            vertical = smoothstep(0.0, 0.08, t) * (1.0 - smoothstep(0.74, 1.0, t))
            noise = 0.82 + 0.18 * math.sin(t * 21.0 + u * 12.0) * math.sin(t * 7.0 + 0.7)
            alpha = max(0.0, body * vertical * noise)
            core = max(0.0, 1.0 - abs(xc) / max(1e-4, width_here * 0.38)) * (1.0 - smoothstep(0.28, 0.70, t))
            if t < 0.55:
                k = smoothstep(0.0, 1.0, t / 0.55)
                col = (1.0, 0.30 + 0.36 * k, 0.025 + 0.025 * k)
            else:
                k = smoothstep(0.0, 1.0, (t - 0.55) / 0.45)
                col = (1.0, 0.66 + 0.20 * k, 0.05 + 0.13 * k)
            r = min(255, int(255 * min(1.0, col[0] + core * 0.22)))
            g = min(255, int(255 * min(1.0, col[1] + core * 0.35)))
            b = min(255, int(255 * min(1.0, col[2] + core * 0.32)))
            i = (y * width + x) * 4
            pixels[i] = r
            pixels[i + 1] = g
            pixels[i + 2] = b
            pixels[i + 3] = min(255, int(255 * min(1.0, alpha)))
    write_png_rgba(path, pixels, width, height)


def write_star_png(path: Path, width: int = 2048, height: int = 1024) -> None:
    rng = random.Random(0xA57E)
    pixels = bytearray(width * height * 4)

    def blend(x: int, y: int, r: float, g: float, b: float, a: float) -> None:
        if x < 0 or x >= width or y < 0 or y >= height or a <= 0.0:
            return
        i = (y * width + x) * 4
        inv = 1.0 - min(1.0, a)
        pixels[i] = min(255, int(pixels[i] * inv + r))
        pixels[i + 1] = min(255, int(pixels[i + 1] * inv + g))
        pixels[i + 2] = min(255, int(pixels[i + 2] * inv + b))
        pixels[i + 3] = min(255, int(pixels[i + 3] + 255 * a))

    # A very restrained Milky-Way band; the material's scalar still decides visibility.
    for _ in range(18000):
        x = rng.randrange(width)
        band = height * (0.53 + 0.08 * math.sin(TAU * x / width))
        y = int(rng.gauss(band, height * 0.09))
        if 0 <= y < height:
            blend(x, y, 7, 9, 14, rng.uniform(0.002, 0.008))

    for _ in range(3600):
        x = rng.randrange(width)
        y = rng.randrange(height)
        temp = rng.random()
        r = 165 + int(70 * temp)
        g = 180 + int(55 * temp)
        b = 210 + int(40 * temp)
        power = rng.random() ** 3.2
        radius = 0.35 + 1.55 * power
        alpha = 0.12 + 0.88 * power
        span = 2 if radius < 1.0 else 3
        for dy in range(-span, span + 1):
            for dx in range(-span, span + 1):
                d2 = (dx * dx + dy * dy) / max(0.08, radius * radius)
                a = alpha * math.exp(-d2 * 1.8)
                blend(x + dx, y + dy, r, g, b, a)
        if power > 0.78:
            for d in range(-3, 4):
                q = max(0.0, 0.18 - abs(d) * 0.04)
                blend(x + d, y, r, g, b, q)
                blend(x, y + d, r, g, b, q)

    write_png_rgba(path, pixels, width, height)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(Path(__file__).resolve().parent / "generated"))
    args = parser.parse_args()
    root = Path(args.out).resolve()
    audio_dir = root / "Audio"
    texture_dir = root / "Textures"
    audio_dir.mkdir(parents=True, exist_ok=True)
    texture_dir.mkdir(parents=True, exist_ok=True)

    save_wav(audio_dir / "AMB_Wind.wav", loop_wind(LOOPS["wind"][1]), 0.66)
    save_wav(audio_dir / "AMB_Fire.wav", loop_fire(LOOPS["fire"][1]), 0.62)
    save_wav(audio_dir / "AMB_Chapel.wav", [loop_chapel(LOOPS["chapel"][1])], 0.60)
    save_wav(audio_dir / "AMB_Tension.wav", [loop_tension(LOOPS["tension"][1])], 0.55)
    save_wav(audio_dir / "AMB_GreyDrone.wav", [loop_grey(LOOPS["grey"][1])], 0.58)
    save_wav(audio_dir / "AMB_WraithScrape.wav", [loop_wraith(LOOPS["wraith"][1])], 0.58)

    cue_builders = {
        "SFX_Pickup": cue_pickup,
        "SFX_Deny": cue_deny,
        "SFX_Repair": cue_repair,
        "SFX_Door": cue_door,
        "SFX_Gate": cue_gate,
        "SFX_Bolt": cue_bolt,
        "SFX_Pour": cue_pour,
        "SFX_Light": cue_light,
        "SFX_Snuff": cue_snuff,
        "SFX_Eat": cue_eat,
        "SFX_Chest": cue_chest,
        "SFX_DuskWarn": cue_dusk_warn,
        "SFX_Ring": cue_ring,
        "SFX_Bell": cue_bell,
        "SFX_GreyAlert": cue_grey_alert,
        "SFX_GreyWindup": cue_grey_windup,
        "SFX_GreyStrike": cue_grey_strike,
        "SFX_WraithAlert": cue_wraith_alert,
        "SFX_WraithWindup": cue_wraith_windup,
        "SFX_WraithStrike": cue_wraith_strike,
        "SFX_Recoil": cue_recoil,
        "SFX_Bang": cue_bang,
        "SFX_DoorBurst": cue_door_burst,
        "SFX_Hurt": cue_hurt,
        "SFX_WindChain_Rattle": cue_windchain_rattle,
        "SFX_WindChain_Gust": cue_windchain_gust,
        "SFX_WindChain_Hook": cue_windchain_hook,
    }
    for name, builder in cue_builders.items():
        samples = builder()
        fade_edges(samples)
        save_wav(audio_dir / f"{name}.wav", [samples], 0.86)
    for i in range(1, 4):
        stone = cue_stone_step(i)
        wood = cue_wood_step(i)
        fade_edges(stone, 0.002)
        fade_edges(wood, 0.002)
        save_wav(audio_dir / f"SFX_Footstep_Stone_{i:02d}.wav", [stone], 0.82)
        save_wav(audio_dir / f"SFX_Footstep_Wood_{i:02d}.wav", [wood], 0.82)
        mud = cue_mud_step(i)
        fade_edges(mud, 0.002)
        save_wav(audio_dir / f"SFX_Footstep_Mud_{i:02d}.wav", [mud], 0.84)

    write_star_png(texture_dir / "T_AshAtmosphereStars.png")
    write_smoke_png(texture_dir / "T_AshAtmosphereSmoke.png")
    write_glow_png(texture_dir / "T_AshAtmosphereGlow.png")
    write_flame_png(texture_dir / "T_AshAtmosphereFlame.png")
    manifest = {
        "audio": {asset: f"Audio/{asset}.wav" for asset in sorted([v[0] for v in LOOPS.values()] + list(cue_builders) + [f"SFX_Footstep_{surface}_{i:02d}" for surface in ("Stone", "Wood", "Mud") for i in range(1, 4)])},
        "loops": sorted(v[0] for v in LOOPS.values()),
        "textures": [
            "Textures/T_AshAtmosphereStars.png",
            "Textures/T_AshAtmosphereSmoke.png",
            "Textures/T_AshAtmosphereGlow.png",
            "Textures/T_AshAtmosphereFlame.png",
        ],
        "materials": [
            "M_AshAtmosphereStarDome",
            "M_AshAtmosphereFlame",
            "M_AshAtmosphereSmoke",
            "M_AshAtmosphereGlow",
        ],
    }
    (root / "manifest.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n")
    print(f"MANIFEST {root / 'manifest.json'}")


if __name__ == "__main__":
    main()
