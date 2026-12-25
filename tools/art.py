"""Operatorz artwork that is not part of the rendered panel, drawn from code (Pillow).

What glows behind the black glass: the 32 algorithm diagrams (worked out from panel.algorithm, the same table the engine uses), the
operators' meters, the lamp bars of ENVELOPE and TOUCH and the small pictures of the waves. Also the Sounds mode tile's background.
The panel itself is tools/panel_paint.py + tools/render_plates.py. Red is the read-outs' colour; teal is channel A, amber channel B.
"""
import math
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

import panel
import panel_geom as G

HERE = Path(__file__).resolve().parent
RED, DARK, TEAL, AMBER = G.RED, G.DARK, G.TEAL, G.AMBER


@lru_cache(None)
def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(str(HERE / "fonts" / name), int(size))


def strip(frames):
    w, h = frames[0].size
    im = Image.new("RGBA", (w, h * len(frames)))
    for i, f in enumerate(frames):
        im.paste(f, (0, i * h))
    return im


def canvas(size, s=4):
    im = Image.new("RGBA", (size[0] * s, size[1] * s))
    return im, ImageDraw.Draw(im), s


def small(im, size):
    return im.resize(size, Image.LANCZOS)


# ---- the algorithms ---------------------------------------------------------------------------------------------------------------
@lru_cache(None)
def layout(n):
    """Where the six operators of algorithm n stand: {operator: (column, row)}; row 0 = the carriers, at the bottom."""
    carriers, wires, _ = panel.algorithm(n)
    into = {o: [m for m, t in wires if t == o] for o in range(1, 7)}
    out = {o: [t for m, t in wires if m == o] for o in range(1, 7)}
    row = {}

    def height(o):
        if o not in row:
            row[o] = 0 if o in carriers else 1 + max(height(t) for t in out[o])
        return row[o]
    col, cursor = {}, [0.0]

    def place(o):
        own = [m for m in into[o] if len(out[m]) == 1]
        for m in own:
            place(m)
        if own:
            col[o] = sum(col[m] for m in own) / len(own)
        else:
            col[o] = cursor[0]
            cursor[0] += 1
    for c in carriers:
        place(c)
    for o in range(1, 7):
        height(o)
        if o not in col:                                                   # one operator bending several
            col[o] = sum(col[t] for t in out[o]) / len(out[o])
    assert len({(round(col[o], 2), row[o]) for o in col}) == 6, "algorithm %d: two operators in one place" % n
    return {o: (col[o], row[o]) for o in col}


def diagram(n, size):
    """Carriers filled, modulators in outline, feedback as a loop on the right of its operator."""
    w, h = size
    carriers, wires, (fb_from, fb_to) = panel.algorithm(n)
    at = layout(n)
    im, d, s = canvas(size)
    k = h / 184.0
    bw, bh = 34 * k, 28 * k
    cols, rows = max(c for c, _ in at.values()) + 1, max(r for _, r in at.values()) + 1
    dx = min(62 * k, (w - 30 * k) / max(cols, 1))
    dy = 41 * k
    x0, base = w / 2.0 - (cols - 1) * dx / 2.0 - 4 * k, h - 27 * k - (4 - rows) * dy * 0.32
    pos = {o: (x0 + c * dx, base - r * dy) for o, (c, r) in at.items()}
    line = max(2, int(2.6 * k * s))

    def path(*pts):
        d.line([(x * s, y * s) for x, y in pts], fill=RED + (255,), width=line, joint="curve")
    for m, t in wires:
        (ax, ay), (bx, by) = pos[m], pos[t]
        mid = by - dy / 2.0 - 0.5 * k                                      # down, across just above the target, down
        path((ax, ay), (ax, mid), (bx, mid), (bx, by))
    low = base + bh / 2.0 + 9 * k                                          # the carriers' common rail: out
    xs = [pos[c][0] for c in carriers]
    for c in carriers:
        path((pos[c][0], pos[c][1]), (pos[c][0], low))
    path((min(xs) - bw / 2.0, low), (max(xs) + bw / 2.0, low))
    (ax, ay), (bx, by) = pos[fb_from], pos[fb_to]                          # feedback: out below, round the right, in above
    r = max(ax, bx) + bw / 2.0 + 9 * k
    top, bot = by - bh / 2.0 - 7 * k, ay + (bh / 2.0 + 5 * k)
    path((ax, ay), (ax, bot), (r, bot), (r, top), (bx, top), (bx, by))
    f = font(23 * k * s, "bold")
    for o, (x, y) in pos.items():
        box = [(x - bw / 2) * s, (y - bh / 2) * s, (x + bw / 2) * s, (y + bh / 2) * s]
        carrier = o in carriers
        d.rounded_rectangle(box, radius=5 * k * s, fill=(RED if carrier else (34, 10, 8)) + (255,), outline=RED + (255,), width=line)
        d.text((x * s, (y - 0.5 * k) * s), str(o), font=f, fill=((30, 8, 6) if carrier else (255, 190, 172)) + (255,), anchor="mm")
    for x, y in ((x - bw / 2, y - bh / 2) for x, y in pos.values()):
        assert x >= 0 and y >= 0 and x + bw <= w, "algorithm %d does not fit" % n
    assert r + 2 * k <= w and top >= 0 and low + 2 * k <= h, "algorithm %d: a wire leaves the picture" % n
    return small(im, size)


def diagrams(size):
    return strip([diagram(n + 1, size) for n in range(32)])


# ---- lamps --------------------------------------------------------------------------------------------------------------------------
def column_strip(size, steps, gap=3):
    """A column of segments, lit from the bottom: steps + 1 pictures."""
    w, h = size
    frames = []
    for f in range(steps + 1):
        im, d, s = canvas(size)
        for k in range(steps):
            y1 = h - k * h / float(steps)
            y0 = y1 - h / float(steps) + gap
            d.rounded_rectangle([0, y0 * s, w * s - 1, y1 * s - 1], radius=2 * s, fill=(RED if k < f else DARK) + (255,))
        frames.append(small(im, size))
    return strip(frames)


def lanes():
    """OPERATORZ: what is written on the two panes and never changes, as one picture over both."""
    x0, y0, x1, y1 = G.LANES[0][0], G.LANES[0][1], G.LANES[1][2], G.LANES[1][3]
    im, d, s = canvas((x1 - x0, y1 - y0), 3)
    for n in range(2):
        q = G.lane(n)
        x, y, size = q["chip"]
        x, y = x - x0, y - y0
        d.rounded_rectangle([x * s, y * s, (x + size) * s, (y + size) * s], radius=6 * s, fill=(TEAL, AMBER)[n] + (255,))
        d.text(((x + size / 2.0) * s, (y + size / 2.0 - 0.5) * s), "AB"[n], font=font(27 * s, "bold"), fill=G.TABINK + (255,), anchor="mm")
        for k, (mx, my) in enumerate(q["meters"]):
            d.text(((mx - x0 + G.METER[0] / 2.0) * s, (q["numbers"] - y0) * s), str(k + 1), font=font(22 * s), fill=(226, 150, 134, 255), anchor="mm")
    return small(im, (x1 - x0, y1 - y0))


def bar_captions(page):
    """Words and numbers on a page of lamp bars, as one picture over its panes."""
    b = G.BARS[page]
    x0, y0, x1, y1 = b["glasses"][0][0], b["glasses"][0][1], b["glasses"][-1][2], b["glasses"][-1][3]
    im, d, s = canvas((x1 - x0, y1 - y0), 3)
    for word, x, y in b["captions"]:
        d.text(((x - x0) * s, (y - y0) * s), word, font=font(22 * s), fill=(226, 150, 134, 255), anchor="mm")
    for _, x, y, number in b["bars"]:
        d.text(((x - x0 + G.BAR[0] / 2.0) * s, (y - y0 + G.BAR[1] + 15) * s), number, font=font(22 * s), fill=(255, 190, 172, 255), anchor="mm")
    return small(im, (x1 - x0, y1 - y0)), (x0, y0)


# ---- small pictures of the choices --------------------------------------------------------------------------------------------------
def slider_strip(frames):
    """The data-entry slider's cap, from the bottom of its travel to the top: frames pictures."""
    w, h = G.SLIDER
    cw, ch = G.CAPSIZE
    out = []
    for f in range(frames):
        im, d, s = canvas(G.SLIDER)
        x, y = (w - cw) / 2.0, h / 2.0 + G.TRAVEL / 2.0 - G.TRAVEL * f / (frames - 1.0) - ch / 2.0
        d.rounded_rectangle([(x + 2) * s, (y + 5) * s, (x + cw + 2) * s, (y + ch + 5) * s], radius=3 * s, fill=(0, 0, 0, 120))
        d.rounded_rectangle([x * s, y * s, (x + cw) * s, (y + ch) * s], radius=3 * s, fill=(30, 29, 31, 255), outline=(112, 108, 108, 255), width=s)
        d.rectangle([(x + 2) * s, (y + 2) * s, (x + cw - 2) * s, (y + 6) * s], fill=(74, 72, 76, 255))
        d.rectangle([(x + 2) * s, (y + ch / 2.0 - 1.5) * s, (x + cw - 2) * s, (y + ch / 2.0 + 1.5) * s], fill=(246, 244, 236, 255))
        out.append(small(im, G.SLIDER))
    return strip(out)


def curve_icon(ys, size, colour, steps=False):
    s = 4
    im = Image.new("RGBA", (size * s, size * s))
    d = ImageDraw.Draw(im)
    n, pad = len(ys), 6 * s
    pts = [(pad + i * (size * s - 2 * pad) / (n - 1), size * s / 2 - y * (size * s / 2 - pad)) for i, y in enumerate(ys)]
    if steps:
        pts = [q for a, b in zip(pts, pts[1:]) for q in (a, (b[0], a[1]))] + [pts[-1]]
    d.line(pts, fill=colour + (255,), width=int(2.4 * s), joint="curve")
    return im.resize((size, size), Image.LANCZOS)


def icons(kind, size, colour):
    """A film strip of pictures, one per choice."""
    m = 64
    t = [i / float(m) for i in range(m + 1)]
    sin = lambda p: math.sin(2 * math.pi * p)
    if kind == "lwave":
        f = [curve_icon(ys, size, colour) for ys in (
            [4 * p if p < 0.25 else 2 - 4 * p if p < 0.75 else 4 * p - 4 for p in t], [1 - 2 * p for p in t[:-1]] + [-1, 1], [2 * p - 1 for p in t[:-1]] + [1, -1],
            [1 if p < 0.5 else -1 for p in t], [sin(p) for p in t])]
        f.append(curve_icon([0.3, -0.7, 0.9, -0.2, 0.6, -0.9, -0.9], size, colour, steps=True))
    else:
        sq = lambda x: x * abs(x)
        half = lambda p: sin(p) if p < 0.5 else 0.0
        dbl = lambda p: sin(2 * p) if p < 0.5 else 0.0
        hump = lambda p: abs(sin(2 * p)) if p < 0.5 else 0.0
        f = [curve_icon([g(p) for p in t], size, colour) for g in (
            sin, lambda p: sq(sin(p)), half, lambda p: sq(half(p)), dbl, lambda p: sq(dbl(p)), hump, lambda p: sq(hump(p)))]
    return strip(f)


# ---- the Sounds mode tile --------------------------------------------------------------------------------------------------------------
def tile_art(w=810, h=330):
    """Background for the Sounds mode tile: twelve operators' lamps glowing behind black glass, A's side teal, B's amber, rosewood round it."""
    s = 2
    big = Image.new("RGB", (w * s, h * s), (92, 34, 22))
    d = ImageDraw.Draw(big)
    for k in range(w * s):
        t = 0.5 + 0.5 * math.sin(k * 0.24 + 2.2 * math.sin(k * 0.07))
        d.line([k, 0, k, h * s], fill=tuple(int(a + (b - a) * t) for a, b in zip((84, 26, 18), (160, 62, 38))))
    d.rounded_rectangle([30 * s, 18 * s, (w - 30) * s, (h - 18) * s], radius=14 * s, fill=(14, 5, 4))
    pitch, high = (w - 84) / 12.0, (7, 4, 6, 3, 5, 6, 6, 5, 3, 6, 4, 7)
    for k, lit in enumerate(high):
        x = 42 + k * pitch
        for r in range(8):
            y = h - 34 - (r + 1) * 33
            tip = TEAL if k < 6 else AMBER
            d.rounded_rectangle([(x + 5) * s, y * s, (x + pitch - 5) * s, (y + 26) * s], radius=4 * s,
                                fill=tip if r == lit - 1 else RED if r < lit else (52, 16, 12))
    return big.resize((w, h), Image.LANCZOS)
