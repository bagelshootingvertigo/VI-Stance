#!/bin/sh
# Exports every road vehicle's body from the game files as .glb (OpenRAGE, reads the game only).
# usage: sh export.sh <game dir> <out dir> [names...]   (no names: all)
set -u
# STANCE_TOOLS: the folder with openrage/ and blender-5.3.1-windows-x64/ (default: this folder's parent)
HERE=${STANCE_TOOLS:-$(cd "$(dirname "$0")/.." && pwd)}
O="$HERE/openrage/openrage-v0.8.0-windows-x86_64/openrage.exe"
G="$1"; OUT="$2"; shift 2
mkdir -p "$OUT"
LIST="$HERE/ft_all.txt"
[ -s "$LIST" ] || "$O" find --game "$G" ".#ft" > "$LIST"
grep -E '/vehicles/vehicles_(ambulance|bus|cars_[^/]*|coastguard|construction|farm|fire|industrial|military|motorbikes|police|quads|security|trucks|utility|vans)\.rpf/' "$LIST" > "$OUT/land.txt"
# one body per car: name_hi, else name, else name_mid
sed 's#.*/##; s/\.\#ft$//' "$OUT/land.txt" | sed -E 's/_(hi|mid|lo|lod|vlo)$//' | grep -E '^[a-z0-9]+$' | sort -u > "$OUT/names.txt"
[ $# -gt 0 ] && printf '%s\n' "$@" > "$OUT/names.txt"
ok=0; bad=0; : > "$OUT/failed.txt"
while read -r n; do
  [ -s "$OUT/$n.glb" ] && { ok=$((ok+1)); continue; }
  done1=""
  # the finest of its models that OpenRAGE reads (some _hi ones it cannot yet)
  for suf in _hi "" _mid; do
    p=$(grep -E "/$n$suf\\.#ft\$" "$OUT/land.txt" | head -1)
    [ -n "$p" ] || continue
    if "$O" model --game "$G" "$p" -o "$OUT/$n.glb" >/dev/null 2>&1 && [ -s "$OUT/$n.glb" ]; then
      done1=1; break
    fi
  done
  if [ -n "$done1" ]; then
    ok=$((ok+1))
  else
    bad=$((bad+1)); echo "$n" >> "$OUT/failed.txt"
  fi
done < "$OUT/names.txt"
echo "exported $ok, failed $bad"
