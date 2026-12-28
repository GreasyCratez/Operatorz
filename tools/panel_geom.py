"""panel_geom.py - where everything sits on Operatorz's twelve pages, in final screen pixels (1280 x 628).

The print painter (panel_paint.py), the Blender bake (render_plates.py) and the skin (make_skin.py) all read this one file, so
the art, the hardware and the touch areas cannot drift apart. It needs only panel.py (the parameter contract).

The bake's camera is orthographic and tilted TILT degrees, so a rectangle on the panel stays a rectangle on the screen and a
point of the panel's top lands exactly where it is written here. Things that stand up shift upwards by height * sin(TILT) * PPU.

The instrument: a stage flagship of 1983. A near-black brown panel with cream print and teal section tabs between two rosewood
cheeks; every value glows red on black glass; big keys with lamps in them pick the channel (A teal, B amber) and the operator.
"""
import math

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))    # a circle on the panel is this much flatter on the screen
ST = math.sin(math.radians(TILT))
PANEL_Z = 0.42                    # top of the panel over the chassis
CHEEK = 36                        # each wooden cheek, in screen pixels
SLIDER = (56, 104)                # a data-entry slider's touch box and film frame
TRAVEL = 78                       # how far the middle of its cap moves
CAPSIZE = (42, 22)
KEY_Z = 0.045                     # a membrane button stands out very little

# colours shared by print, bake and skin
PANEL = (38, 32, 30)
GLASS = (13, 12, 13)              # the smoked strip across the top
INK = (236, 233, 224)
SOFT = (206, 198, 186)
RULE = (132, 122, 114)
TEAL = (74, 198, 182)
AMBER = (255, 178, 74)
TABINK = (14, 20, 22)
RED = (255, 72, 52)               # a lit LED
DARK = (62, 20, 16)               # a segment that is off
LCD = (158, 184, 98)              # the green liquid-crystal read-outs
LCDINK = (20, 34, 14)
BLUE, BLUE_LIT = (48, 72, 122), (38, 106, 214)        # membrane buttons, at rest and lit
LOAD = (146, 78, 20)                 # the FILES page's LOAD key at rest
GREEN = (38, 98, 86)
BROWN = (104, 74, 54)
KEYWALL = (30, 27, 27)

HEADER_Y = 32                     # centre line of the header print
COL_TOP, COL_BOT = 64, 620        # a column's printed frame
TAB_H = 26                        # its header tab
ROW0, PITCH, CELL_H = 98, 129, 124
WIN_H = 42                        # a read-out's glass

LIVE_PAGES = ("OPERATORZ", "ALGORITHM")          # the pages with the big display on the left
PAGES = [t[0] for t in panel.TABS]


def slug(page):
    return page.lower().replace(" ", "")


def columns_x(page):
    """(x of the first column, column width, gap)."""
    return (470, 250, 8) if page in LIVE_PAGES else (44, 292, 8)


def cell_rect(page, c, r):
    x0, w, gap = columns_x(page)
    x = x0 + (w + gap) * c
    return (x + 5, ROW0 + PITCH * r, x + w - 5, ROW0 + PITCH * r + CELL_H)


def parts(cell):
    """Where a cell's parts are: knob centre on the panel, the name's left-middle point, the read-out's glass."""
    x0, y0, x1, y1 = cell
    return dict(slider=(x0 + 50, y0 + 62), name=(x0 + 104, y0 + 36), window=(x0 + 100, y0 + 56, x1 - 5, y0 + 56 + WIN_H))


# ---- the big display -----------------------------------------------------------------------------------------------------------
LIVE_FRAME = (44, COL_TOP, 462, COL_BOT)
LIVE_TITLE = {"OPERATORZ": "TWO CHANNELS", "ALGORITHM": "WHO BENDS WHOM"}
DIAGRAM = (276, 184)                      # one algorithm in the strip
METER = (14, 150)                         # one operator's lamp column: panel.METER segments
LANES = [(60, 100, 446, 350), (60, 358, 446, 606)]             # OPERATORZ: channel A's glass, channel B's


def lane(n):
    x0, y0, x1, y1 = LANES[n]
    return dict(chip=(x0 + 10, y0 + 10, 34), name=(x0 + 54, y0 + 8, 316, 38), diagram=(x0 + 10, y0 + 56, 248, 166),
                meters=[(x0 + 270 + 19 * k, y0 + 60) for k in range(6)], numbers=y0 + 226)


ALGO_GLASS = (60, 100, 446, 470)
ALGO_NAME = (72, 106, 360, 38)
ALGO_PICTURE = (69, 152, 368, 245)
OPKEYS = [(60 + 65 * k, 526, 121 + 65 * k, 590) for k in range(6)]       # ALGORITHM: operators on and off
OPKEYS_LABEL = (253, 502)

# ---- lamp bars: ENVELOPE's eight and TOUCH's six ----------------------------------------------------------------------------------
BAR = (44, 164)
BAR_STEPS = 16
BARS = {
    "ENVELOPE": dict(frame=(944, COL_TOP, 1236, COL_BOT), title="SHAPE",
                     glasses=[(960, 100, 1220, 344), (960, 356, 1220, 606)],
                     captions=[("RATES", 1090, 121), ("LEVELS", 1090, 377)],
                     bars=[("o_r%d" % (k + 1), 972 + 64 * k, 138, str(k + 1)) for k in range(4)] + [("o_l%d" % (k + 1), 972 + 64 * k, 394, str(k + 1)) for k in range(4)]),
    "TOUCH": dict(frame=(944, COL_TOP, 1236, COL_BOT), title="WHAT A PRESS LIFTS",
                  glasses=[(960, 100, 1220, 540)], captions=[("OPERATORS", 1090, 122)],
                  bars=[("x%d_touch" % (k + 1), 974 + 80 * (k % 3), 140 + 198 * (k // 3), str(k + 1)) for k in range(6)]),
}

# ---- keys ----------------------------------------------------------------------------------------------------------------------------
CHANNEL_PAGES = ("VOICES", "FILES", "ALGORITHM", "MIX", "OPERATOR", "ENVELOPE", "LFO", "FILTER", "CONTROL", "TOUCH", "SETUP")
OPERATOR_PAGES = ("OPERATOR", "ENVELOPE", "SETUP")
HEAD_KEYS = 458                           # x of the header's first key
GRID = (344, COL_TOP, 1236, COL_BOT)      # VOICES: 32 names
PATH = (356, 100, 840, 148)               # FILES: where the browser is, then its four keys and eight rows
FILE_KEYS = [("br_up", "UP", 852, 936), ("br_prev", "<", 948, 1012), ("br_next", ">", 1024, 1088), ("br_load", "LOAD", 1100, 1224)]     # x from, to


def keys(page):
    """[(parameter, which value it stands for, of how many, rectangle, label, lamp colour)]; how many = 1: an on/off or action key."""
    out = []
    if page in CHANNEL_PAGES:
        out += [("ech", k, 2, (HEAD_KEYS + 66 * k, 8, HEAD_KEYS + 58 + 66 * k, 54), "AB"[k], (TEAL, AMBER)[k]) for k in range(2)]
    if page in OPERATOR_PAGES:
        x = HEAD_KEYS + 66 * 2 + 16
        out += [("eop", k, 6, (x + 60 * k, 8, x + 52 + 60 * k, 54), str(k + 1), RED) for k in range(6)]
    if page == "ALGORITHM":
        out += [("x%d_on" % (k + 1), 1, 1, q, str(k + 1), RED) for k, q in enumerate(OPKEYS)]
    if page == "VOICES":
        for n in range(32):
            c, r = divmod(n, 8)
            x, y = GRID[0] + 10 + 219 * c, GRID[1] + 34 + 65 * r
            out.append(("voice", n + 1, 33, (x, y, x + 214 if c < 3 else x + 214, y + 57), "", TEAL))
    if page == "FILES":
        out += [("br_r%d" % (n + 1), 1, 1, (356, 162 + 57 * n, 1224, 212 + 57 * n), "", TEAL) for n in range(8)]
        out += [(pid, 1, 1, (xa, 100, xb, 148), label, AMBER) for pid, label, xa, xb in FILE_KEYS]
    if page == "SETUP":
        out += [(pid, 1, 1, (960, 100 + 86 * k, 1220, 172 + 86 * k), label, AMBER) for k, (pid, label) in enumerate(panel.KEYS)]
    return out


FRAMES = {"FILES": [(GRID, "DRIVES AND FILES")], "VOICES": [(GRID, "VOICES")], "SETUP": [((944, COL_TOP, 1236, COL_BOT), "TOOLS")]}

# ---- what is on each page --------------------------------------------------------------------------------------------------------------
SUBTITLE = {"OPERATORZ": "two six-operator synthesizers under one keyboard", "FX": "after both channels: chorus, delay, reverb and tone"}
NOTES = {     # page: [(x, first line's y, lines)]
    "TOUCH": [(358, 512, ["Press a held key harder:", "each operator rises by its", "own depth. Up fast, down", "at Decay."])],
}
MPE_AT = (660, 540)                       # TOUCH: the button that opens the MPE page (mpe_ui.json)
PREFIX = ("Pitch ", "Filter ", "Chorus ", "Delay ", "Reverb ", "LFO ", "Op ", "Porta ", "Stack ")
NAMES = {"mode": "KEY MODE", "link": "LINK B > A", "conv": "CONVERTER", "notes": "POLYPHONY", "fxmix": "EFFECTS", "bank": "BANK", "detune": "DETUNE",
         "chorus": "CHORUS", "dmix": "DELAY", "rmix": "REVERB", "linkto": "LINK INTO", "e_osync": "OSC SYNC", "e_lpmd": "PITCH", "e_lamd": "AMP", "e_lpms": "PITCH SENS",
         "e_ftype": "TYPE", "e_fcut": "CUTOFF", "e_fres": "RESONANCE", "e_stack": "STACK", "e_atten": "OUTPUT", "e_ksus": "SUST. PEDAL", "e_ktot": "TOTAL", "e_src": "MIDI SOURCE",
         "e_lsync": "KEY SYNC", "amount": "MUTATE", "opto": "COPY OP TO", "o_on": "ON", "o_rs": "RATE SCALE", "e_fpress": "KEY TOUCH", "tune": "TUNE", "dtime": "TIME", "e_ptime": "TIME", "chdepth": "DEPTH", "e_kdec": "DECAY", "e_krel": "RELEASE"}
ICONS = {"e_lwave": "lwave", "o_wave": "wave"}


def short(i):
    """A cell's printed name drops the column's own word: 'Filter Attack' under ENVELOPE reads 'ATTACK'."""
    if panel.params[i][0] in NAMES:
        return NAMES[panel.params[i][0]]
    n = panel.params[i][1].replace(" Touch Depth", " Depth")
    for pre in PREFIX:
        if n.startswith(pre) and len(n) > len(pre):
            n = n[len(pre):]
            break
    return n.upper()


def columns(page):
    """[(caption, frame rectangle, [(parameter index, cell rectangle)])] for a page's Q-Link columns."""
    x0, w, gap = columns_x(page)
    out = []
    for c, (caption, ids) in enumerate(panel.pages[page]):
        x = x0 + (w + gap) * c
        out.append((caption, (x, COL_TOP, x + w, COL_BOT), [(i, cell_rect(page, c, r)) for r, i in enumerate(ids)]))
    return out


def cells(page):
    """Every knob cell of a page: (parameter index, cell rectangle)."""
    return [q for _, _, col in columns(page) for q in col]


def glasses(page):
    return LANES if page == "OPERATORZ" else [ALGO_GLASS] if page == "ALGORITHM" else BARS[page]["glasses"] if page in BARS else []
