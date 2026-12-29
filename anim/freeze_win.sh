#!/bin/bash
# freeze_win.sh: build the animation builder players run,, under Wine (anim/INSTALLER.md, step 3).
#
#   bash anim/freeze_win.sh   -> ~/nvc-win/release/  (NVCombatAnimBuilder.exe, _internal\, havok\, README.txt, THIRD_PARTY_NOTICES.txt)
#
# A folder, not one packed file: a one-file exe unpacks itself again for every step it starts, and virus scanners like it less.
# Needs, set up once in ~/nvc-win (11 Dec): a Wine prefix `prefix` with Python 3.12.8 amd64 in C:\py312 (python.org
# installer, run under xvfb-run) and numpy 1.26.4 + PyInstaller there; HavokLib's HavokToolset-v1.10.19-win64.7z
# unpacked in `havok` (upstream release `nightly`, GPLv3). Sources: this anim folder, the limb mod's build_crawl, build_lefthand, fk and
# kfsample, and the niftools pyffi copy, staged in ~/nvc-win/src.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
W=$HOME/nvc-win
export WINEPREFIX=$W/prefix WINEDEBUG=-all
rm -rf "$W/src" "$W/dist" "$W/pyi-work" && mkdir -p "$W/src/anim" "$W/src/deps"
cp "$HERE"/*.py "$HERE"/claw/*.py "$HERE/claw/f4tips.json" "$HERE/../data/f4_fp_families.tsv" "$W/src/anim/"
# what only measures or draws on the lab machine
(cd "$W/src/anim" && rm -f aimcheck*.py hit_*.py holdcheck.py kf_same.py tp_camera.py claw_sheet.py claw_width.py graph_bindings.py)
cp -r "$W/pyffi" "$W/src/deps/"
P='Z:\home\'"$(whoami)"'\nvc-win\src'
cd "$W/src"
# X utf8: folder names in any language. hash_seed=0: pyffi writes a .kf's string table as list(set(...)), so a fixed seed keeps the output the same each run
PYTHONPATH="$P\\anim;$P\\deps" wine ../prefix/drive_c/py312/python.exe -m PyInstaller --noconfirm \
  --onedir --name NVCombatAnimBuilder --distpath ../dist --workpath ../pyi-work --specpath ../pyi-work \
  --paths "$P\\anim" --paths "$P\\deps" $(for m in anim/*.py; do echo --hidden-import "$(basename "$m" .py)"; done) \
  --add-data "$P\\anim\\f4tips.json;." --add-data "$P\\anim\\f4_fp_families.tsv;." --collect-all pyffi --exclude-module PIL \
  --python-option "hash_seed=0" --python-option "X utf8" anim/build_all.py > ../pyi.log 2>&1 || { tail -30 ../pyi.log; exit 1; }
tr -d '\r' < ../pyi.log | grep -E "ERROR|not found|completed successfully" | grep -v "Library .* required via ctypes" || true
R=$W/release
rm -rf "$R" && cp -r "$W/dist/NVCombatAnimBuilder" "$R" && mkdir -p "$R/havok"
cp -r "$W/havok/havok_toolset.exe" "$W/havok/modules" "$W/havok/LICENSE" "$W/havok/README.md" "$R/havok/"
cp "$HERE/builder/SOURCE.txt" "$R/havok/"
cp "$HERE/builder/README.txt" "$R/"
cp "$HERE/../release/THIRD_PARTY_NOTICES.txt" "$R/"  # the licences of what the exe bundles (Python, NumPy, PyFFI, PyInstaller)
sed -i 's/$/\r/' "$R/README.txt" "$R/havok/SOURCE.txt" "$R/THIRD_PARTY_NOTICES.txt"
ls -la "$R" "$R/havok"; du -sh "$R"
