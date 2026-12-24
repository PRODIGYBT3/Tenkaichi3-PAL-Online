#!/bin/sh
# Builds the 64-bit Windows program natively in an MSYS2 CLANG64 shell (no Docker, no cross-compiler), from the
# blank data tables (port/data), as the release does: -> port/build/bt3.exe + bt3.dat (+ port/build/setup/...).
#
#   pacman -S --needed mingw-w64-clang-x86_64-{clang,llvm,lld,python,sdl3,glslang,pkgconf}
#   sh port/tools/pal/build_windows.sh
#
# The upstream build expects the GNU names (gcc, g++, as, libstdc++) of a MINGW64/UCRT64 shell. CLANG64 has clang,
# lld and libc++ instead, so this puts small stand-ins first on PATH (port/build/shim): gcc/g++/as run clang, and
# libstdc++.a is libc++.a. Nothing of the upstream build scripts is changed.
set -e
cd "$(dirname "$0")/../../.."
ROOT=$(pwd)
SHIM="$ROOT/port/build/shim"
mkdir -p "$SHIM"
# gcc / g++ / as: small programs that run the real clang (port/tools/pal/shim.c). (A copy of clang.exe under
# another name does not work: clang finds its own headers relative to where its program is.)
[ "$SHIM/gcc.exe" -nt port/tools/pal/shim.c ] || clang -O1 -DSHIM_CC -o "$SHIM/gcc.exe" port/tools/pal/shim.c
[ "$SHIM/g++.exe" -nt port/tools/pal/shim.c ] || clang -O1 -DSHIM_CXX -o "$SHIM/g++.exe" port/tools/pal/shim.c
[ "$SHIM/as.exe" -nt port/tools/pal/shim.c ] || clang -O1 -DSHIM_AS -o "$SHIM/as.exe" port/tools/pal/shim.c
# Windows looks for a program in the folder of the program that starts it before PATH, and CLANG64's own as.exe
# (next to its python.exe) is the clang driver, which links. So the build's Python runs from the shim folder: a
# copy of CLANG64's python.exe there, its library and packages (clang.cindex for ptr32.py) found by PYTHONHOME.
PYDIR=$(dirname "$(command -v python3)")
cp -u "$PYDIR/python3.exe" "$SHIM/python3.exe"
# ... and the DLLs beside it (Python's own extensions and libclang look only in the program's folder): hard links
for d in "$PYDIR"/*.dll; do [ -e "$SHIM/$(basename "$d")" ] || ln "$d" "$SHIM/" 2>/dev/null || cp "$d" "$SHIM/"; done
export PYTHONHOME=$(cygpath -w "$PYDIR/..")
PY="$SHIM/python3.exe"
export PATH="$SHIM:$PATH"
export BT3_CC=win64 BT3_SKELETON=1
export BT3_PREFIX_MAP="$(cygpath -m "$ROOT")/" # (shim.c)
mkdir -p port/build
"$PY" port/tools/undefined.py > port/build/compile_win64.txt 2>&1 || { tail -20 port/build/compile_win64.txt; exit 1; }
if grep -q "^FAILED" port/build/compile_win64.txt; then grep "^FAILED" port/build/compile_win64.txt | head -20; exit 1; fi
tail -3 port/build/compile_win64.txt
# (v47) the program's icon: a resource linked in as one more object (SDL gives it to the window, Windows to the taskbar)
windres -I port/windows port/windows/app.rc -O coff -o port/build/obj_win64/icon_win.o
"$PY" port/tools/link.py 2>&1 | tee port/build/link_win64.txt || true
# (link.py's own last steps read GNU ld's map and stop here; this does them for lld's)
grep -q "link OK" port/build/link_win64.txt || exit 1
"$PY" port/tools/pal/finish_lld.py
