"""Builds and checks everything: python tools/build_all.py

contract -> levelled bank -> probe (parts side by side) -> native build -> skin -> logo check -> tile and icon -> full SDK build
(arm32 + arm64, validator) -> host_sim, preset report, UI previews -> zip. Blender is not needed: the baked panels are
in tools/chassis/ (python tools/panel_paint.py, then blender -b -P tools/render_plates.py -- --page <name>, and --lit).
"""
import json
import os
import shutil
import subprocess
import sys
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

root = Path(__file__).resolve().parents[1]
os.chdir(root)
sdk = Path(os.environ.get("MPC_SDK", root.parents[1])).resolve()
hand = Path(os.environ.get("GC_HANDBOOK", sdk / "plugins/GreasyCratez-Handbook"))
py = sys.executable
os.environ.setdefault("ZIG_GLOBAL_CACHE_DIR", str(sdk / ".sdk-tools" / "zig-cache"))
os.environ.setdefault("ZIG_LOCAL_CACHE_DIR", str(root / "build" / "zig-cache"))
os.environ.setdefault("PYTHONIOENCODING", "utf-8")


def run(*args, log=None):
    r = subprocess.run([str(a) for a in args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    out = r.stdout.decode(errors="replace")
    print("> " + " ".join(Path(str(a)).name for a in args) + "\n" + out, flush=True)
    if log:
        Path("build/" + log).write_text(out, encoding="utf-8")
    r.check_returncode()
    return out


def together(*jobs):
    with ThreadPoolExecutor(len(jobs)) as pool:
        for f in [pool.submit(j) for j in jobs]:
            f.result()


def main():
    ext = ".exe" if os.name == "nt" else ""
    dll = "build/native/operatorz." + ("dll" if ext else "dylib" if sys.platform == "darwin" else "so")
    Path("build").mkdir(exist_ok=True)
    run(py, "tools/panel.py")
    run(py, "tools/bank.py", "--level")
    shutil.rmtree("skins", ignore_errors=True)
    run(py, sdk / "tools/build.py", root, "--target", "native", log="native.log")
    dump = run(py, "tools/probe.py", "--dump", "0")
    Path("build/demo.tsv").write_text("\n".join(l for l in dump.splitlines() if "\t" in l) + "\n", encoding="utf-8")     # what the previews show
    run(py, "tools/make_skin.py", "build/params.json", "skins", "--preview", "docs/skin-preview", log="skin.log")
    if (hand / "tools/logo_check.py").exists():
        run(py, hand / "tools/logo_check.py", root)
    run(py, sdk / "tools/make_tile.py", root, "--background", "build/tile_art.png", "--font", "tools/fonts/TitilliumWeb-Black.ttf", "--dim", "0.12",
        "--blur", "0", "--accent", "ffff5c42", "--preview", "build/grid.png")
    run(py, sdk / "tools/build.py", root, log="sdk.log")
    report = sdk / ".sdk-tools" / ("preset_report_check" + ext)
    together(lambda: run(sdk / ".sdk-tools" / ("host_sim" + ext), dll, "test", "--wav", "build/test.wav", log="host.log"),
             lambda: run(report, dll, log="preset.log") if report.exists() else print("preset_report_check is not built: run it before a release"),
             lambda: run(py, sdk / "tools/preview_ui.py", root, log="preview.log"),
             lambda: run(py, "tests/library_check.py", log="library.log"))
    run(py, "tools/probe.py", log="probe.log")              # alone: it also measures the processor cost
    Path("docs/screenshots").mkdir(parents=True, exist_ok=True)
    shutil.copy("docs/skin-preview/01-OPERATORZ.png", "docs/screenshots/operatorz.png")
    run(py, sdk / "tools/package.py", root)
    ver = json.loads(Path("plugin.json").read_text(encoding="utf-8"))["version"]
    with zipfile.ZipFile("dist/operatorz-%s-mpc.zip" % ver) as z:
        assert z.testzip() is None
        for arch in ("arm32", "arm64"):
            assert any(n.endswith("VST/operatorz-%s.so" % arch) for n in z.namelist())
    print("Operatorz: build and checks complete.")


if __name__ == "__main__":
    main()
