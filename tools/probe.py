"""Compiles tests/probe.cpp with the SDK's zig and runs it: python tools/probe.py [probe options]"""
import os
import pathlib
import subprocess
import sys

root = pathlib.Path(__file__).resolve().parents[1]
sdk = pathlib.Path(os.environ.get("MPC_SDK", root.parents[1])).resolve()
sys.path.insert(0, str(sdk / "tools"))
from build import find_zig  # noqa: E402

os.environ.setdefault("ZIG_GLOBAL_CACHE_DIR", str(sdk / ".sdk-tools" / "zig-cache"))
os.environ.setdefault("ZIG_LOCAL_CACHE_DIR", str(root / "build" / "zig-cache"))


def build():
    exe = root / "build" / ("probe" + (".exe" if os.name == "nt" else ""))
    exe.parent.mkdir(exist_ok=True)
    subprocess.run(find_zig() + ["c++", "-std=c++17", "-O2", "-Wall", "-Wno-format-security", "-Wno-format-nonliteral", "-D_USE_MATH_DEFINES",
                                 "-I" + str(sdk / "framework"), "-o", str(exe), str(root / "tests/probe.cpp")], check=True)
    return exe


def spread(exe, jobs):
    """Runs the argument lists side by side (half the cores) and returns [(exit code, text)] in order."""
    from concurrent.futures import ThreadPoolExecutor

    def one(a):
        r = subprocess.run([str(exe)] + [str(x) for x in a], capture_output=True, text=True, encoding="utf-8", errors="replace")
        return r.returncode, r.stdout + r.stderr
    with ThreadPoolExecutor(max(2, (os.cpu_count() or 4) // 2)) as pool:
        return list(pool.map(one, jobs))


if __name__ == "__main__":
    exe = build()
    if len(sys.argv) > 1 and sys.argv[1] == "--wav":
        out = pathlib.Path(sys.argv[2])
        out.mkdir(parents=True, exist_ok=True)
        res = spread(exe, [["--wav", out, i, 8] for i in range(8)])
    elif len(sys.argv) > 1:
        res = [(subprocess.run([str(exe)] + sys.argv[1:]).returncode, "")]
    else:
        n = int(subprocess.run([str(exe), "--parts"], capture_output=True, text=True).stdout)
        res = spread(exe, [["--part", i + 1] for i in range(n - 1)])
        res += spread(exe, [["--part", n]])                 # the cost measurement runs alone
    print("".join(t for _, t in res), end="")
    bad = sum(1 for c, _ in res if c)
    print("PROBE: %s" % ("%d part(s) failed" % bad if bad else "all parts pass"))
    sys.exit(1 if bad else 0)
