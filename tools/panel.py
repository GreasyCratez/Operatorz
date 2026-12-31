"""The one contract of Operatorz: the parameter list (order and ids are permanent once released), which page and Q-Link
column each control is on, and src/oz_params.h for the engine. tools/make_skin.py imports it to draw the skin.

    python tools/panel.py        writes src/oz_params.h and refreshes plugin.json

The list, in order:
  global   the master controls, how the two channels are combined, effects, tools
  edit     what the voice pages show: ONE channel and ONE operator of it (picked with Channel and Operator)
  A, B     the two channels' real settings: 199 each. The plugin copies between them and the edit set.
  display  what the plugin shows (names, meters); never automated
  MPE      appended by enableMpe()
"""
import json
import pathlib

VERSION = "0.2.7"
UID = "Oprz"
DESCRIPTION = (
    "Two complete six-operator FM synthesizers under one keyboard, played alone, layered or split, in the manner of the 1983 flagship: 32 "
    "algorithms, four-rate envelopes, keyboard scaling, and key pressure that reaches each operator by its own amount. Beyond the original: "
    "Link sends one synthesizer into the other for twelve-operator stacks, eight operator waves, a filter and stacked voices per channel, "
    "Mutate, chorus, delay and reverb, MPE. It opens 32-voice FM bank files (.syx) from your drive. 64 voices, 64 performances."
)
root = pathlib.Path(__file__).resolve().parents[1]

OFFON = ["Off", "On"]
MODES = ["Single A", "Single B", "Dual", "Split"]
WAVES = ["Sine", "Squared", "Half", "Half Sq", "Double", "Dbl Sq", "Humps", "Hump Sq"]
OPMODES = ["Ratio", "Fixed"]
CURVES = ["-Lin", "-Exp", "+Exp", "+Lin"]
LWAVES = ["Triangle", "Saw Down", "Saw Up", "Square", "Sine", "S + Hold"]
ASSIGNS = ["Off", "Pitch", "Amp", "Pch+Amp", "EG", "Pch+EG", "Amp+EG", "All"]
PORTAS = ["Retain", "Follow", "Fingered", "Full Time"]
GLISS = ["Smooth", "Steps"]
FILTERS = ["Off", "Low 12", "Low 24", "Band", "High"]
SOURCES = ["All"] + ["Ch %d" % n for n in range(1, 17)]
CONVS = ["Clean", "12 Bit", "8 Bit"]
QUALITY = ["Classic", "Fine 2x"]
LINKTO = ["Tops", "Carriers", "All Ops"]
NOTES = ["8 Notes", "12 Notes", "16 Notes", "24 Notes", "32 Notes"]
TIMES = ["1/16", "1/8 T", "1/8", "1/8 D", "1/4", "1/4 D", "1/2"]
MAXBANK = 199

params = []          # (id, name, default, lo, hi, unit, kind, choices, decimals)


def add(pid, name, val, lo=0, hi=99, unit="", kind="int", choices=None, dec=0):
    params.append((pid, name, val, lo, hi, unit, kind, choices, dec))


def choice(pid, name, opts, index=0):
    add(pid, name, index, 0, len(opts) - 1, "", "choice", opts)


def pct(pid, name, val, lo=0, hi=100):
    add(pid, name, val, lo, hi, "%", "float")


# ---- global ------------------------------------------------------------------------------------------------------------
add("volume", "Volume", -6.0, -40, 6, "dB", "float", dec=1)          # parameter 0: the MPC nudges it on every load
choice("mode", "Key Mode", MODES, 2)
add("balance", "Balance", 0, -50, 50, "", "int")
add("detune", "Dual Detune", 2, 0, 15)
pct("link", "Link B > A", 0)
add("bright", "Bright", 0, -50, 50, "", "int")
add("matk", "Attack", 0, -50, 50, "", "int")
add("mdec", "Decay", 0, -50, 50, "", "int")
add("mrel", "Release", 0, -50, 50, "", "int")
choice("conv", "Converter", CONVS, 1)
pct("fxmix", "Effects", 100)
choice("notes", "Voices", NOTES, 4)
add("split", "Split Key", 60, 21, 108, "", "int")
add("kshift", "Key Shift", 0, -24, 24, "st", "int")
add("tune", "Master Tune", 0, -63, 63, "", "int")
choice("linkto", "Link Into", LINKTO)
choice("quality", "Engine", QUALITY)
pct("chorus", "Chorus", 20)
add("chrate", "Chorus Rate", 0.5, 0.05, 8, "Hz", "log", dec=2)
pct("chdepth", "Chorus Depth", 50)
pct("width", "Width", 100, 0, 200)
pct("dmix", "Delay", 0)
choice("dtime", "Delay Time", TIMES, 3)
pct("dfb", "Delay Repeat", 40, 0, 95)
pct("dtone", "Delay Tone", 60)
pct("rmix", "Reverb", 18)
pct("rsize", "Reverb Size", 55)
pct("rdamp", "Reverb Damp", 45)
pct("rmod", "Reverb Mod", 30)
pct("drive", "Drive", 0)
add("low", "Low", 0, -12, 12, "dB", "float", dec=1)
add("high", "High", 0, -12, 12, "dB", "float", dec=1)
choice("ech", "Channel", ["A", "B"])
choice("eop", "Operator", ["Op 1", "Op 2", "Op 3", "Op 4", "Op 5", "Op 6"])
add("bank", "Voice Bank", 0, 0, MAXBANK, "", "int")
add("voice", "Voice", 1, 0, 32, "", "int")                 # 0 = nothing picked (the channel's voice was loaded or edited)
pct("amount", "Mutate Amount", 35)
choice("opto", "Copy Op To", ["Op 1", "Op 2", "Op 3", "Op 4", "Op 5", "Op 6"], 1)
KEYS = [("kmut", "MUTATE"), ("kback", "GO BACK"), ("kcopy", "COPY TO A/B"), ("kswap", "SWAP A + B"), ("kop", "COPY OP"), ("kinit", "INIT VOICE")]
for pid, label in KEYS:
    choice(pid, {"kmut": "Mutate", "kback": "Go Back", "kcopy": "Copy Channel", "kswap": "Swap Channels", "kop": "Copy Operator", "kinit": "Init Voice"}[pid], OFFON)

# ---- one channel and one operator, as they are stored ------------------------------------------------------------------
CH = [      # id, name, default, lo, hi, unit, kind, choices, decimals
    ("alg", "Algorithm", 1, 1, 32), ("fb", "Feedback", 0, 0, 7), ("osync", "Osc Sync", 1, OFFON), ("trans", "Transpose", 0, -24, 24, "st"),
    ("lwave", "LFO Wave", 0, LWAVES), ("lspeed", "LFO Speed", 35, 0, 99), ("ldelay", "LFO Delay", 0, 0, 99), ("lsync", "LFO Key Sync", 1, OFFON),
    ("lpmd", "Pitch Depth", 0, 0, 99), ("lamd", "Amp Depth", 0, 0, 99), ("lpms", "Pitch Sens", 3, 0, 7),
    ("pr1", "Pitch Rate 1", 99, 0, 99), ("pr2", "Pitch Rate 2", 99, 0, 99), ("pr3", "Pitch Rate 3", 99, 0, 99), ("pr4", "Pitch Rate 4", 99, 0, 99),
    ("pl1", "Pitch Level 1", 50, 0, 99), ("pl2", "Pitch Level 2", 50, 0, 99), ("pl3", "Pitch Level 3", 50, 0, 99), ("pl4", "Pitch Level 4", 50, 0, 99),
    # past the original: a filter and stacked notes
    ("ftype", "Filter", 0, FILTERS), ("fcut", "Cutoff", 6000, 40, 18000, "Hz", "log"), ("fres", "Resonance", 10, 0, 100, "%"), ("fkey", "Filter Keys", 40, 0, 100, "%"),
    ("fenv", "Filter Env", 0, -100, 100, "%"), ("fvel", "Filter Velocity", 0, 0, 100, "%"), ("flfo", "Filter LFO", 0, 0, 100, "%"), ("fpress", "Filter Press", 0, 0, 100, "%"),
    ("fa", "Filter Attack", 5, 1, 10000, "ms", "log"), ("fd", "Filter Decay", 600, 2, 20000, "ms", "log"), ("fs", "Filter Sustain", 40, 0, 100, "%"),
    ("fr", "Filter Release", 400, 2, 20000, "ms", "log"),
    ("stack", "Stack", 1, 1, 4), ("sdet", "Stack Detune", 20, 0, 99), ("spread", "Spread", 40, 0, 100, "%"), ("pan", "Pan", 0, -50, 50),
    # the performance settings: how the hands and feet reach this channel
    ("wrng", "Wheel Range", 8, 0, 15), ("wto", "Wheel To", 1, ASSIGNS), ("frng", "Foot Range", 0, 0, 15), ("fto", "Foot To", 4, ASSIGNS),
    ("brng", "Breath Range", 0, 0, 15), ("bto", "Breath To", 4, ASSIGNS), ("arng", "Touch Range", 0, 0, 15), ("ato", "Touch To", 1, ASSIGNS),
    ("bendr", "Bend Range", 2, 0, 12), ("bends", "Bend Step", 0, 0, 12), ("ksus", "Sustain Pedal", 1, OFFON), ("atten", "Output Level", 7, 0, 7),
    ("pmode", "Porta Mode", 0, PORTAS), ("pgliss", "Porta Type", 0, GLISS), ("ptime", "Porta Time", 0, 0, 99), ("pped", "Porta Pedal", 0, OFFON),
    ("ktot", "Key Touch", 8, 0, 15), ("kdec", "Touch Decay", 80, 0, 99), ("krel", "Touch Release", 70, 0, 99), ("src", "Midi Source", 0, SOURCES),
]
OP = [
    ("on", "On", 1, OFFON), ("wave", "Wave", 0, WAVES), ("mode", "Mode", 0, OPMODES), ("coarse", "Coarse", 1, 0, 31), ("fine", "Fine", 0, 0, 99),
    ("det", "Detune", 0, -7, 7), ("lev", "Level", 0, 0, 99), ("vel", "Velocity", 0, 0, 7), ("ams", "Amp Mod", 0, 0, 3),
    ("bp", "Break Point", 39, 0, 99), ("ld", "Left Depth", 0, 0, 99), ("lc", "Left Curve", 0, CURVES), ("rd", "Right Depth", 0, 0, 99),
    ("rc", "Right Curve", 0, CURVES), ("rs", "Rate Scaling", 0, 0, 7),
    ("r1", "Rate 1", 99, 0, 99), ("r2", "Rate 2", 99, 0, 99), ("r3", "Rate 3", 99, 0, 99), ("r4", "Rate 4", 99, 0, 99),
    ("l1", "Level 1", 99, 0, 99), ("l2", "Level 2", 99, 0, 99), ("l3", "Level 3", 99, 0, 99), ("l4", "Level 4", 0, 0, 99),
    ("touch", "Touch Depth", 0, 0, 15),
]


def place(prefix, label, spec):
    pid, name, val, *rest = spec
    if isinstance(rest[0], list):
        choice(prefix + pid, label + name, rest[0], val)
    else:
        lo, hi = rest[:2]
        unit = rest[2] if len(rest) > 2 else ""
        kind = rest[3] if len(rest) > 3 else "float" if unit == "%" else "int"
        add(prefix + pid, label + name, val, lo, hi, unit, kind)




def start(q, n, o1=0):          # the blank voice: operator 1 alone, a plain sine
    return (q[0], q[1], 99) + tuple(q[3:]) if q[0] == "lev" and n == o1 else q


EDIT0 = len(params)
for q in CH:
    place("e_", "", q)
for q in OP:
    place("o_", "Op ", start(q, 0))
for what, spec in (("coarse", OP[3]), ("lev", OP[6]), ("on", OP[0]), ("touch", OP[-1])):       # all six operators of the channel side by side
    for n in range(6):
        place("x%d_" % (n + 1), "Op%d " % (n + 1), start(spec, n))
EDITN = len(params) - EDIT0
CH0 = len(params)
for c in "ab":
    for q in CH:
        place(c + "_", c.upper() + " ", q)
    for n in range(6):
        for q in OP:
            place("%s%d_" % (c, n + 1), "%s%d " % (c.upper(), n + 1), start(q, n))
SOUND = len(params)
PERCH = (SOUND - CH0) // 2

# ---- display -------------------------------------------------------------------------------------------------------------
METER = 8
for c in "ab":
    add("n" + c, "Name " + c.upper(), 0, 0, 1, "", "float")
for n in range(32):
    add("t%d" % (n + 1), "Voice Name %d" % (n + 1), 0, 0, 1, "", "float")
for c in "ab":
    for n in range(6):
        add("m%s%d" % (c, n + 1), "Meter %s%d" % (c.upper(), n + 1), 0, 0, 1, "", "float")
ID = {p[0]: i for i, p in enumerate(params)}

# ---- pages: six function keys, every page in vertical columns of four --------------------------------------------------
pages = {
    "OPERATORZ": [("CHANNELS", "mode balance detune link"), ("PERFORM", "bright matk mdec mrel"), ("OUTPUT", "conv notes fxmix volume")],
    "VOICES": [("MEMORY", "bank voice ech mode")],
    "FILES": [("BANK", "bank voice ech mode")],          # the file browser
    "ALGORITHM": [("VOICE", "e_alg e_fb e_trans ech"), ("LEVEL 1 TO 3", "x1_lev x2_lev x3_lev"), ("LEVEL 4 TO 6", "x4_lev x5_lev x6_lev")],
    "MIX": [("OP 1 + 2", "x1_coarse x1_lev x2_coarse x2_lev"), ("OP 3 + 4", "x3_coarse x3_lev x4_coarse x4_lev"),
            ("OP 5 + 6", "x5_coarse x5_lev x6_coarse x6_lev"), ("VOICE", "e_alg e_fb e_trans ech")],
    "OPERATOR": [("SELECT", "ech eop o_on o_wave"), ("FREQUENCY", "o_mode o_coarse o_fine o_det"), ("OUTPUT", "o_lev o_vel o_ams o_bp"),
                 ("KEY SCALING", "o_ld o_lc o_rd o_rc")],
    "ENVELOPE": [("SELECT", "ech eop o_rs o_lev"), ("RATES", "o_r1 o_r2 o_r3 o_r4"), ("LEVELS", "o_l1 o_l2 o_l3 o_l4")],
    "LFO": [("LFO", "e_lwave e_lspeed e_ldelay e_lsync"), ("DEPTH", "e_lpmd e_lamd e_lpms e_osync"), ("PITCH RATES", "e_pr1 e_pr2 e_pr3 e_pr4"),
            ("PITCH LEVELS", "e_pl1 e_pl2 e_pl3 e_pl4")],
    "FILTER": [("FILTER", "e_ftype e_fcut e_fres e_fkey"), ("MOVED BY", "e_fenv e_fvel e_flfo e_fpress"), ("ENVELOPE", "e_fa e_fd e_fs e_fr"),
               ("STACK", "e_stack e_sdet e_spread e_pan")],
    "CONTROL": [("WHEEL + FOOT", "e_wrng e_wto e_frng e_fto"), ("BREATH + TOUCH", "e_brng e_bto e_arng e_ato"), ("BEND + LEVEL", "e_bendr e_bends e_ksus e_atten"),
                ("PORTAMENTO", "e_pmode e_pgliss e_ptime e_pped")],
    "TOUCH": [("KEY TOUCH", "e_ktot e_kdec e_krel ech"), ("OP 1 TO 3", "x1_touch x2_touch x3_touch"), ("OP 4 TO 6", "x4_touch x5_touch x6_touch")],
    "FX": [("CHORUS", "chorus chrate chdepth width"), ("DELAY", "dmix dtime dfb dtone"), ("REVERB", "rmix rsize rdamp rmod"), ("TONE", "drive low high fxmix")],
    "SETUP": [("KEYBOARD", "split kshift tune e_src"), ("ENGINE", "linkto quality conv notes"), ("SETTINGS", "amount opto ech eop")],
}
pages = {k: [(t, [ID[i] for i in ids.split()]) for t, ids in v] for k, v in pages.items()}
TABS = [("OPERATORZ", 0, 0), ("VOICES", 0, 1), ("FILES", 0, 2), ("ALGORITHM", 1, 0), ("OPERATOR", 1, 1), ("ENVELOPE", 1, 2), ("MIX", 1, 3), ("LFO", 2, 0), ("FILTER", 2, 1),
        ("TOUCH", 3, 0), ("CONTROL", 3, 1), ("FX", 4, 0), ("SETUP", 5, 0)]
TOUCHED = [ID["x%d_on" % (n + 1)] for n in range(6)] + [ID[k] for k, _ in KEYS]         # touch keys, on no column
HIDDEN = {ID["o_touch"]}          # the TOUCH page shows all six side by side

# ---- the 32 algorithms: carriers, modulator>target pairs, feedback (from operator, into operator) ---------------------------
ALGS = """13 21 43 54 65 66|13 21 43 54 65 22|14 21 32 54 65 66|14 21 32 54 65 46|135 21 43 65 66|135 21 43 65 56|13 21 43 53 65 66|13 21 43 53 65 44
13 21 43 53 65 22|14 21 32 54 64 33|14 21 32 54 64 66|13 21 43 53 63 22|13 21 43 53 63 66|13 21 43 54 64 66|13 21 43 54 64 22|1 21 31 51 43 65 66
1 21 31 51 43 65 22|1 21 31 41 54 65 33|145 21 32 64 65 66|124 31 32 54 64 33|1245 31 32 64 65 33|1345 21 63 64 65 66|1245 32 64 65 66|12345 63 64 65 66
12345 64 65 66|124 32 54 64 66|124 32 54 64 33|136 21 43 54 55|1235 43 65 66|1236 43 54 55|12345 65 66|123456 66""".replace("\n", "|").split("|")


def algorithm(n):
    """(carriers, [(modulator, target)], (feedback from, into)), operators 1..6, for algorithm n = 1..32."""
    q = ALGS[n - 1].split()
    return [int(c) for c in q[0]], [(int(a), int(b)) for a, b in q[1:-1]], (int(q[-1][0]), int(q[-1][1]))


def generate():
    path = root / "plugin.json"
    p = json.loads(path.read_text(encoding="utf-8"))
    p.update({"sdk-version": "1.2", "format": "vst2", "numInputs": 0, "numOutputs": 2, "author": "GreasyCratez"})          # the manufacturer, not a logo
    p.update(name="Operatorz", manufacturer="GreasyCratez", version=VERSION, uid=UID, category="Synth", url="https://greasy.wtf/cratez", description=DESCRIPTION,
             license="MIT", kind="instrument", supportsMPE=True, file32="VST/operatorz-arm32.so", file64="VST/operatorz-arm64.so")
    path.write_text(json.dumps(p, indent=2) + "\n", encoding="utf-8")
    names = [q[1] for q in params]
    assert len(ID) == len(params) and len(set(names)) == len(names), [n for n in names if names.count(n) > 1]
    used = {i for t, _, _ in TABS for _, c in pages[t] for i in c} | set(TOUCHED)
    assert used | HIDDEN == set(range(CH0)), "on no page: %s" % [params[i][0] for i in set(range(CH0)) - used - HIDDEN]
    js = json.dumps
    num = lambda v: js(v)
    src = ["// Written by tools/panel.py: do not edit. The order and the ids are permanent.", "#pragma once", '#include "mpc_plugin.h"', "#include <cstdint>",
           "namespace oz {", "enum Global { " + ", ".join("k" + a[0] for a in params[:EDIT0]) + ", kGlobals };",
           "enum Chan { " + ", ".join("c_" + a[0] for a in CH) + ", kChan };", "enum Oper { " + ", ".join("p_" + a[0] for a in OP) + ", kOper };",
           "constexpr int kEdit = %d, kEditN = %d, kCh0 = %d, kPerCh = %d, kSound = %d, kNameA = %d, kList = %d, kMeter = %d, Count = %d, kMeterSteps = %d;" % (
               EDIT0, EDITN, CH0, PERCH, SOUND, ID["na"], ID["t1"], ID["ma1"], len(params), METER),
           "constexpr int kEditOp = kEdit + kChan, kEditMix = kEditOp + kOper;",
           "// the parameter of channel c (0, 1), and of operator n (0..5) of it",
           "constexpr int chan(int c, int q) { return kCh0 + c * kPerCh + q; }", "constexpr int oper(int c, int n, int q) { return kCh0 + c * kPerCh + kChan + n * kOper + q; }",
           "constexpr int kMixWhat[4] = {p_coarse, p_lev, p_on, p_touch};",
           "// the stored parameter behind edit control k, for the picked channel and operator",
           "inline int realOf(int k, int c, int n) { return k < kChan ? chan(c, k) : k < kChan + kOper ? oper(c, n, k - kChan) : oper(c, (k - kChan - kOper) % 6, kMixWhat[(k - kChan - kOper) / 6]); }",
           "// true for what belongs to a voice; the hands' settings and the touch depths stay as they are when a voice is loaded",
           "constexpr bool ofVoice(int j) { return j < kChan ? j < c_wrng : (j - kChan) % kOper != p_touch; }",
           "struct Algorithm { uint8_t carriers; uint8_t mods[6]; uint8_t fbFrom, fbTo; };      // bit n = operator n + 1",
           "constexpr Algorithm kAlgs[32] = {"]
    for n in range(1, 33):
        car, mods, fb = algorithm(n)
        m = [sum(1 << (a - 1) for a, b in mods if b == t) for t in range(1, 7)]
        assert all(a > b for a, b in mods), n
        assert set(car) | {a for a, _ in mods} == set(range(1, 7)), n
        src.append("    {%d, {%s}, %d, %d}," % (sum(1 << (c - 1) for c in car), ", ".join(map(str, m)), fb[0] - 1, fb[1] - 1))
    src += ["};", "static const char* const kUnit[Count] = {%s};" % ", ".join(js(a[5]) for a in params), "inline mpc::Param descriptor(int i) {"]
    rows = []
    for i, (pid, name, v, lo, hi, u, k, c, dec) in enumerate(params):
        lists = "{" + ",".join(js(t) for t in c) + "}" if c else ""
        a = lists + "," + str(v) if k == "choice" else '%s,%s,%s,""' % (num(lo), num(hi), num(v))
        if k in ("float", "log"):
            a += ",%d" % dec
        rows.append('    case %d: return mpc::%sParam("%s","%s",%s);' % (i, k, pid, name, a))
    (root / "src/oz_params.h").write_text("\n".join(src + ["    switch (i) {"] + rows + ["    default: return {};", "    }", "}", "} // namespace oz"]) + "\n", encoding="utf-8")
    print("panel: %d parameters (%d global + %d edit + 2 x %d + %d display), %d pages" % (len(params), EDIT0, EDITN, PERCH, len(params) - SOUND, len(TABS)))


if __name__ == "__main__":
    generate()
