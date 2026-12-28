"""panel_paint.py - the silk-screen print on Operatorz's panel, one picture per page, drawn from code.

    python tools/panel_paint.py          writes tools/chassis/print_<page>.png and lit_<page>.png (3 x screen pixels)

White ink on a dark brown panel with bracketed sections and a smoked glass strip: the Greasy.wtf mark and the OPERATORZ wordmark in the header, a thin
frame with a tab round every Q-Link column, scale marks round every knob, the names, the notes, and the keys' faces: dark at
rest, and once more with their lamps on. Original lettering and layout; no maker's marks but our own.
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
OUT = os.path.join(HERE, "chassis")
INK, SOFT, RULE = G.INK, G.SOFT, G.RULE


def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(os.path.join(HERE, "fonts", name), int(round(size * S)))


def text(d, x, y, s, size, fill=INK, anchor="lm", track=0.0, kind="semi"):
    """Text at screen pixel x, y. Returns its width in screen pixels."""
    f = font(size, kind)
    if not track:
        d.text((x * S, y * S), s, font=f, fill=fill, anchor=anchor)
        return f.getlength(s) / S
    w = sum(f.getlength(c) for c in s) / S + track * (len(s) - 1)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def frame(d, box, title):
    """A printed section: its name, then a white bracket to the column's end, with short ticks turned down."""
    x0, y0, x1, y1 = box
    mid = y0 + G.TAB_H / 2.0
    w = text(d, x0 + 14, mid, title, 20, INK, "lm", 2.0)
    for pts in ([(x0 + 2, mid + 11), (x0 + 2, mid), (x0 + 9, mid)], [(x0 + w + 22, mid), (x1 - 3, mid), (x1 - 3, mid + 11)]):
        d.line([(x * S, y * S) for x, y in pts], fill=INK, width=int(1.8 * S))
    d.line([(x0 + 2) * S, y1 * S, (x1 - 3) * S, y1 * S], fill=RULE, width=int(1.2 * S))


def scale(d, x, y, bipolar, steps=0):
    """Marks on both sides of a slider's track: eleven (ends and middle longer), or one per choice of a short list."""
    n = steps if 2 <= steps <= 9 else 11
    for i in range(n):
        yy = y + G.TRAVEL / 2.0 - G.TRAVEL * i / (n - 1.0)
        major = i in (0, n - 1) or (n % 2 == 1 and i == n // 2) or n == steps
        col = G.AMBER if bipolar and n % 2 == 1 and i == n // 2 else INK if major else RULE
        for side in (-1, 1):
            a, b = x + side * 24, x + side * (33 if major else 29)
            d.line([(a * S, yy * S), (b * S, yy * S)], fill=col, width=int((2.0 if major else 1.4) * S))


def header(im, d, page):
    d.rectangle([G.CHEEK * S, 4 * S, (G.W - G.CHEEK) * S, 60 * S], fill=G.GLASS)
    for y in (4.5, 60):
        d.line([G.CHEEK * S, y * S, (G.W - G.CHEEK) * S, y * S], fill=(96, 90, 86), width=int(1.4 * S))
    gc_mark.stamp(im, 54 * S, int((G.HEADER_Y - 100 / gc_mark.ASPECT / 2) * S), 100 * S, INK)
    w = text(d, 178, G.HEADER_Y - 1, "OPERATORZ", 30, INK, "lm", 4.2, "black")
    d.rectangle([166 * S, (G.HEADER_Y - 22) * S, (190 + w) * S, (G.HEADER_Y + 21) * S], outline=INK, width=int(2.2 * S))
    x = 190 + w
    w = text(d, G.W - 54, G.HEADER_Y, "MAIN" if page == "OPERATORZ" else page, 22, INK, "rm", 3.2)
    d.ellipse([(G.W - 54 - w - 26) * S, (G.HEADER_Y - 6) * S, (G.W - 54 - w - 14) * S, (G.HEADER_Y + 6) * S], fill=G.RED)
    if page in G.SUBTITLE:
        text(d, x + 24, G.HEADER_Y, G.SUBTITLE[page], 22, SOFT, "lm", 0.4, "medium")
    else:
        assert x < G.HEAD_KEYS - 8, x
        assert all(q[3][2] < G.W - 54 - w - 34 for q in G.keys(page) if q[3][1] < 50), "header keys meet the page name on " + page


def key_faces(im, page, lit):
    """What is printed on the membrane buttons: blue for voices, green for channels and tools, brown for operators."""
    d = ImageDraw.Draw(im)
    for pid, val, many, (x0, y0, x1, y1), label, colour in G.keys(page):
        voice = pid == "voice"
        row = pid.startswith("br_r")
        rest = G.BLUE if voice or row else G.LOAD if pid == "br_load" else G.GREEN if pid == "ech" or pid.startswith(("k", "br_")) else G.BROWN
        face = (G.BLUE_LIT if voice or row else colour) if lit else rest
        d.rectangle([(x0 - 6) * S, (y0 - 6) * S, (x1 + 6) * S, (y1 + 6) * S], fill=face)
        d.rounded_rectangle([(x0 + 3) * S, (y0 + 3) * S, (x1 - 3) * S, (y1 - 3) * S], radius=4 * S,
                            outline=tuple(min(255, c + 56) for c in face), width=int(1.3 * S))
        if voice:
            text(d, x0 + 24, (y0 + y1) / 2.0, str(val), 22, (184, 208, 255) if not lit else (255, 255, 255), "mm")
        else:
            text(d, (x0 + x1) / 2.0, (y0 + y1) / 2.0, label, 26 if len(label) < 3 else 24, G.TABINK if lit else INK, "mm", 1.2 if len(label) > 2 else 0)
    return im


def paint(page):
    im = Image.new("RGB", (G.W * S, G.H * S), G.PANEL)
    d = ImageDraw.Draw(im)
    header(im, d, page)
    for caption, box, _ in G.columns(page):
        frame(d, box, caption)
    if page in G.LIVE_PAGES:
        frame(d, G.LIVE_FRAME, G.LIVE_TITLE[page])
    for box, title in G.FRAMES.get(page, []):
        frame(d, box, title)
    if page in G.BARS:
        frame(d, G.BARS[page]["frame"], G.BARS[page]["title"])
    if page == "ALGORITHM":
        text(d, *G.OPKEYS_LABEL, "OPERATORS ON AND OFF", 22, INK, "mm", 1.5)
    for i, cell in G.cells(page):
        p = G.parts(cell)
        par = panel.params[i]
        steps = len(par[7]) if par[6] == "choice" else par[4] - par[3] + 1 if par[6] == "int" else 0
        scale(d, p["slider"][0], p["slider"][1], par[3] == -par[4], steps)
        nx = p["name"][0]
        assert nx + text(d, nx, p["name"][1], G.short(i), 22, INK, "lm", 1.2) <= cell[2] + 1, "name too wide: " + G.short(i)
    for x, y, lines in G.NOTES.get(page, []):
        for n, line in enumerate(lines):
            text(d, x, y + 29 * n, line, 22, SOFT, "lm", 0.2, "medium")
    if G.keys(page):
        key_faces(im.copy(), page, True).save(os.path.join(OUT, "lit_%s.png" % G.slug(page)))
        key_faces(im, page, False)
    im.save(os.path.join(OUT, "print_%s.png" % G.slug(page)))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for page in G.PAGES:
        paint(page)
    print("print: %d pages" % len(G.PAGES))
