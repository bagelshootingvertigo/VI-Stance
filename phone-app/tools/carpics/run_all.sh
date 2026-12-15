#!/bin/sh
# The whole run: export every road vehicle, render it from the side, pack the atlases.
# usage: sh run_all.sh <game dir>     (results in ../work/out, a look at them in ../work/sheets)
set -eu
# STANCE_TOOLS: the folder with openrage/ and blender-5.3.1-windows-x64/; work/ is made there
ROOT=${STANCE_TOOLS:-$(cd "$(dirname "$0")/.." && pwd)}
HERE=$(cd "$(dirname "$0")" && pwd)
B="$ROOT/blender-5.3.1-windows-x64/blender.exe"
W=$(cygpath -w "$ROOT/work")
STANCE_TOOLS="$ROOT" sh "$HERE/export.sh" "$1" "$ROOT/work/glb"
"$B" -b --factory-startup --python "$HERE/render.py" -- "$W\\glb" "$W\\png" 2>&1 | grep -E "^(OK|FAIL)" | grep -c OK
"$B" -b --factory-startup --python "$HERE/pack.py" -- "$W\\png" "$W\\out" "$W\\sheets" 2>&1 | grep -E "PACKED|Traceback"
