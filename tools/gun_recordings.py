#!/usr/bin/env python3
"""Cuts the gun sounds in app/src/main/cpp/audio/recordings.* out of real recordings.

You only need this to change them; the results are kept in the repository.
Needs git, ffmpeg, numpy and a clone of the Free Firearm Sound Library (CC0,
public domain), https://github.com/buddingmonkey/FreeFirearmsSFXLibrary :

    python3 tools/gun_recordings.py <folder of that clone>

A microphone next to a gun hears one enormous spike and then almost nothing,
which is not how it sounds to a person standing there. So each shot here is
built from several microphones at once (in front, behind the shooter, and far
out in the field for the echo), lined up on the bang, with the quiet parts
brought up. They are kept short: the echo is the game's job, because it knows
which buildings are around.
"""
import pathlib
import subprocess
import sys

import numpy as np

RATE = 48000
library = pathlib.Path(sys.argv[1])
out = pathlib.Path(__file__).resolve().parent.parent / "app/src/main/cpp/audio"
cache = {}


def track(name):
    """One file of the library, as left and right at 48 kHz."""
    if name not in cache:
        wav = subprocess.run(["git", "show", f"HEAD:{name}.wav"], cwd=library, capture_output=True, check=True).stdout
        pcm = subprocess.run(["ffmpeg", "-v", "error", "-i", "-", "-ar", str(RATE), "-f", "f32le", "-"], input=wav, capture_output=True, check=True).stdout
        cache[name] = np.frombuffer(pcm, "<f4").reshape(-1, 2).astype(np.float64)
    return cache[name]


def bangs(x):
    """Where each shot in a track starts."""
    level = np.abs(x).max(axis=1)
    found, after = [], 0
    for k in np.flatnonzero(level > 0.35 * level.max()):
        if k >= after:
            back = max(0, k - 480)
            found.append(int(np.flatnonzero(level[back:k + 1] > 0.05 * level.max())[0] + back))
            after = k + RATE * 2
    return found


def filtered(x, low=0.0, boost=None):
    size = len(x) + RATE // 4
    hz = np.fft.rfftfreq(size, 1 / RATE)
    shape = 1 / np.sqrt(1 + (low / np.maximum(hz, 1)) ** 4)
    if boost:
        shape = shape * (1 + (boost[1] - 1) / (1 + (hz / boost[0]) ** 4))
    return np.fft.irfft(np.fft.rfft(x, size) * shape, size)[:len(x)]


def one(name, shot, mic, seconds):
    """One shot as a clip of this many seconds, its peak at 1."""
    x = track(name)
    start = max(0, bangs(x)[shot] - 24)
    clip = np.zeros(int(seconds * RATE))
    part = x[start:start + len(clip), mic]
    clip[:len(part)] = part
    return clip / np.abs(clip).max()


def squeeze(x, much, release):
    """Brings the quiet parts up towards the loud ones."""
    env, e = np.empty(len(x)), 0.0
    fall = np.exp(-1 / (release * RATE))
    for i, v in enumerate(np.abs(x)):
        e = max(v, e * fall)
        env[i] = e
    return x * np.maximum(env / env.max(), 10 ** (-70 / 20)) ** -much


def finish(x, peak, fade):
    x = filtered(x, low=28)
    n = int(fade * RATE)
    x[-n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 2
    x[:24] *= np.linspace(0, 1, 24)
    return x / np.abs(x).max() * peak


def settle(x, tail):
    """Makes a shot die away evenly, keeping a third of its own ups and downs."""
    env, e, fall = np.empty(len(x)), 0.0, np.exp(-1 / (0.012 * RATE))
    for i, v in enumerate(np.abs(x)):
        e = max(v, e * fall)
        env[i] = e
    env = np.convolve(env / env.max(), np.ones(96) / 96, "same")
    t = np.arange(len(x)) / RATE
    wanted = 10 ** (np.interp(t / tail, (0, 0.008, 0.03, 0.10, 0.25, 0.50, 1.0), (0, -2, -7, -14, -22, -32, -50)) / 20)
    return x * np.clip(wanted / np.maximum(env, 1e-6), 0.2, 400) ** 0.80


def shot(near, behind, field, seconds, body, drive, echo, tail):
    bang = 0.8 * one(*near, 0, seconds) + one(*near, 1, seconds) + 0.7 * one(*behind, 0, seconds)
    bang = settle(filtered(bang / np.abs(bang).max(), boost=(170, body)), tail)
    bang = np.tanh(bang / np.abs(bang).max() * drive)
    wash = settle(one(*field, 1, seconds), tail)
    wash *= np.clip((np.arange(len(wash)) / RATE - 0.015) / 0.060, 0, 1) / np.abs(wash).max()
    # The recordings were made in an open field. A street answers sooner, so some of the echo comes early.
    t = np.arange(len(wash)) / RATE
    soon = np.concatenate([wash[int(0.125 * RATE):], np.zeros(int(0.125 * RATE))]) * np.clip((t - 0.004) / 0.012, 0, 1) * np.exp(-t / 0.080)
    return finish(bang + (wash + 11 * soon) * echo, 0.93, seconds * 0.4)


def handling(name, number=0, peak=0.8):
    """The nth burst of clicks and clacks in a track."""
    x = track(name).sum(axis=1)
    n = 480
    level = np.abs(x[:len(x) // n * n]).reshape(-1, n).max(axis=1)
    on = np.flatnonzero(level > 0.035 * level.max())
    groups = [g for g in np.split(on, np.flatnonzero(np.diff(on) > 22) + 1) if level[g].max() > 0.3 * level.max()]
    g = groups[number]
    a, b = max(0, g[0] - 1) * n, min((g[-1] + 4) * n, len(x))
    clip = x[a:min(b, a + int(1.2 * RATE))]
    clip = np.tanh(squeeze(clip / np.abs(clip).max(), 0.25, 0.02) * 1.3)
    return finish(filtered(clip, low=90), peak, 0.03)


AR, PPQ, NOVA, MOSIN = ("Master Tracks/" + n for n in ("AR-15/D_", "Walther PPQ/X_", "Nova/O_", "Mosin Nagant/M_"))
clips = []
field = "Prepared SFX/AR-15/D_24P"
for near, behind, echo in (((AR + "31", 0), (AR + "27", 0), 0), ((AR + "31", 1), (AR + "29", 0), 1), ((AR + "32", 0), (AR + "27", 1), 0), ((AR + "32", 1), (AR + "29", 1), 1)):
    clips.append(("ShotRifle", shot(near, behind, (field, echo), 1.25, 2.4, 2.6, 0.11, 0.55)))
field = "Prepared SFX/Walther PPQ/X_31P"
for near, behind, echo in (((PPQ + "39", 0), (PPQ + "38", 0), 0), ((PPQ + "39", 1), (PPQ + "40", 0), 1), ((PPQ + "41", 0), (PPQ + "38", 1), 0), ((PPQ + "41", 1), (PPQ + "40", 1), 1)):
    clips.append(("ShotPistol", shot(near, behind, (field, echo), 1.0, 2.0, 2.2, 0.08, 0.45)))
field = "Prepared SFX/Nova/O_17P"
for near, behind, echo in (((NOVA + "21", 0), (NOVA + "20", 0), 0), ((NOVA + "21", 1), (NOVA + "18", 0), 1), ((NOVA + "19", 0), (NOVA + "20", 1), 0)):
    clips.append(("ShotShotgun", shot(near, behind, (field, echo), 1.5, 2.6, 3.0, 0.14, 0.70)))
for i in range(4):  # the biggest rifle round in the library, for the miniguns
    clips.append(("ShotHeavy", shot((MOSIN + "21", i), (MOSIN + "22", i), ("Prepared SFX/Mosin Nagant/M_26P", i % 3), 0.5, 2.6, 2.2, 0.10, 0.6)))
clips += [
    ("RifleOut", handling(AR + "5")), ("RifleIn", handling(AR + "4")),
    ("RifleRack", handling(AR + "14")), ("RifleRack", handling(AR + "15")),
    ("MagazineOut", handling(PPQ + "5")), ("MagazineOut", handling(PPQ + "3")), ("MagazineIn", handling(PPQ + "4")),
    ("Rack", handling(PPQ + "23")), ("Rack", handling(PPQ + "21")),
    ("ShellIn", handling(NOVA + "7", 0)), ("ShellIn", handling(NOVA + "7", 1)), ("Pump", handling(NOVA + "6")),
    ("DryFire", handling(PPQ + "18", peak=0.6)), ("DryFire", handling(AR + "16", peak=0.6)),
]

data, lines = b"", ["// Made by tools/gun_recordings.py: which sound, where it starts, how many samples.\n"]
for name, x in clips:
    lines.append(f"{{Sound::{name}, {len(data) // 2}, {len(x)}}},\n")
    data += np.round(x * 32767).astype("<i2").tobytes()
    e = np.sqrt(np.convolve(x ** 2, np.ones(960) / 960, "same"))
    print(f"{name:12} {len(x) / RATE:.2f} s  loudness " + " ".join("%4.0f" % (20 * np.log10(e[min(int(t * RATE), len(x) - 1)] + 1e-6)) for t in (0.01, 0.03, 0.05, 0.1, 0.2, 0.4, 0.8)))
(out / "recordings.bin").write_bytes(data)
(out / "recordings.inc").write_text("".join(lines))
print(f"{len(clips)} clips, {len(data) / 1e6:.2f} MB")
