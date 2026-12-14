#!/bin/sh
# exports every rim of rims.txt (first variant that works: _hi, plain, _mid), then renders them face-on
# usage: sh rims_all.sh <game dir>   (from stance-tools)
G="$1"; R=levels.rpf/levels/americas/vehicles/vehicles_wheels.rpf
O=openrage/openrage-v0.8.0-windows-x86_64/openrage.exe
mkdir -p work/rimglb; : > work/rimglb/failed.txt
while read -r n; do
    [ -z "$n" ] && continue
    [ -f "work/rimglb/$n.glb" ] && continue
    ok=0
    for suf in _hi "" _mid; do
        if "$O" model --game "$G" "$R/$n$suf.#dr" -o "$(cygpath -w "$PWD/work/rimglb/$n.glb")" > /dev/null 2>&1; then ok=1; break; fi
    done
    [ $ok = 1 ] || echo "$n" >> work/rimglb/failed.txt
done < work/rims.txt
echo "exported: $(ls work/rimglb/*.glb | wc -l), failed: $(wc -l < work/rimglb/failed.txt)"
W=$(cygpath -w "$PWD/work")
blender-5.3.1-windows-x64/blender.exe -b --factory-startup --python pipeline/render_rims.py -- "$W\\rimglb" "$W\\rimpng" 192 -x 2>&1 | grep -c "^OK"
echo "rendered: $(wc -l < work/rimpng/meta.txt)"
