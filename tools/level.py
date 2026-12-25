"""Measures every performance (tests/probe --level) and returns the trims that bring them to one loudness."""
import math

import probe

TARGET = -17.0                  # dB RMS of the loudest 0.4 s of a chord


def trims(names):
    exe = probe.build()
    rows = [t.split("\t") for _, out in probe.spread(exe, [["--level", i, 8] for i in range(8)]) for t in out.splitlines() if t.count("\t") == 5]
    assert len(rows) == len(names), len(rows)
    out = {}
    for name, rms, pk, hard, cen, bal in sorted(rows, key=lambda r: float(r[1])):
        # the output rounds off softly towards 1: work out how hard the peak pushes it, and keep that push under 1.2 (= 0.94 out)
        x, want = 0.0, min(0.999, max(float(pk), float(hard)))
        while x < 1.5 and x - 4 / 27 * x ** 3 < want:
            x += 0.002
        t = max(-16.0, min(12.0, TARGET - float(rms), 20 * math.log10(1.2 / max(0.01, x))))
        out[name] = round(t, 1)
        print("%-17s %6.1f dB  trim %+5.1f  peak %.2f  pressed %.2f  centre %5s Hz  L/R %s dB" % (name, float(rms), t, float(pk), float(hard), cen, bal))
    return dict(sorted(out.items()))
