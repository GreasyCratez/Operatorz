#!/usr/bin/env bash
# Operatorz: the extra checks that need Linux (or WSL), on top of python tools/build_all.py.
#
#   tools/check_linux.sh        engine probe under ASan/UBSan, arm32 libc-import check, native .so
#                               (and the real library with voice files on a drive)
#
# Run tools/build_all.py first (it makes the arm32 build this inspects). Needs g++, readelf and python3; zig from the
# SDK, from $ZIG, or ~/mftools/zigpkg/ziglang/zig. The SDK is two folders up (<sdk>/plugins/Operatorz) or $MPC_SDK.
set -euo pipefail
PROJ="$(cd "$(dirname "$0")/.." && pwd)"
SDK="${MPC_SDK:-$(cd "$PROJ/../.." && pwd)}"
SLUG=operatorz
cd "$PROJ"
ZIG="${ZIG:-$(command -v zig || echo "$HOME/mftools/zigpkg/ziglang/zig")}"
[ -n "${PYLIB:-}" ] && export PYTHONPATH="$PYLIB${PYTHONPATH:+:$PYTHONPATH}"
[ -d "$HOME/mftools/pylib" ] && export PYTHONPATH="$HOME/mftools/pylib${PYTHONPATH:+:$PYTHONPATH}"
ZIGARG=(); [ -x "$ZIG" ] && ZIGARG=(--zig "$ZIG")
[ -f "$SDK/tools/build.py" ] || { echo "No MPC Plugin SDK at $SDK (set MPC_SDK)"; exit 1; }

echo "== engine probe (tests/probe.cpp, ASan/UBSan: see tests/probe.cpp)"
mkdir -p build/linux
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wshadow -Werror \
    -D_USE_MATH_DEFINES -Wno-format-security -Wno-format-nonliteral -Wno-misleading-indentation -I"$SDK/framework" -Isrc tests/probe.cpp -o build/linux/probe_asan
N=$(( $(./build/linux/probe_asan --parts) - 1 ))            # not the last part: it measures the processor cost, which means nothing here
rm -f build/linux/part*.log
# the parts do not depend on each other: four at a time
seq 1 "$N" | xargs -P 4 -I{} sh -c './build/linux/probe_asan --part {} > build/linux/part{}.log 2>&1 || { cat build/linux/part{}.log; exit 1; }'
cat build/linux/part*.log > build/linux/probe_asan.log
echo "$N parts, $(grep -c '^PASS' build/linux/probe_asan.log) checks"
echo "ok"

echo "== arm32 imports that pass structs to libc (the DualBank fstat lesson)"
ARM32=$(find build -name "$SLUG-arm32.so" | head -1)
[ -n "$ARM32" ] || { echo "no arm32 build: run python tools/build_all.py first"; exit 1; }
if readelf --dyn-syms "$ARM32" | grep -E ' (fstat|stat|lstat|__fxstat|__xstat)' ; then
  echo "WARNING: struct-passing libc call in arm32 build"; else echo "none"; fi

echo "== native Linux .so"
(cd "$SDK" && python3 tools/build.py "$PROJ" --target native "${ZIGARG[@]}" >/dev/null)

echo "== the real library with voice files on a drive"
python3 tests/library_check.py
echo "== all Linux checks passed"
