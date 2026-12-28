"""Operatorz skin: the live parts on top of the rendered instrument.

    python tools/make_skin.py build/params.json skins --preview docs/skin-preview

The pages are 3D plates baked once with Blender (tools/panel_paint.py, then tools/render_plates.py -> tools/chassis/, checked in). This
script needs only Pillow and writes skins/ (TUI.json, Q-Links.json, PNGs):

  sliders    the plate holds the track; one film strip holds the cap
  read-outs  the plate holds green LCD glass; the live value is dark on it, and for a wave a small picture
  keys       cut from two bakes of the page, lamps off and lamps on: channel, operator, operator on/off, 32 voices, six tools
  displays   the algorithm diagrams (32 pictures), the operators' meters, the lamp bars of ENVELOPE and TOUCH, the voices' names

Six function keys, every page in vertical Q-Link columns (top knob = top control); the page lists and the parameter order come from
tools/panel.py, every position from tools/panel_geom.py. The previews show the program in build/demo.tsv (tools/probe.py --dump 0).
"""
import argparse, json, math, os, sys
from pathlib import Path
from PIL import Image, ImageDraw
here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
from gen_ui import Obj, obj, entry, component_definition as comp, action, knob_filmstrip_data, overlay_component, \
    knob_overlay_data, button_data, hit_button, dump_json
import art, panel, gc_mark                    # gc_mark: the Greasy.wtf mark is printed by panel_paint.py
import panel_geom as G

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path); ap.add_argument("out", type=Path); ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview):
    path.mkdir(parents=True, exist_ok=True)
P = json.loads(args.params.read_text())["params"]
assert len(P) >= len(panel.params) and all(p["name"] == q[1] for p, q in zip(P, panel.params)), "panel.py and the build disagree"
ID = dict(panel.ID)
BROWSER = {p["name"]: p for p in P}          # the file browser's keys and names come after the MPE settings
P = P[:len(panel.params)] + [None] * (len(P) - len(panel.params))
for pid, name in ([("br_r%d" % n, "File Row %d" % n) for n in range(1, 9)] + [("br_n%d" % n, "File Name %d" % n) for n in range(1, 9)]
                  + [("br_up", "Files Up"), ("br_prev", "Files Prev"), ("br_next", "Files Next"), ("br_load", "Files Load"), ("br_path", "Files Path")]):
    ID[pid] = BROWSER[name]["index"]
    P[ID[pid]] = BROWSER[name]
FILE_DEMO = ["> az01-internal-sd", "> Lexar", "> My FM Banks", "* brass.syx", "strings.sysex"]     # previews only, made up
CHASSIS = here / "chassis"
VALUE = (255, 122, 92)           # text on the big displays: behind red glass
LCDINK = G.LCDINK                 # a cell's value: dark on the green LCD
FOCUS = art.TEAL                  # a selected cell's outline
SLIDER_FRAMES = 101
VALUE_SIZE = 28
DEMO = [line.split("\t") for line in (here.parent / "build/demo.tsv").read_text(encoding="utf-8").splitlines()]
assert len(DEMO) == len(panel.params)
TEXT = [q[1] for q in DEMO]


def handle(i): return "Parameter %d" % i
def rect(*v): return " ".join(str(int(round(x))) for x in v)
def argb(c): return "ff%02x%02x%02x" % tuple(c[:3])


def norm(i):
    return float(DEMO[i][0]) if i < len(DEMO) else 0.0


assets = {}
defs = {"knob overlay": overlay_component("KnobOverlay", knob_overlay_data(False), "ff14161c")}
tabs, links, touch = [], [], []
ACTS = [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", "knob overlay"),
        action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]


def asset(name, make):
    if name not in assets:
        assets[name] = make()
    return name


def frame_of(name, frames, v):
    im = assets[name]
    h = im.height // frames
    f = min(frames - 1, max(0, int(round(v * (frames - 1)))))
    return im.crop((0, f * h, im.width, (f + 1) * h))


def value_label(col, size, just="left"):
    return obj(("version", 1), ("textStyle", obj(("version", 1), ("font", obj(("version", 1), ("name", "Titillium Web"),
               ("style", "SemiBold"), ("height", float(size)))), ("colour", argb(col)),
               ("justification", just + " verticallyCentred"), ("case", "Original"))), ("type", "Value"), ("handleName", "Data"))


def focus(w, h, col):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "10ffffff"), ("outlineColour", argb(col)),
                 ("backgroundInset", 1.), ("outlineThickness", 2.)), rect(0, 0, w, h), "No", "Show", "WhenFocussed")


def film(file, frames):
    return Obj([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file), ("numFrames", frames), ("handleName", "Data")])


def picture(name, file, frames, i, x, y):
    """A film strip that shows a parameter (no touch)."""
    im = assets[file]
    w, h = im.width, im.height // frames
    kids.append(entry(name, "Image", film(file, frames), rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(i))]))
    fg.alpha_composite(frame_of(file, frames, norm(i)), (int(x), int(y)))


def live_text(x, y, w, h, s, size, col, just="left"):
    """Preview only: roughly what the MPC's own value label will show."""
    ax = x if just == "left" else x + w if just == "right" else x + w / 2.0
    ImageDraw.Draw(fg).text((ax, y + h / 2), s, font=art.font(int(round(size * .72)), "bold"), fill=col,
                            anchor={"left": "l", "right": "r"}.get(just, "m") + "m")


def live(name, i, x, y, w, h, size=24, just="left", colour=VALUE, when=None, show=True):
    """A parameter's value as text on the big display (no touch)."""
    key = "live %d %d %d %s %s" % (w, h, size, just, argb(colour))
    if key not in defs:
        defs[key] = comp([], [entry("value", "Label", value_label(colour, size, just), rect(0, 0, w, h), "No", "Show", "Always")], "00000000",
                         ignore_mouse=True)
    kids.append(entry(name, key, obj(("version", 1), ("handleName", "Data")), rect(x, y, w, h), "No", "Hide" if when else "Show", "Always",
                      remap=[("Data", handle(i))], invalidating=[when] if when else None))
    if show:
        live_text(x, y, w, h, TEXT[i], size, colour, just)


def cell(i, q):
    """One data-entry slider with its live value: the whole cell selects its Q-Link column, the slider's own box moves it."""
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    p = G.parts(q)
    kx, ky = p["slider"]
    wx0, wy0, wx1, wy1 = p["window"]
    kind = G.ICONS.get(panel.params[i][0])
    file = asset("slider.png", lambda: art.slider_strip(SLIDER_FRAMES))
    sw, sh = G.SLIDER
    text_w = wx1 - wx0 - 14 - (48 if kind else 0)
    key = "cell %d %d %d" % (w, h, text_w)
    if key not in defs:
        defs[key] = comp(ACTS, [focus(w, h, FOCUS),
                                entry("knob", "Knob", knob_filmstrip_data(file, SLIDER_FRAMES),
                                      rect(kx - x0 - sw / 2, ky - y0 - sh / 2, sw, sh), "No", "Show", "Always"),
                                entry("value", "Label", value_label(LCDINK, VALUE_SIZE), rect(wx0 - x0 + 9, wy0 - y0, text_w, wy1 - wy0),
                                      "No", "Show", "Always")], "00000000")
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")), rect(x0, y0, w, h), "Yes", "Hide", "Always",
                      remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, w, h))
    live_text(wx0 + 9, wy0, text_w, wy1 - wy0, TEXT[i], VALUE_SIZE, LCDINK)
    fg.alpha_composite(frame_of(file, SLIDER_FRAMES, norm(i)), (int(kx - sw / 2), int(ky - sh / 2)))
    if kind:                                                    # a picture of the choice, at the right end of its read-out
        n = len(panel.params[i][7])
        file2 = asset("icon_%s.png" % kind, lambda: art.icons(kind, 36, LCDINK))
        picture(P[i]["name"] + " icon", file2, n, i, wx1 - assets[file2].width - 4, wy0 + (wy1 - wy0 - 36) // 2)


# ---- page plumbing -------------------------------------------------------------------------------------------
def begin(name):
    global bg, fg, kids
    bg = Image.open(CHASSIS / ("plate_%s.png" % G.slug(name))).convert("RGBA")
    assert bg.size == (G.W, G.H)
    fg = Image.new("RGBA", bg.size)
    kids = []


def qmap(groups):
    q = {13 + c - 4 * r: v for c, col in enumerate(groups) for r, v in enumerate(col)}
    return Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))


def finish(name, groups, boxes):
    num = len(tabs)
    _, key, sub = panel.TABS[num]
    assert panel.TABS[num][0] == name
    file = "page_%d.png" % num
    assets[file] = bg.convert("RGB")
    tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", key), ("fnKeySubIndex", sub),
                    ("componentDefinition", comp([], kids, "ff14161c", bg_image=file)), ("qlinkBoundsData", boxes)))
    links.append(obj(("Tab", key + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(groups))))
    im = bg.copy(); im.alpha_composite(fg)
    im.convert("RGB").save(args.preview / ("%02d-%s.png" % (num + 1, name)))
    d = ImageDraw.Draw(im)
    for b in boxes:
        x, y, w, h = map(int, b.split())
        d.rounded_rectangle((x, y, x + w, y + h), 6, outline=(60, 200, 110), width=2)
    im.convert("RGB").save(args.preview / ("%02d-%s (Q-Link frames).png" % (num + 1, name)))


LIT = {}


def lit_crop(name, box):
    if name not in LIT:
        LIT[name] = Image.open(CHASSIS / ("platelit_%s.png" % G.slug(name))).convert("RGBA")
    return LIT[name].crop(box)


def key(name, n):
    """One key, both looks cut from the two bakes: a few pixels more than the key, moved up by how far it stands out."""
    pid, val, many, (x0, y0, x1, y1), label, _ = G.keys(name)[n]
    i = ID[pid]
    b = (x0 - 2, y0 - 6, x1 + 2, y1 + 1)
    shared = pid in ("ech", "eop")                             # the header's keys lie in the same place on every page
    base = "key_%s_%s_%d" % ("head" if shared else G.slug(name), pid, val)
    on, off = asset(base + "_on.png", lambda: lit_crop(name, b)), asset(base + "_off.png", lambda: bg.crop(b))
    title = P[i]["name"] + ("" if many == 1 else " " + (label or str(val)))
    where = rect(b[0], b[1], b[2] - b[0], b[3] - b[1])
    kids.append(entry(title, "Button", button_data(on, off, val, many), where, "No", "Show", "Always", remap=[("Data", handle(i))]))
    lit = norm(i) > 0.5 if many == 1 else int(round(norm(i) * (many - 1))) == val
    if lit:
        fg.alpha_composite(assets[on], b[:2])
    if pid.startswith("br_r"):                                 # a row: its name on top, and the touch on top of that
        n = int(pid[4:]) - 1
        live("file %d" % n, ID["br_n%d" % (n + 1)], x0 + 16, y0, x1 - x0 - 24, y1 - y0, 28, "left", G.INK, show=False)
        if n < len(FILE_DEMO):
            live_text(x0 + 16, y0, x1 - x0 - 24, y1 - y0, FILE_DEMO[n], 28, G.INK)
        kids.append(hit_button(title + " touch", val, many, where, remap=[("Data", handle(i))]))
    if pid == "voice":                                         # its name on top, and the touch on top of that
        live("name %d" % val, ID["t%d" % val], x0 + 46, y0, x1 - x0 - 52, y1 - y0, 28, "left", G.INK)
        kids.append(hit_button(title + " touch", val, many, where, remap=[("Data", handle(i))]))
    touch.append((len(tabs), title, b[0], b[1], b[2] - b[0], b[3] - b[1]))


def window():
    """OPERATORZ: both channels, their voices, algorithms and what each operator is playing."""
    bg.alpha_composite(art.lanes(), G.LANES[0][:2])
    for n in range(2):
        q = G.lane(n)
        w, h = q["diagram"][2:]
        live("channel %s voice" % "AB"[n], ID["n" + "ab"[n]], *q["name"], 32)
        picture("channel %s algorithm" % "AB"[n], asset("algorithms.png", lambda: art.diagrams((w, h))), 32, ID["ab"[n] + "_alg"], *q["diagram"][:2])
        for k, at in enumerate(q["meters"]):
            picture("channel %s operator %d" % ("AB"[n], k + 1), asset("meter.png", lambda: art.column_strip(G.METER, panel.METER)), panel.METER + 1,
                    ID["m%s%d" % ("ab"[n], k + 1)], *at)


def algorithm():
    """ALGORITHM: the edited channel's voice and its diagram, large."""
    for n in range(2):
        live("voice name %s" % "AB"[n], ID["n" + "ab"[n]], *G.ALGO_NAME, 32, when="IndexedEnabling/%d/2/%s" % (n, handle(ID["ech"])), show=round(norm(ID["ech"])) == n)
    x, y, w, h = G.ALGO_PICTURE
    picture("algorithm", asset("algorithms_big.png", lambda: art.diagrams((w, h))), 32, ID["e_alg"], x, y)


def bars(name):
    im, at = art.bar_captions(name)
    bg.alpha_composite(im, at)
    file = asset("bar.png", lambda: art.column_strip(G.BAR, G.BAR_STEPS))
    for pid, x, y, number in G.BARS[name]["bars"]:
        picture(P[ID[pid]]["name"] + " bar", file, G.BAR_STEPS + 1, ID[pid], x, y)


def page(name):
    begin(name)
    if name == "OPERATORZ":
        window()
    if name == "ALGORITHM":
        algorithm()
    if name == "FILES":
        x0, y0, x1, y1 = G.PATH
        live("file path", ID["br_path"], x0 + 6, y0, x1 - x0 - 6, y1 - y0, 28, "left", G.INK, show=False)
        live_text(x0 + 6, y0, x1 - x0 - 6, y1 - y0, "Press LOAD: brass.syx", 28, G.INK)
    if name in G.BARS:
        bars(name)
    for n in range(len(G.keys(name))):
        key(name, n)
    groups, boxes = [], []
    for caption, (fx0, fy0, fx1, fy1), col in G.columns(name):
        for i, q in col:
            cell(i, q)
        groups.append([i for i, _ in col])
        boxes.append(rect(fx0 + 3, G.ROW0 - 3, fx1 - fx0 - 6, G.PITCH * (len(col) - 1) + G.CELL_H + 6))
    finish(name, groups, boxes)


for name in G.PAGES:
    page(name)
assets["hit_area.png"] = Image.new("RGBA", (8, 8))           # what hit_button shows: nothing
art.tile_art().save(args.params.parent / "tile_art.png")

# The 16 knobs in the MPC's Program mode: the two channels, the performance offsets, the edited voice, the output.
PROGRAM_MODE = [["mode", "balance", "detune", "link"], ["bright", "matk", "mdec", "mrel"],
                ["e_alg", "e_fb", "e_lspeed", "e_fcut"], ["chorus", "dmix", "rmix", "volume"]]

# ---- checks ---------------------------------------------------------------------------------------------------
for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]; tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on page %d: %s / %s" % (ta + 1, na, nb))
placed = {n for _, n, *_ in touch}
missing = [p[1] for i, p in enumerate(panel.params[:panel.CH0]) if p[1] not in placed and i not in panel.HIDDEN and i not in panel.TOUCHED]
assert not missing, "not on any page: %s" % missing
assert len(tabs) == len(panel.TABS)

total = 0
for name, im in assets.items():
    im.save(args.out / name, optimize=True)
    if not name.startswith("page_"):
        total += im.width * im.height * 4
print("skin: %d images, film strips and pictures unpack to %.1f MB (pages %.1f MB)" %
      (len(assets), total / 1e6, len(tabs) * 1280 * 628 * 4 / 1e6))
strings = [obj(("key", handle(p["index"])), ("value", p["choices"])) for p in P[:len(panel.params)] if p["choices"] and panel.params[p["index"]][6] == "choice"]
strings.append(obj(("key", handle(ID["voice"])), ("value", ["-"] + [str(n) for n in range(1, 33)])))     # the 32 keys need the list of values
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(("version", 1), ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions",
          [obj(("key", k), ("value", v)) for k, v in defs.items()]))), ("replacementStrings", strings), ("info", info), ("tabs", tabs))
q = obj(("version", 4), ("info", info), ("Screen Mode Q-Links", obj(("version", 4), ("map", links))),
        ("Program Mode Q-Links", qmap([[ID[k] for k in col] for col in PROGRAM_MODE])))
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf8")
