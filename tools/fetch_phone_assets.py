"""Fetch checksum-pinned optional phone pictures/tables, never a compiled plugin."""
from pathlib import Path
import argparse,hashlib,json,urllib.request,zipfile
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--archive',type=Path)
args=parser.parse_args()
archive=args.archive or root/'work/phone-assets/vise-stance-0.4.2-assets.zip'
digest='76bf466ac9eeb7cad2a799d0bb6a4597ab8c0b076d39f75780bdc19733b8ac85'
if not archive.exists():
    archive.parent.mkdir(parents=True,exist_ok=True)
    urllib.request.urlretrieve('https://github.com/bagelshootingvertigo/vise-stance/releases/download/v0.4.2/vise-stance-0.4.2-assets.zip',archive)
if hashlib.sha256(archive.read_bytes()).hexdigest()!=digest:raise RuntimeError('Phone assets checksum mismatch')
expected={'vise_stance_cars.luau','vise_stance_rims.luau','vise_stance_rimpics.luau'}
expected|={f'vise_stance_cars_{i}.png' for i in range(1,7)}
expected|={f'vise_stance_rims_{i}.png' for i in range(1,4)}
out=root/'build/phone-assets';out.mkdir(parents=True,exist_ok=True)
found={}
with zipfile.ZipFile(archive) as z:
    if z.testzip() is not None:raise RuntimeError('Damaged phone assets archive')
    for member in z.namelist():
        if member.endswith('/') or '/scripts/lib/' not in member:continue
        name=Path(member).name
        if name not in expected or name in found:raise RuntimeError('Unexpected/duplicate phone asset: '+member)
        data=z.read(member);(out/name).write_bytes(data);found[name]=hashlib.sha256(data).hexdigest()
if set(found)!=expected:raise RuntimeError('Phone assets archive is incomplete')
print(json.dumps({'source':'bagelshootingvertigo/vise-stance v0.4.2 assets','archive_sha256':digest,'directory':str(out),'files':found},indent=2))
