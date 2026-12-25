"""The house's voices and performances: writes src/oz_bank.h.

    python tools/bank.py             with the volumes in tools/bank_levels.json
    python tools/bank.py --no-level  every performance at the default volume (for measuring)
    python tools/bank.py --level     measure, trim, write

64 voices (one channel each) and 64 performances (two voices and how they share the keyboard). All written here, by hand, from how
FM works: a carrier at 1 is the note, a modulator at 1 makes a saw-like row of overtones, at 2 a hollow one, at 3.5 or 14 a
bell or a tine; how loud the modulator is = how bright; its envelope = how the brightness moves. No voice is another maker's.
"""
import json
import pathlib
import subprocess
import sys

import panel

root = pathlib.Path(__file__).resolve().parents[1]
LEVELS = root / "tools" / "bank_levels.json"
CH = [q[0] for q in panel.CH]
OP = [q[0] for q in panel.OP]
CHD = {q[0]: q for q in panel.CH}
voices, performances = [], []

ENV = {     # rates 1-4, levels 1-4
    "hold": "99 99 99 70 99 99 99 0", "organ": "95 99 99 78 99 99 99 0", "gate": "80 60 50 65 99 96 94 0",
    "piano": "97 48 26 58 99 92 0 0", "grand": "97 42 23 55 99 90 0 0", "tine": "98 62 34 60 99 72 0 0", "ping": "99 70 45 62 99 55 0 0",
    "pluck": "98 58 36 62 99 80 0 0", "short": "99 72 58 70 99 60 0 0", "tick": "99 86 80 80 99 30 0 0", "blip": "99 80 66 74 99 50 0 0",
    "bell": "97 30 20 32 99 88 0 0", "long": "96 24 17 26 99 92 0 0", "bar": "99 60 32 48 99 78 0 0",
    "bass": "97 50 32 72 99 90 70 0", "bassm": "98 60 36 70 99 78 55 0",
    "brass": "66 60 40 62 99 94 92 0", "brassm": "58 44 34 60 99 86 82 0", "horn": "60 50 40 60 99 95 93 0",
    "string": "46 40 40 46 99 97 96 0", "bow": "56 50 40 55 99 95 93 0", "pad": "36 34 30 36 99 97 95 0", "swell": "28 26 24 34 99 96 94 0",
    "slowm": "26 20 18 32 96 88 78 0", "reed": "72 60 50 66 99 97 96 0", "flute": "64 55 45 62 99 96 95 0", "chiff": "88 74 60 70 99 60 45 0",
    "noise": "80 60 40 60 99 90 86 0", "drum": "99 55 42 55 99 70 0 0", "kick": "99 66 52 66 99 76 0 0", "crash": "99 45 28 40 99 80 0 0",
    "sweep": "30 22 20 34 99 70 40 0", "late": "30 40 40 46 99 99 99 0",
}


def split_ratio(r):
    c = int(r + 1e-6) if r >= 1 else 0
    base = c or 0.5
    f = int(round((r / base - 1) * 100))
    assert 0 <= f <= 99 and c <= 31, r
    return c, f


def O(ratio, lev, env="hold", vel=0, det=0, ams=0, rs=0, wave=0, ks=None, hz=None):
    """One operator. ks = (break point key, left depth, left curve, right depth, right curve); hz = a fixed frequency instead of a ratio."""
    q = dict(lev=lev, vel=vel, det=det, ams=ams, rs=rs, wave=wave)
    if hz:
        c = 0
        while hz >= 10 ** (c + 1) - 1e-6:
            c += 1
        import math
        q.update(mode=1, coarse=c, fine=min(99, int(round((math.log10(hz) - c) * 100))))
    else:
        q["coarse"], q["fine"] = split_ratio(ratio)
    v = [int(x) for x in ENV.get(env, env).split()]
    q.update(dict(zip(["r1", "r2", "r3", "r4", "l1", "l2", "l3", "l4"], v)))
    if ks:
        q.update(bp=ks[0] - 21, ld=ks[1], lc=ks[2], rd=ks[3], rc=ks[4])
    return q


def V(name, alg, fb, *ops, **ch):
    """A voice: operators 1, 2, 3 ... in order; a missing one is silent."""
    assert len(name) <= 15 and len(ops) <= 6, name
    s = dict(ch, alg=alg, fb=fb)
    out = [(CH.index(k), v if not isinstance(CHD[k][3], list) or not isinstance(v, str) else CHD[k][3].index(v)) for k, v in s.items()]
    ops = list(ops) + [dict(lev=0)] * (6 - len(ops))
    for n, o in enumerate(ops):
        for k, v in o.items():
            out.append((len(CH) + n * len(OP) + OP.index(k), v))
    voices.append((name, out))


VIB = dict(lspeed=36, lpmd=8, lpms=3, ldelay=45)
PIANO_KS = (60, 0, 0, 22, 0)          # modulators get weaker to the right, as strings do

# ---- House I ----------------------------------------------------------------------------------------------------------------
V("Glass Tines", 5, 4, O(1, 97, "piano", 2, 2, rs=3), O(14, 62, "ping", 5, rs=3, ks=PIANO_KS), O(1, 96, "piano", 2, -2, rs=3), O(1, 78, "piano", 5, rs=3, ks=PIANO_KS),
  O(1, 90, "piano", 2, 5, rs=3), O(1, 74, "piano", 5, -4, rs=3, ks=PIANO_KS), lspeed=34, lamd=0)
V("Rubber Reed", 5, 5, O(1, 97, "piano", 2, rs=3), O(1, 80, "tine", 6, rs=3, ks=PIANO_KS), O(1, 90, "piano", 2, 3, rs=3), O(3, 66, "tine", 6, rs=3, ks=PIANO_KS),
  O(2, 76, "tine", 3, rs=3), O(1, 70, "tine", 4, rs=3))
V("Iron Grand", 3, 5, O(1, 98, "grand", 3, 1, rs=3), O(1, 79, "piano", 4, rs=3, ks=PIANO_KS), O(5, 62, "tine", 5, rs=4, ks=PIANO_KS), O(1, 97, "grand", 3, -2, rs=3),
  O(3, 70, "piano", 5, rs=4, ks=PIANO_KS), O(7, 60, "ping", 5, rs=4, ks=PIANO_KS))
V("Goose Quill", 5, 3, O(1, 96, "98 45 30 72 99 88 0 0", 1, rs=3), O(5, 82, "98 40 26 72 99 90 0 0", 1, rs=3, ks=PIANO_KS), O(2, 92, "98 48 34 72 99 86 0 0", 1, rs=3),
  O(6, 78, "98 44 30 72 99 88 0 0", 1, rs=3, ks=PIANO_KS), O(4, 84, "98 55 38 72 99 80 0 0", 1, rs=3), O(11, 66, "tine", 2, rs=3))
V("Gold Section", 22, 6, O(1, 97, "brass", 2, 1), O(1, 82, "brassm", 3), O(1, 96, "brass", 2, -3), O(1, 95, "brass", 2, 4), O(2, 86, "brass", 2), O(1, 80, "brassm", 4), **VIB)
V("Hunting Horn", 18, 4, O(1, 99, "horn", 2), O(1, 74, "brassm", 4), O(1, 62, "horn", 3), O(3, 48, "horn", 3), O(1, 50, "horn"), O(1, 40, "horn"), **VIB)
V("Slow Strings", 2, 7, O(1, 97, "string", 1, 5), O(2, 74, "string", 1), O(1, 97, "string", 1, -5), O(1, 77, "string", 2), O(3, 58, "string", 1), O(1, 58, "string"),
  lspeed=38, lpmd=6, lpms=3, stack=1)
V("Lone Bow", 18, 6, O(1, 99, "bow", 1), O(1, 72, "bow", 2), O(1, 74, "bow", 2), O(3, 62, "bow", 2), O(2, 55, "bow"), O(5, 42, "bow"), lspeed=40, lpmd=16, lpms=3, ldelay=38)
V("Open Vowel", 28, 3, O(1, 96, "string", 1, 2), O(1, 66, "string", 1), O(3, 86, "string", 1, -3), O(1, 60, "string"), O(1, 52, "string"), O(1, 90, "string", 1, 4), lspeed=36, lpmd=9, lpms=3, ldelay=30)
V("Breath Pipe", 16, 6, O(1, 99, "flute", 1), O(2, 58, "flute", 2), O(1, 52, "chiff", 3), O(4, 60, "chiff"), O(0, 50, "chiff", 2, hz=1200), O(0, 82, "noise", hz=2400), **VIB)
V("Nine Bars", 32, 4, O(0.5, 90, "organ"), O(1, 96, "organ"), O(1.5, 86, "organ"), O(2, 90, "organ"), O(3, 82, "organ"), O(4, 80, "organ"), lspeed=62, lpmd=5, lpms=2)
V("Click Organ", 32, 5, O(0.5, 92, "organ"), O(1.5, 88, "organ"), O(1, 95, "organ"), O(3, 90, "99 72 60 80 99 60 0 0", 1), O(6, 82, "tick", 2), O(2, 76, "organ"), lspeed=64, lpmd=4, lpms=2)
V("Chapel Bell", 5, 5, O(1, 92, "long", 1), O(3.5, 80, "bell", 2), O(0.5, 90, "long", 1), O(1.75, 74, "long", 2), O(2.76, 88, "bell", 1), O(5.4, 72, "bell", 3))
V("Long Tubes", 5, 6, O(1, 96, "bell", 1, 2), O(3.5, 84, "bell", 3), O(1, 95, "bell", 1, -4), O(3.51, 76, "tine", 3), O(2, 84, "bar", 2), O(5.68, 70, "ping", 3))
V("Rosewood", 7, 2, O(1, 98, "99 66 46 58 99 70 0 0", 2, rs=4), O(4, 60, "tick", 5, rs=3), O(4, 84, "short", 3, rs=4), O(10, 64, "tick", 5), O(1, 40, "tick", 4), O(3, 50, "tick", 3))
V("Blue Bars", 5, 1, O(1, 98, "bar", 2, rs=3, ams=2), O(4, 58, "tine", 5, rs=3), O(4, 80, "tine", 3, rs=3), O(1, 40, "tine", 3), O(1, 84, "bar", 2, 2, rs=3, ams=2), O(10, 48, "tick", 5),
  lspeed=34, lamd=26)
V("Hollow Log", 5, 5, O(1, 99, "short", 2, rs=3), O(1.41, 72, "tick", 5), O(2, 84, "short", 3, rs=3), O(2.76, 66, "tick", 5), O(1, 70, "tick", 3), O(7, 74, "tick", 5), pl1=56, pl4=50, pr2=82)
V("Solid Wire", 16, 7, O(1, 99, "bass", 1, rs=2), O(1, 80, "bassm", 4, rs=2), O(0.5, 78, "bass", 2), O(5, 62, "ping", 5), O(3, 62, "tine", 4), O(9, 58, "tick", 4), trans=-12)
V("Thumb Slap", 17, 7, O(1, 99, "bass", 2, rs=2), O(1, 86, "98 64 40 70 99 72 40 0", 6), O(3, 76, "ping", 6), O(8, 70, "tick", 6), O(1, 76, "bassm", 4), O(6, 66, "tick", 6), trans=-12)
V("No Frets", 18, 5, O(1, 99, "80 44 30 66 99 92 80 0", 1), O(1, 72, "70 46 30 66 99 86 70 0", 4), O(2, 62, "chiff", 4), O(1, 60, "bassm", 2), O(3, 46, "chiff", 3), O(1, 30), trans=-12,
  lspeed=36, lpmd=8, lpms=3, ldelay=50)
V("Square Root", 5, 6, O(1, 98, "bass", 1), O(2, 82, "98 56 40 74 99 78 62 0", 4), O(0.5, 94, "bass", 1), O(1, 76, "bassm", 3), O(1, 86, "bass", 1, 4), O(1, 78, "bassm", 3), trans=-12)
V("Nylon Hand", 3, 3, O(1, 98, "pluck", 2, rs=3), O(1, 72, "pluck", 5, rs=3, ks=PIANO_KS), O(3, 56, "ping", 5, rs=3), O(2, 82, "pluck", 3, rs=3), O(3, 62, "ping", 5, rs=3), O(6, 60, "tick", 5))
V("Steel Twelve", 5, 5, O(1, 95, "pluck", 2, 4, rs=3), O(3, 74, "tine", 4, rs=3, ks=PIANO_KS), O(2, 92, "pluck", 2, -5, rs=3), O(5, 70, "tine", 4, rs=3, ks=PIANO_KS), O(1, 92, "pluck", 2, -3, rs=3),
  O(1, 80, "pluck", 4, rs=3))
V("Funk Key", 5, 7, O(1, 98, "98 52 36 80 99 84 0 0", 2, rs=2), O(3, 80, "98 50 32 80 99 84 0 0", 4, rs=2), O(1, 95, "98 52 36 80 99 84 0 0", 2, 2), O(4, 80, "98 60 40 80 99 76 0 0", 5),
  O(1, 86, "98 55 38 80 99 80 0 0", 3), O(1, 84, "98 52 36 80 99 84 0 0", 4))
V("Gut Harp", 5, 1, O(1, 99, "98 46 30 40 99 86 0 0", 2, rs=3), O(2, 64, "ping", 5, rs=3), O(2, 80, "pluck", 2, rs=3), O(3, 58, "ping", 5), O(1, 70, "pluck", 2, 3), O(5, 54, "tick", 5))
V("Silk Zither", 3, 6, O(1, 98, "pluck", 2, rs=2), O(3, 76, "tine", 4, rs=2), O(1, 62, "pluck", 3), O(2, 88, "pluck", 2, 3, rs=2), O(5, 74, "tine", 4), O(1, 74, "ping", 4), pl1=48, pr2=70)
V("Drone String", 7, 7, O(1, 98, "98 40 24 50 99 90 0 0", 2), O(1, 80, "84 34 24 50 99 88 0 0", 3), O(2, 86, "98 40 26 50 99 88 0 0", 2, 3), O(7, 72, "80 38 26 50 99 86 0 0", 3),
  O(3, 74, "72 36 26 50 99 86 0 0", 3), O(1, 78, "pluck", 3), pl1=47, pr2=66)
V("Wood Breath", 16, 7, O(1, 99, "flute", 1), O(1, 54, "flute", 2), O(2, 56, "chiff", 4), O(5, 50, "chiff", 3), O(0, 48, "flute", 1, hz=700), O(0, 88, "noise", hz=3100), **VIB)
V("Black Reed", 18, 2, O(1, 99, "reed", 1), O(2, 81, "reed", 2, ks=(60, 0, 0, 14, 0)), O(4, 52, "chiff", 2), O(2, 50, "reed", 2), O(1, 30), O(1, 30), lspeed=36, lpmd=6, lpms=3, ldelay=55)
V("Tin Harmonica", 19, 6, O(1, 95, "reed", 1, 2), O(1, 74, "reed", 2), O(3, 62, "reed", 2), O(1, 92, "reed", 1, -3), O(2, 88, "reed", 1), O(1, 80, "reed", 2), lspeed=42, lpmd=7, lpms=3, lamd=8)
V("Music Box", 5, 2, O(2, 96, "tine", 2, rs=3), O(7, 66, "ping", 5), O(4, 84, "ping", 2, rs=3), O(1, 46, "ping", 3), O(8, 74, "blip", 3), O(3.5, 58, "tick", 4))
V("Torn Lead", 4, 7, O(1, 97, "gate", 0, 1), O(1, 78, "gate", 3), O(2, 70, "gate", 3), O(1, 95, "gate", 0, -2), O(1, 76, "gate", 3), O(3, 70, "gate", 2), lspeed=38, lpmd=12, lpms=3, ldelay=48)

# ---- House II: layers, textures, basses, noises -----------------------------------------------------------------------------------
V("Soft Body", 5, 0, O(1, 97, "string", 0, 3), O(1, 58, "string"), O(1, 95, "string", 0, -3), O(2, 52, "string"), O(2, 78, "string", 0, 2), O(1, 50, "string"), stack=2, sdet=22, spread=70)
V("First Chiff", 5, 6, O(2, 86, "tick", 4), O(5, 80, "tick", 4), O(1, 90, "chiff", 3), O(3, 72, "chiff", 4), O(4, 84, "tick", 5), O(9, 84, "tick", 5))
V("Warm Fifth", 5, 4, O(1, 95, "pad", 0, 3), O(1, 70, "pad"), O(1.5, 90, "pad", 0, -2), O(1.5, 64, "pad"), O(0.5, 90, "pad"), O(1, 66, "pad"), ftype="Low 12", fcut=3800, fres=8)
V("High Shimmer", 5, 2, O(4, 88, "swell", 0, 4), O(4, 60, "slowm"), O(6, 82, "swell", 0, -4), O(2, 62, "slowm"), O(8, 78, "swell", 0, 5), O(3.5, 50, "slowm"), lspeed=30, lamd=30, stack=2, sdet=30, spread=100)
V("Moving Air", 16, 7, O(1, 97, "swell"), O(1, 66, "slowm", ams=2), O(0, 60, "swell", hz=460), O(2, 60, "swell"), O(0, 58, "swell", hz=900), O(0, 86, "swell", hz=2000), lspeed=12, lamd=50, ftype="Low 12", fcut=5200)
V("Glass Field", 5, 3, O(1, 96, "pad", 0, 4), O(3, 66, "slowm"), O(2, 90, "pad", 0, -4), O(7, 58, "slowm"), O(1, 92, "pad", 0, -2), O(14, 48, "bell"), stack=2, sdet=26, spread=90)
V("Tide Sweep", 1, 6, O(1, 97, "pad", 0, 3), O(1, 86, "sweep", ams=1), O(1, 95, "pad", 0, -4), O(1, 82, "sweep"), O(2, 70, "sweep"), O(1, 66, "slowm"), lspeed=8, lamd=30)
V("Metal Cloud", 26, 6, O(1, 90, "swell", 0, 5), O(1.41, 88, "swell", 0, -4), O(2.83, 70, "slowm"), O(3.31, 80, "swell"), O(1.7, 66, "slowm"), O(5.19, 62, "sweep"), stack=2, sdet=34, spread=100)
V("Ice Bells", 5, 2, O(3, 90, "bell", 2, 3), O(10.5, 66, "tine", 4), O(1, 90, "long", 1), O(3.5, 68, "bell", 3), O(5, 82, "bell", 2, -4), O(17.5, 54, "ping", 4))
V("Crotale", 29, 4, O(2, 92, "bell", 2), O(5.42, 84, "bell", 2), O(4, 82, "tine", 2), O(9, 72, "ping", 4), O(8.93, 76, "tine", 2), O(12, 66, "tick", 4))
V("Bronze Village", 7, 6, O(1, 95, "bell", 2, 5), O(2.74, 78, "tine", 4), O(1, 93, "bell", 2, -6), O(1.48, 74, "bar", 4), O(5.4, 66, "ping", 4), O(3.4, 70, "tine", 4))
V("Oil Drum", 5, 4, O(1, 97, "86 52 34 50 99 80 0 0", 2), O(1, 74, "tine", 4), O(2, 90, "88 58 38 50 99 76 0 0", 3, 2), O(2, 66, "ping", 4), O(3, 76, "tine", 3), O(1, 60, "tine", 3), pl1=51, pr2=60)
V("Thumb Harp", 5, 3, O(1, 99, "tine", 2, rs=3), O(5.4, 64, "tick", 5), O(1, 84, "ping", 2, 4), O(8, 58, "tick", 5), O(6, 72, "tick", 4), O(3, 62, "tick", 4))
V("Toy Upright", 5, 5, O(2, 96, "tine", 2, rs=3), O(2.8, 74, "ping", 4), O(1, 82, "tine", 2, rs=3), O(6, 72, "ping", 4), O(8, 76, "tick", 3), O(5, 66, "tick", 4))
V("Bright Strike", 5, 4, O(1, 90, "ping", 3), O(14, 78, "ping", 5), O(3, 84, "ping", 3), O(11, 72, "tick", 5), O(6, 80, "tick", 4), O(17, 70, "tick", 5))
V("Hammer Knock", 5, 7, O(0, 90, "tick", 4, hz=180), O(0, 82, "tick", 4, hz=900), O(1, 84, "blip", 3), O(7, 76, "tick", 5), O(0, 80, "tick", 5, hz=2600), O(0, 90, "tick", hz=4100))
V("Floor Below", 5, 0, O(0.5, 99, "bass", 0), O(1, 48, "bassm", 2), O(1, 76, "bass", 0), O(1, 40, "bassm"), O(0.5, 70, "bass"), O(2, 40, "bassm"), trans=-12)
V("Rubber Floor", 5, 5, O(1, 98, "bass", 1), O(1, 86, "98 50 34 72 99 74 44 0", 4), O(1, 94, "bass", 1, 4), O(0.5, 78, "bassm", 3), O(0.5, 90, "bass"), O(1, 70, "bassm"), trans=-12, ftype="Low 24", fcut=1300, fres=30, fenv=34, fd=380, fs=20, fvel=30)
V("Wobble Coil", 1, 6, O(1, 98, "gate"), O(1, 90, "gate", ams=2), O(1, 95, "gate", 0, 4), O(2, 84, "gate", ams=2), O(0.5, 80, "gate"), O(1, 74, "gate"), trans=-12, lspeed=26, lamd=70, lwave="Sine",
  ftype="Low 24", fcut=2400, fres=35, flfo=60)
V("Green Acid", 2, 7, O(1, 98, "98 60 45 80 99 90 80 0"), O(1, 84, "98 62 42 80 99 70 30 0", 5), O(1, 88, "98 60 45 80 99 90 80 0", 0, 3), O(2, 80, "98 62 42 80 99 70 30 0", 4), O(1, 70, "bassm"),
  O(1, 60, "bassm"), trans=-12, ftype="Low 24", fcut=520, fres=72, fenv=46, fd=260, fs=8, fvel=40)
V("Rave Siren", 1, 7, O(1, 96, "gate", 0, 6), O(0.5, 84, "gate"), O(1, 95, "gate", 0, -6), O(1, 86, "gate"), O(2, 74, "gate"), O(1, 80, "gate"), stack=3, sdet=48, spread=90, lspeed=44, lpmd=18, lpms=3, pl1=44, pl4=44, pr2=60)
V("Square Lead", 5, 3, O(1, 98, "gate"), O(2, 81, "gate", 2), O(1, 90, "gate", 0, 3), O(2, 78, "gate", 2), O(2, 70, "gate"), O(4, 66, "gate"), lspeed=38, lpmd=12, lpms=3, ldelay=44)
V("Lips Whistle", 5, 0, O(2, 99, "flute"), O(1, 34, "flute"), O(2, 60, "chiff", 2, 3), O(4, 44, "chiff"), O(4, 50, "flute"), O(1, 30), lspeed=40, lpmd=16, lpms=3, ldelay=30)
V("Vox Humana", 28, 5, O(1, 97, "reed", 0, 1), O(1, 74, "reed", 2), O(4, 82, "reed", 0, 2), O(1, 62, "reed"), O(1, 60, "reed"), O(1, 86, "reed", 0, -4), lspeed=40, lpmd=14, lpms=3, ldelay=34)
V("Party Stab", 22, 7, O(1, 97, "98 62 50 74 99 86 0 0", 2), O(1, 88, "98 60 48 74 99 80 0 0", 4), O(1, 95, "98 62 50 74 99 86 0 0", 2, 5), O(2, 92, "98 62 50 74 99 86 0 0", 2, -4), O(3, 86, "98 62 50 74 99 86 0 0", 2),
  O(1, 86, "98 60 48 74 99 80 0 0", 4), stack=2, sdet=34, spread=80)
V("Whole Orchestra", 22, 7, O(0.5, 97, "92 60 40 62 99 84 0 0", 2), O(1, 90, "90 56 40 62 99 80 0 0", 4), O(1, 95, "92 60 40 62 99 84 0 0", 2, 6), O(2, 92, "92 60 40 62 99 84 0 0", 2, -6), O(4, 84, "92 62 44 62 99 80 0 0", 2),
  O(1, 90, "90 56 40 62 99 80 0 0", 4), stack=3, sdet=52, spread=100, pl1=47, pr2=62)
V("Copper Kettle", 16, 5, O(1, 99, "99 46 34 42 99 80 0 0", 2), O(1.5, 74, "ping", 4), O(1.98, 70, "drum", 4), O(2.44, 62, "ping", 4), O(0, 78, "tick", 5, hz=160), O(0, 80, "tick", 5, hz=1100), trans=-24, pl1=54, pr2=72)
V("Round Tom", 2, 6, O(1, 99, "kick", 1), O(1.6, 70, "tick", 5), O(0, 84, "tick", 5, hz=240), O(0, 86, "tick", 5, hz=2100), O(0, 80, "tick", hz=3300), O(1, 60), trans=-12, pl1=72, pl2=50, pl3=50, pr2=74)
V("Sheet Snare", 5, 7, O(1, 92, "kick", 3), O(1.8, 82, "tick", 4), O(0, 92, "99 68 54 70 99 74 0 0", 3, hz=3200), O(0, 99, "99 60 50 70 99 85 0 0", hz=5100), O(0, 90, "99 70 56 70 99 70 0 0", 3, hz=1800),
  O(0, 99, "99 60 50 70 99 88 0 0", hz=7300), pl1=60, pr2=80)
V("Space Wind", 16, 7, O(0, 97, "swell", hz=700), O(0, 74, "slowm", hz=33, ams=3), O(0, 86, "slowm", hz=1500), O(0, 90, "swell", hz=4300), O(0, 82, "swell", hz=2600), O(0, 99, "swell", hz=8900), lspeed=6, lamd=60,
  ftype="Band", fcut=1400, fres=45, flfo=70, fkey=100)
V("Tin Robot", 6, 6, O(1, 95, "gate"), O(0, 86, "gate", hz=74), O(1, 95, "gate", 0, 4), O(3, 80, "gate", 2), O(0, 80, "gate", hz=310), O(1, 78, "gate"), lspeed=52, lwave="Square", lamd=0, lpmd=0)
V("Howl At Seven", 4, 7, O(0.5, 97, "gate"), O(0.5, 88, "slowm"), O(1.5, 80, "slowm"), O(1, 95, "gate"), O(0.5, 88, "slowm", 2), O(1, 90, "slowm"), lspeed=20, lpmd=5, lpms=4, trans=-12)


# ---- performances: name, channel A's voice, channel B's voice, what else -----------------------------------------------------------
def P(name, a, b, mode="Dual", ch_a=None, ch_b=None, touch_a=None, touch_b=None, **g):
    names = [v[0] for v in voices]
    s = {}
    g["mode"] = mode
    for k, v in g.items():
        q = panel.params[panel.ID[k]]
        s[panel.ID[k]] = q[7].index(v) if isinstance(v, str) else v
    for c, d, t in (("a", ch_a, touch_a), ("b", ch_b, touch_b)):
        for k, v in (d or {}).items():
            if k == "ops":                      # {operator: {what: value}}
                for n, w in v.items():
                    for x, y in w.items():
                        s[panel.ID["%s%d_%s" % (c, n, x)]] = y
                continue
            s[panel.ID[c + "_" + k]] = CHD[k][3].index(v) if isinstance(v, str) else v
        for n, v in enumerate(t or []):
            s[panel.ID["%s%d_touch" % (c, n + 1)]] = v
    performances.append((name, names.index(a), names.index(b), s))


def MONO(t=30, how="Fingered"):
    return dict(pmode=how, ptime=t)


T_MOD = [0, 7, 0, 7, 0, 7]             # pressing a key brightens (the modulators of algorithm 5)
P("Twin Tines", "Glass Tines", "Soft Body", balance=-14, chorus=34, rmix=22, ch_b=dict(stack=2), touch_a=T_MOD)
P("Both Pianos", "Iron Grand", "Glass Tines", balance=-6, rmix=20, touch_b=T_MOD)
P("Suitcase Reed", "Rubber Reed", "First Chiff", balance=-24, chorus=45, chrate=0.8, drive=14, rmix=14, touch_a=T_MOD)
P("Quills And Silk", "Goose Quill", "Silk Zither", balance=-8, detune=5, rmix=20)
P("Brass In Two", "Gold Section", "Hunting Horn", detune=7, rmix=24, chorus=16, touch_a=[0, 9, 0, 0, 0, 9])
P("Bowed Quartet", "Slow Strings", "Lone Bow", detune=5, rmix=32, chorus=30, touch_b=[0, 6, 6, 0, 0, 0])
P("Vowel Choir", "Open Vowel", "Soft Body", detune=8, rmix=42, rsize=75, chorus=40, touch_a=[0, 5, 5, 5, 0, 5])
P("Air And Reed", "Breath Pipe", "Black Reed", balance=-10, rmix=30)
P("Sunday Bars", "Nine Bars", "Click Organ", balance=-8, chorus=60, chrate=5.6, chdepth=32, drive=20, rmix=16)
P("Bell Tower", "Chapel Bell", "Long Tubes", detune=4, rmix=46, rsize=85)
P("Rosewood Room", "Rosewood", "Blue Bars", balance=-6, rmix=26, chorus=0)
P("Solid And Slap", "Solid Wire", "Thumb Slap", balance=-6, rmix=0, chorus=0, conv="12 Bit", detune=0)
P("Split Trio", "Solid Wire", "Glass Tines", "Split", split=54, chorus=20, rmix=18, balance=6, touch_b=T_MOD)
P("Split Quartet", "No Frets", "Blue Bars", "Split", split=54, rmix=22)
P("Split Brass", "Square Root", "Gold Section", "Split", split=54, rmix=18, balance=4)
P("Split Night", "Floor Below", "Square Lead", "Split", split=52, rmix=22, dmix=22, dfb=34, ch_b=MONO(28))
P("Twelve Deep", "Slow Strings", "Glass Field", "Single A", link=34, linkto="Tops", rmix=36, rsize=70, chorus=30)
P("Twelve Tines", "Glass Tines", "Bright Strike", "Single A", link=46, linkto="Carriers", rmix=20, chorus=26)
P("Twelve Metal", "Tide Sweep", "Metal Cloud", "Single A", link=52, linkto="All Ops", rmix=40, rsize=80)
P("Linked Bass", "Square Root", "Rubber Floor", "Single A", link=40, linkto="Carriers", rmix=4, chorus=8, ch_a=MONO(24))
P("Linked Voices", "Open Vowel", "Vox Humana", "Single A", link=30, linkto="Tops", rmix=34, chorus=34)
P("Linked Reeds", "Tin Harmonica", "Black Reed", "Dual", link=36, linkto="Carriers", rmix=20)
P("Linked Bells", "Ice Bells", "Chapel Bell", "Single A", link=42, linkto="Carriers", rmix=48, rsize=85)
P("Linked Growl", "Howl At Seven", "Wobble Coil", "Single A", link=44, linkto="Carriers", rmix=10, drive=24, ch_a=dict(MONO(34), stack=2, sdet=26))
P("Glass Horizon", "Glass Field", "High Shimmer", balance=-14, rmix=52, rsize=88, dmix=20, dfb=45)
P("Slow Weather", "Moving Air", "Warm Fifth", rmix=44, rsize=80, chorus=34)
P("Tide Machine", "Tide Sweep", "Soft Body", detune=7, rmix=38, chorus=44)
P("Metal Weather", "Metal Cloud", "Space Wind", balance=-22, rmix=54, rsize=90)
P("Choir Of Glass", "Open Vowel", "Ice Bells", balance=-16, rmix=44, rsize=78, dmix=14)
P("Warm Machines", "Warm Fifth", "Slow Strings", detune=6, rmix=30, chorus=48)
P("First Frost", "Ice Bells", "Glass Field", balance=6, rmix=50, rsize=84, dmix=24, dtime="1/4 D")
P("Long Shadow", "Hunting Horn", "Tide Sweep", balance=-6, rmix=40, rsize=76)
P("Green Wire", "Green Acid", "Square Root", balance=-20, rmix=6, dmix=22, dtime="1/8 D", dfb=40, drive=34, ch_a=MONO(26), ch_b=MONO(26))
P("Coil Room", "Wobble Coil", "Floor Below", balance=-6, rmix=6, drive=20, ch_a=MONO(20), ch_b=MONO(20))
P("Fretless Night", "No Frets", "Floor Below", balance=-16, chorus=36, rmix=14, ch_a=MONO(34), ch_b=MONO(34))
P("Rubber Room", "Rubber Floor", "Hammer Knock", balance=-20, rmix=4, chorus=0)
P("Slap Machine", "Thumb Slap", "Floor Below", balance=-10, rmix=2, chorus=10, drive=10)
P("Eight Bit Low", "Square Root", "Square Lead", conv="8 Bit", balance=-10, rmix=0, chorus=0, ch_a=MONO(0), ch_b=MONO(0))
P("Torn Duo", "Torn Lead", "Square Lead", detune=6, dmix=28, dtime="1/8 D", dfb=42, rmix=20, ch_a=MONO(30), ch_b=MONO(30))
P("Whistle Post", "Lips Whistle", "Wood Breath", balance=-6, dmix=10, rmix=24, chorus=0, ch_a=MONO(38, "Full Time"), ch_b=MONO(38, "Full Time"))
P("Vox Solo", "Vox Humana", "Torn Lead", balance=-18, dmix=24, rmix=28, ch_a=MONO(32), ch_b=MONO(32))
P("Rave Yard", "Rave Siren", "Party Stab", balance=-10, dmix=16, rmix=20, drive=22)
P("Party Of Two", "Party Stab", "Gold Section", balance=-10, rmix=18, conv="12 Bit")
P("Hit The Hall", "Whole Orchestra", "Copper Kettle", balance=-10, rmix=44, rsize=70)
P("Village Bronze", "Bronze Village", "Thumb Harp", detune=9, rmix=30)
P("Oil And Bells", "Oil Drum", "Music Box", balance=-14, rmix=26, chorus=16)
P("Thumbs And Toys", "Thumb Harp", "Toy Upright", balance=-10, rmix=22, dmix=16)
P("Night Lullaby", "Music Box", "High Shimmer", balance=-20, rmix=48, rsize=80, dmix=22)
P("Crown Of Metal", "Crotale", "Ice Bells", balance=-4, rmix=46, rsize=86)
P("Harp In Mist", "Gut Harp", "Moving Air", balance=-14, rmix=46, rsize=82, dmix=18)
P("Nylon And Bow", "Nylon Hand", "Slow Strings", balance=-18, rmix=26)
P("Twelve Strings", "Steel Twelve", "Nylon Hand", detune=6, balance=-8, chorus=34, rmix=20)
P("Drone Garden", "Drone String", "Glass Field", balance=-14, rmix=36, dmix=16)
P("Funk Pair", "Funk Key", "Rubber Reed", balance=-12, chorus=24, drive=16, rmix=8)
P("Harmonica Road", "Tin Harmonica", "Soft Body", balance=-14, rmix=30, dmix=14)
P("Wood And Skin", "Hollow Log", "Round Tom", balance=-8, rmix=20)
P("Drum Corner", "Round Tom", "Sheet Snare", "Split", split=60, rmix=14, chorus=0, conv="12 Bit")
P("Kettle Hall", "Copper Kettle", "Hunting Horn", balance=-12, rmix=46, rsize=78)
P("Robot Choir", "Tin Robot", "Open Vowel", balance=-4, conv="8 Bit", rmix=26, chorus=30)
P("Dust On Disk", "Glass Tines", "Hammer Knock", conv="8 Bit", balance=-24, low=2.5, high=-4, rmix=16, chorus=50, chrate=0.3)
P("Pressed Brass", "Gold Section", "Gold Section", detune=9, rmix=24, ch_a=dict(ktot=15, arng=5, ato="Pitch"), ch_b=dict(ktot=15), touch_a=[2, 13, 2, 2, 4, 13], touch_b=[2, 13, 2, 2, 4, 13], bright=-14)
P("Pressed Bow", "Lone Bow", "Slow Strings", detune=4, rmix=32, ch_a=dict(ktot=15), ch_b=dict(ktot=15), touch_a=[3, 11, 11, 8, 4, 0], touch_b=[2, 10, 2, 10, 8, 0], bright=-10)
P("Glide Giants", "Howl At Seven", "Rave Siren", balance=-6, rmix=22, dmix=14, drive=12, ch_a=MONO(48, "Full Time"), ch_b=MONO(48, "Full Time"))
P("The Flagship", "Gold Section", "Bright Strike", detune=6, rmix=30, chorus=30, balance=-12, ch_a=dict(stack=2, sdet=24, spread=80), touch_a=[0, 8, 0, 0, 0, 8])


def write(levels):
    assert len(voices) == 64 and len(performances) == 64, (len(voices), len(performances))
    for what in (voices, performances):
        n = [v[0] for v in what]
        assert len(set(n)) == 64 and max(map(len, n)) <= 15, [x for x in n if n.count(x) > 1 or len(x) > 15]
    src = ["// Written by tools/bank.py: do not edit. GreasyCratez' own voices and performances.", "#pragma once", '#include "oz_params.h"', "namespace oz {",
           "struct Put { short id; float v; };", "struct HouseVoice { const char* name; short count; const Put* set; };",
           "struct Performance { const char* name; short a, b, count; const Put* set; };",
           "constexpr int kHouse = 2;", 'static const char* const kHouseName[kHouse] = {"House I", "House II"};']
    f = lambda v: "%sf" % (repr(float(v)))
    for n, (_, s) in enumerate(voices):
        spec = [q for q in CH] + OP * 6
        src.append("static const Put kV%d[] = {%s};" % (n, ", ".join("{%d, %s}" % (j, f(v)) for j, v in s)))
        for j, v in s:
            q = panel.CH[j] if j < len(CH) else panel.OP[(j - len(CH)) % len(OP)]
            lo, hi = (0, len(q[3]) - 1) if isinstance(q[3], list) else q[3:5]
            assert lo <= v <= hi, (voices[n][0], q[0], v, spec[j])
    src.append("static const HouseVoice kVoices[64] = {%s};" % ", ".join('{"%s", %d, kV%d}' % (v[0], len(v[1]), n) for n, v in enumerate(voices)))
    rows = []
    for n, (name, a, b, s) in enumerate(performances):
        s = dict(s)
        s[0] = round(max(-24.0, min(6.0, -6.0 + levels.get(name, 0.0))), 1)
        for j, v in s.items():
            assert panel.params[j][3] <= v <= panel.params[j][4], (name, panel.params[j][0], v)
        src.append("static const Put kP%d[] = {%s};" % (n, ", ".join("{%d, %s}" % (j, f(v)) for j, v in sorted(s.items()))))
        rows.append('{"%s", %d, %d, %d, kP%d}' % (name, a, b, len(s), n))
    src += ["static const Performance kPerformances[64] = {%s};" % ", ".join(rows), "} // namespace oz"]
    (root / "src/oz_bank.h").write_text("\n".join(src) + "\n", encoding="utf-8")


if __name__ == "__main__":
    if "--no-level" in sys.argv:
        write({})
    elif "--level" in sys.argv:
        write({})
        sys.path.insert(0, str(root / "tools"))
        import level
        LEVELS.write_text(json.dumps(level.trims([p[0] for p in performances]), indent=1) + "\n", encoding="utf-8")
        write(json.loads(LEVELS.read_text(encoding="utf-8")))
    else:
        write(json.loads(LEVELS.read_text(encoding="utf-8")) if LEVELS.exists() else {})
    print("bank: %d voices, %d performances" % (len(voices), len(performances)))
