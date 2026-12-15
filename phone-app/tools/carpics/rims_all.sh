#!/bin/sh
# The whole rim run: list every rim model of the game, export each (first variant that works: _hi, plain,
# _mid), render it face-on and pack the atlases with the table the app reads.
# usage: sh rims_all.sh <game dir> [names...]   (no names: all; results in work/rimout, as run_all.sh)
set -u
# STANCE_TOOLS: the folder with openrage/ and blender-5.3.1-windows-x64/; work/ is made there
ROOT=${STANCE_TOOLS:-$(cd "$(dirname "$0")/.." && pwd)}
HERE=$(cd "$(dirname "$0")" && pwd)
O="$ROOT/openrage/openrage-v0.8.0-windows-x86_64/openrage.exe"
B="$ROOT/blender-5.3.1-windows-x64/blender.exe"
G="$1"; shift
R=levels.rpf/levels/americas/vehicles/vehicles_wheels.rpf
WK="$ROOT/work"
mkdir -p "$WK/rimglb"
if [ $# -gt 0 ]; then
    printf '%s\n' "$@" > "$WK/rims.txt"
else
    "$O" ls --game "$G" "$R" > "$WK/rims_ls.txt" 2>&1
    awk '{print $NF}' "$WK/rims_ls.txt" | grep '^rim_' | sed -E 's/_(hi|mid)\.#dr$//; s/\.#dr$//' | sort -u > "$WK/rims.txt"
fi
: > "$WK/rimglb/failed.txt"
while read -r n; do
    [ -z "$n" ] && continue
    [ -s "$WK/rimglb/$n.glb" ] && continue
    ok=0
    for suf in _hi "" _mid; do
        if "$O" model --game "$G" "$R/$n$suf.#dr" -o "$(cygpath -w "$WK/rimglb/$n.glb")" > /dev/null 2>&1 \
            && [ -s "$WK/rimglb/$n.glb" ]; then ok=1; break; fi
    done
    [ $ok = 1 ] || echo "$n" >> "$WK/rimglb/failed.txt"
done < "$WK/rims.txt"
echo "exported: $(ls "$WK"/rimglb/*.glb 2>/dev/null | wc -l), failed: $(wc -l < "$WK/rimglb/failed.txt")"
W=$(cygpath -w "$WK")
"$B" -b --factory-startup --python "$HERE/render_rims.py" -- "$W\\rimglb" "$W\\rimpng" 192 -x 2>&1 | grep -c "^OK"
echo "rendered: $(wc -l < "$WK/rimpng/meta.txt")"
"$B" -b --factory-startup --python "$HERE/pack_rims.py" -- "$W\\rimpng" "$W\\rimout" 2>&1 | grep -E "PACKED|atlas|Traceback"
echo "done: $WK/rimout"
