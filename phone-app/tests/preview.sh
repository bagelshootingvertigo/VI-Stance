#!/bin/sh
# Builds preview.html: the app's pages as the tests draw them, rendered with VISE's UI kit atlas.
# Usage (from the vise-stance folder): sh tests/preview.sh <luau_runner.exe> <vise lib dir with ui_kit_atlas.png>
RUNNER=$1; LIB=$2
"$RUNNER" tests/preview.luau scripts/lib "$LIB" > build-preview.txt 2>&1 || { tail -5 build-preview.txt; exit 1; }
{
echo '<!DOCTYPE html><html><head><meta charset="utf-8"><title>Stance preview</title><style>body{background:#222;color:#ccc;font-family:sans-serif;margin:16px}div.p{display:inline-block;margin:8px;text-align:center}canvas{width:400px;height:699px;border-radius:24px;border:6px solid #000;background:#000}</style></head><body><div id="out"></div><script>'
printf 'const ATLAS="data:image/png;base64,%s";\n' "$(base64 -w0 "$LIB/ui_kit_atlas.png")"
echo 'const PAGES={'
awk '/^PAGE /{if(n)print "],"; printf "\"%s\":[", $2; n=1; next} /^SPR /{printf "[%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s],", $2,$3,$4,$5,$6,$7,$8,$9,$10,$11,$12,$13,$14} END{print "]"}' build-preview.txt
echo '};'
cat <<'JS'
const img=new Image();img.onload=()=>{const W=690,H=1206;for(const [name,list] of Object.entries(PAGES)){const d=document.createElement('div');d.className='p';const c=document.createElement('canvas');c.width=W;c.height=H;d.appendChild(c);d.appendChild(document.createElement('br'));d.appendChild(document.createTextNode(name));document.getElementById('out').appendChild(d);const g=c.getContext('2d');const off=document.createElement('canvas');const o=off.getContext('2d');for(const s of list){const [nx,ny,nw,nh,rot,r,gg,b,a,u1,v1,u2,v2]=s;const w=nw*W,h=nh*H;if(w<0.5||h<0.5)continue;if(u1==0&&v1==0&&u2==1&&(v2==1||v2<0.2)){const x0=nx*W-w/2,y0=ny*H-h/2,N=Math.max(1,Math.round(60*(v2-v1)));for(let i=0;i<N;i++){const y=y0+(i+2/4)*h/N;g.fillStyle="rgba(0,0,0,0.5)";g.fillRect(x0,y,w,h/(4*N));g.fillStyle="rgba(0,0,0,0.25)";g.fillRect(x0,y+h/(4*N),w,h/(4*N));}continue;}const sx=u1*img.width,sy=v1*img.height,sw=(u2-u1)*img.width,sh=(v2-v1)*img.height;off.width=Math.ceil(w);off.height=Math.ceil(h);o.clearRect(0,0,off.width,off.height);o.globalCompositeOperation='source-over';o.drawImage(img,sx,sy,sw,sh,0,0,w,h);o.globalCompositeOperation='source-in';o.fillStyle=`rgba(${r},${gg},${b},${a/255})`;o.fillRect(0,0,off.width,off.height);g.save();g.translate(nx*W,ny*H);g.rotate(rot);g.drawImage(off,-w/2,-h/2,w,h);g.restore();}}};img.src=ATLAS;
JS
echo '</script></body></html>'
} > preview.html
rm -f build-preview.txt
echo "preview.html written"
