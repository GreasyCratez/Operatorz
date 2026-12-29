"""The real plugin library with a voice file on disk: python tests/library_check.py  (after a native build)

Loads build/native/operatorz.* as if from a drive in build/drive, puts a 32-voice bank made here on that drive (Linux: the folder "Operatorz
Voices" at its top, as on an MPC; Windows: the plugin's Content/Voices), turns the knobs like a player and listens: the bank is found, a voice loads into the picked channel, a file added later is found by going back to House I,
the state comes back in a fresh instance without the file, and thirty instances open and close cleanly.
"""
import ctypes as C
import os
import pathlib
import shutil
import sys
import time

root = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
import panel  # noqa: E402

VP = C.c_void_p


class AEffect(C.Structure):
    pass


HOST = C.CFUNCTYPE(C.c_ssize_t, VP, C.c_int32, C.c_int32, C.c_ssize_t, VP, C.c_float)
DISP = C.CFUNCTYPE(C.c_ssize_t, VP, C.c_int32, C.c_int32, C.c_ssize_t, VP, C.c_float)
PROC = C.CFUNCTYPE(None, VP, C.POINTER(C.POINTER(C.c_float)), C.POINTER(C.POINTER(C.c_float)), C.c_int32)
SETP = C.CFUNCTYPE(None, VP, C.c_int32, C.c_float)
GETP = C.CFUNCTYPE(C.c_float, VP, C.c_int32)
AEffect._fields_ = [("magic", C.c_int32), ("dispatcher", DISP), ("process", VP), ("setp", SETP), ("getp", GETP), ("programs", C.c_int32),
                    ("params", C.c_int32), ("ins", C.c_int32), ("outs", C.c_int32), ("flags", C.c_int32), ("r1", C.c_ssize_t), ("r2", C.c_ssize_t),
                    ("delay", C.c_int32), ("a", C.c_int32), ("b", C.c_int32), ("ratio", C.c_float), ("obj", VP), ("user", VP), ("uid", C.c_int32),
                    ("ver", C.c_int32), ("replacing", PROC)]
drive = root / "build/drive"
plugin = drive / "VST2 Plugins/GreasyCratez - VST - Operatorz"
shutil.rmtree(drive, ignore_errors=True)
plugin.mkdir(parents=True)
os.environ["MPC_PLUGIN_FOLDER"] = str(plugin)
host = HOST(lambda e, op, i, v, p, f: 2400 if op == 1 else 0)
lib = C.CDLL(str(root / "build/native" / ("operatorz." + {"win32": "dll", "darwin": "dylib"}.get(sys.platform, "so"))))
lib.VSTPluginMain.restype, lib.VSTPluginMain.argtypes = C.POINTER(AEffect), [HOST]
N = 512


class Rig:
    def __init__(self):
        self.e = lib.VSTPluginMain(host)
        self.do(0)
        self.do(10, f=44100.0); self.do(11, v=N); self.do(12, v=1)
        self.buf = [(C.c_float * N)() for _ in range(2)]
        self.out = (C.POINTER(C.c_float) * 2)(*[C.cast(b, C.POINTER(C.c_float)) for b in self.buf])

    def do(self, op, i=0, v=0, p=None, f=0.0):
        return self.e.contents.dispatcher(C.cast(self.e, VP), op, i, v, p, f)

    def run(self, sec, wall=0.0):
        """Audio for sec seconds; wall: real time the worker thread gets meanwhile. Returns the peak."""
        top, blocks = 0.0, max(1, int(sec * 44100 / N))
        for _ in range(blocks):
            self.e.contents.replacing(C.cast(self.e, VP), None, self.out, N)
            top = max(top, max(self.buf[0]), -min(self.buf[0]))
            if wall:
                time.sleep(wall / blocks)
        return top

    def named(self):
        n = self.e.contents.params
        out = {}
        for i in range(n):
            b = C.create_string_buffer(256)
            self.do(8, i, p=C.cast(b, VP))
            out[b.value.decode()] = i
        return out

    def shown(self, i):
        b = C.create_string_buffer(256)
        self.do(7, i, p=C.cast(b, VP))
        return b.value.decode()

    def tap(self, i):
        self.e.contents.setp(C.cast(self.e, VP), i, 1.0)
        self.run(0.1, 0.15)

    def put(self, pid, value):
        q = panel.params[panel.ID[pid]]
        self.e.contents.setp(C.cast(self.e, VP), panel.ID[pid], (value - q[3]) / float(q[4] - q[3]))

    def text(self, pid):
        b = C.create_string_buffer(256)
        self.do(7, panel.ID[pid], p=C.cast(b, VP))
        return b.value.decode()

    def note(self, k, vel):
        class Midi(C.Structure):
            _fields_ = [("type", C.c_int32), ("size", C.c_int32), ("delta", C.c_int32), ("flags", C.c_int32), ("len", C.c_int32), ("off", C.c_int32),
                        ("d", C.c_ubyte * 4), ("det", C.c_byte), ("rel", C.c_byte), ("x", C.c_byte * 2)]

        class Events(C.Structure):
            _fields_ = [("n", C.c_int32), ("r", C.c_ssize_t), ("e", VP * 2)]
        m = Midi(1, C.sizeof(Midi), 0, 0, 0, 0, (C.c_ubyte * 4)(0x90 if vel else 0x80, k, vel, 0))
        ev = Events(1, 0, (VP * 2)(C.cast(C.pointer(m), VP), None))
        self.do(25, p=C.cast(C.pointer(ev), VP))
        self.keep = (m, ev)

    def close(self):
        self.do(12, v=0); self.do(1)


def bank(names):
    """A bank in the old instruments' own layout: 32 simple voices of ours, one sine each at full level."""
    body = bytearray()
    for n in names:
        v = bytearray(128)
        for o in range(6):                                   # stored from operator 6 to operator 1
            v[o * 17:o * 17 + 17] = bytes([99, 99, 99, 99, 99, 99, 99, 0, 39, 0, 0, 0, 7 << 3, 0, 99 if o == 5 else 0, 1 << 1, 0])
        v[102:110] = bytes([99, 99, 99, 99, 50, 50, 50, 50])
        v[110:118] = bytes([31, 8, 35, 0, 0, 0, 0, 24])
        v[118:128] = n.ljust(10).encode()[:10]
        body += v
    return bytes([0xF0, 0x43, 0, 9, 0x20, 0]) + bytes(body) + bytes([-sum(body) & 127, 0xF7])


bad = 0


def check(ok, what):
    global bad
    bad += not ok
    print(("PASS  " if ok else "FAIL  ") + what)


def browse(r, names, path):
    """From the drives to a file, by tapping the names the page shows."""
    parts = path.resolve().as_posix().split("/")
    parts[0] = "Drive " + parts[0] if sys.platform == "win32" else parts[0]
    for part in parts:
        for _ in range(60):
            rows = [r.shown(names["File Name %d" % (k + 1)]) for k in range(8)]
            hit = [k for k, t in enumerate(rows) if t.lstrip("> ") == part]
            if hit:
                r.tap(names["File Row %d" % (hit[0] + 1)])
                break
            r.tap(names["Files Next"])
        else:
            return False
    return True


folder = plugin / "Content/Voices" if sys.platform == "win32" else drive / "Operatorz Voices"
(folder / "Inner").mkdir(parents=True)
(folder / "Inner/first.syx").write_bytes(bank(["ONE %d" % (n + 1) for n in range(32)]))
r = Rig()
r.run(2.5, 0.6)
house = [r.text("t%d" % k) for k in (1, 2, 32)]
check(house == ["Glass Tines", "Rubber Reed", "Torn Lead"], "House I is listed: %s" % house)
r.put("ech", 1); r.run(0.1)
r.put("bank", 2); r.run(0.3, 0.3)
check("first" in r.text("bank").lower() and r.text("t3") == "ONE 3", "the bank on disk is found: %r, voice 3 = %r" % (r.text("bank"), r.text("t3")))
r.put("voice", 3); r.run(0.3, 0.2)
check(r.text("nb") == "ONE 3" and r.text("na") != "ONE 3" and r.text("e_alg") == "32", "voice 3 went into channel B: A = %r, B = %r" % (r.text("na"), r.text("nb")))
r.put("mode", 1); r.run(0.2); r.note(69, 100)
loud = r.run(0.5)
check(0.02 < loud < 1.0, "and it sounds (peak %.3f)" % loud)
r.note(69, 0)
(folder / "second.SYSEX").write_bytes(bank(["TWO %d" % (n + 1) for n in range(32)]))
r.put("bank", 0); r.run(0.3, 0.3); r.put("bank", 3); r.run(0.3, 0.3)
names = {r.text("t5")}
r.put("bank", 2); r.run(0.3, 0.3)
names.add(r.text("t5"))
check(names == {"ONE 5", "TWO 5"}, "a file added later is found after going back to House I: %s" % sorted(names))
if sys.platform == "win32":                                    # the page starts at the drives; elsewhere this folder is under none
    away = drive / "away"
    away.mkdir()
    (away / "third.syx").write_bytes(bank(["THREE %d" % (n + 1) for n in range(32)]))
    (away / "bad.syx").write_bytes(bytes(500))
    whole = bank(["FOUR %d" % (n + 1) for n in range(32)])
    odd = drive / "odd"
    odd.mkdir()
    (odd / "a_bare.syx").write_bytes(whole[6:-2])                 # no header
    (odd / "b_short.syx").write_bytes(whole[:6 + 5 * 128 + 40])   # cut short
    (odd / "c_fourop.syx").write_bytes(whole[:3] + b"\x04" + whole[4:])
    q = Rig()
    names = q.named()
    q.run(2.5, 0.3)
    q.tap(names["Files Load"])
    check(q.shown(names["Files Path"]) == "Tap a file, then LOAD", "LOAD with no file picked says what to do")
    check(browse(q, names, away / "third.syx"), "the browser reaches the file")
    row = [q.shown(names["File Name %d" % k]) for k in (1, 2)]
    check(q.text("na") != "THREE 1" and row == ["bad.syx", "* third.syx"] and q.shown(names["Files Path"]) == "Press LOAD: third.syx",
          "a tap picks it and loads nothing: %s, %r" % (row, q.shown(names["Files Path"])))
    q.tap(names["Files Load"]); q.run(0.3, 0.3)
    check(q.text("na") == "THREE 1" and q.text("t32") == "THREE 32" and q.shown(names["Files Path"]) == "In A: THREE 1, +31 on VOICES",
          "LOAD loads it: A = %r, %r" % (q.text("na"), q.shown(names["Files Path"])))
    q.put("mode", 0); q.run(0.2); q.note(69, 100)
    top = q.run(0.5)
    check(0.02 < top < 1.0, "and it sounds (peak %.3f)" % top)
    q.note(69, 0)
    q.put("ech", 1); q.run(0.1)
    q.tap(names["File Row 2"]); q.run(0.3, 0.3)
    check(q.text("nb") == "THREE 1", "a second tap on the picked file loads too, into channel B")
    q.tap(names["File Row 1"]); q.tap(names["Files Load"])
    check("No six-operator" in q.shown(names["Files Path"]) and q.text("nb") == "THREE 1", "a file without voices is refused: %r" % q.shown(names["Files Path"]))
    check(q.text("mode") == "Dual" and q.text("na") == "THREE 1", "a file opened for a channel that was off joins the other one: %r, A plays %r" % (q.text("mode"), q.text("na")))
    q.close()
    q = Rig()
    q.run(2.5, 0.3)
    check(browse(q, names, odd / "a_bare.syx"), "the browser reaches the odd files")
    q.tap(names["Files Load"]); q.run(0.3, 0.3)
    check(q.text("na") == "FOUR 1" and q.text("t32") == "FOUR 32", "a bank without its header loads")
    q.tap(names["File Row 2"]); q.tap(names["Files Load"]); q.run(0.3, 0.3)
    check(q.shown(names["Files Path"]) == "In A: FOUR 1, +4 on VOICES" and q.text("t5") == "FOUR 5" and q.text("t6") != "FOUR 6", "a bank cut short gives its whole voices: %r" % q.shown(names["Files Path"]))
    q.tap(names["File Row 3"]); q.tap(names["Files Load"])
    check(q.shown(names["Files Path"]) == "4-operator voices, not 6", "a four-operator bank is named: %r" % q.shown(names["Files Path"]))
    q.close()
p = VP()
size = r.do(23, p=C.cast(C.pointer(p), VP))
state = C.string_at(p, size)
shutil.rmtree(folder)
fresh = Rig()
fresh.do(24, v=size, p=C.cast(C.create_string_buffer(state, size), VP))
fresh.run(0.5, 0.3)
check(fresh.text("nb") == "ONE 3" and fresh.text("b_alg") == "32", "a song brings the voice back without the file: B = %r" % fresh.text("nb"))
fresh.note(69, 100)
again = fresh.run(0.5)
check(abs(again / loud - 1) < 0.1, "and it sounds the same (peak %.3f)" % again)
fresh.close(); r.close()
start = time.time()
for n in range(30):
    q = Rig(); q.run(0.02); q.close()
shutil.rmtree(drive, ignore_errors=True)
check(True, "thirty instances opened and closed in %.1f s" % (time.time() - start))
print("LIBRARY: %s" % ("%d problem(s)" % bad if bad else "all pass"))
sys.exit(1 if bad else 0)
