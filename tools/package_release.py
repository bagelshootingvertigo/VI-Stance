"""Package only VI-Stance and its dedicated UI. Never distribute modified VISE components."""
from pathlib import Path
import argparse
import hashlib
import json
import re
import struct
import zipfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--version', default='v0.8.2-alpha.1')
parser.add_argument('--binary', type=Path, default=root/'build/Release/vi-stance.asi')
parser.add_argument('--out', type=Path, default=root/'dist')
parser.add_argument('--phone-addon',action='store_true',help='Package only the optional phone addon')
parser.add_argument('--phone-assets',type=Path,default=root/'build/phone-assets',help='Matching atlases/tables prepared with tools/fetch_phone_assets.py')
args = parser.parse_args()
if not re.fullmatch(r'v\d+\.\d+\.\d+(?:-[a-zA-Z0-9.]+)?', args.version):
    parser.error('Invalid release version')
data = args.binary.read_bytes()
assert data[:2] == b'MZ', 'Plugin is not a PE binary'
pe = struct.unpack_from('<I', data, 0x3c)[0]
assert data[pe:pe+4] == b'PE\0\0' and struct.unpack_from('<H', data, pe+4)[0] == 0x8664, 'Expected Windows x64'
assert args.version.removeprefix('v').encode('ascii') in data, 'Plugin version does not match package version'
template = (root/'ui/vi_stance.luau').read_text(encoding='utf-8')
assert 'VI-Stance '+args.version.removeprefix('v') in template, 'UI version does not match package version'
files = {
    'plugins/vi-stance.asi': args.binary,
    'plugins/vi-stance/README.md': root/'README.md',
    'plugins/vi-stance/CHANGELOG.md': root/'CHANGELOG.md',
    'plugins/vi-stance/LICENSE': root/'LICENSE',
    'plugins/vi-stance/THIRD-PARTY-NOTICES.txt': root/'THIRD-PARTY-NOTICES.txt',
    'plugins/vi-stance/licenses/VISE-MIT.txt': root/'vendor/VISE/LICENSE',
    'plugins/vi-stance/docs/profiles.md': root/'docs/profiles.md',
    'plugins/vi-stance/docs/geometry.md': root/'docs/geometry.md',
    'plugins/vi-stance/docs/ui.md': root/'docs/ui.md',
    'plugins/vi-stance/docs/airfit.md': root/'docs/airfit.md',
    'plugins/vi-stance/ui/vi_stance.luau': root/'ui/vi_stance.luau',
}
if args.phone_addon:
    files={'scripts/lib/'+p.name:p for p in (root/'phone-app/scripts/lib').iterdir() if p.is_file() and p.suffix in {'.luau','.png'}}
    expected={'vise_stance_cars.luau','vise_stance_rims.luau','vise_stance_rimpics.luau'}
    expected|={f'vise_stance_cars_{i}.png' for i in range(1,7)}
    expected|={f'vise_stance_rims_{i}.png' for i in range(1,4)}
    assert args.phone_assets.is_dir(), 'Run python tools/fetch_phone_assets.py before packaging the addon'
    for name in sorted(expected):
        p=args.phone_assets/name
        assert p.is_file() and not p.is_symlink(), 'Missing/unsafe phone asset: '+name
        files['scripts/lib/'+name]=p
    files.update({
        'plugins/vi-stance/PHONE-APP-README.md':root/'phone-app/README.md',
        'plugins/vi-stance/LICENSE':root/'LICENSE',
        'plugins/vi-stance/THIRD-PARTY-NOTICES.txt':root/'THIRD-PARTY-NOTICES.txt',
    })
assert not any(Path(name).name in {'vise-menu.asi','vise-luau.asi','vise_core.dll','xinput1_4.dll'} for name in files)
args.out.mkdir(parents=True, exist_ok=True)
archive = args.out/(f'VI-Stance-{args.version}-'+('phone-addon.zip' if args.phone_addon else 'windows-x64.zip'))
with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED) as z:
    for member, source in files.items():
        z.write(source, member)
with zipfile.ZipFile(archive) as z:
    assert set(z.namelist()) == set(files)
    assert z.testzip() is None
    if not args.phone_addon:assert z.read('plugins/vi-stance.asi') == data
sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
checksums=args.out/'SHA256SUMS.txt'
lines=checksums.read_text(encoding='ascii').splitlines() if checksums.exists() else []
entries={line.split()[1]:line.split()[0] for line in lines if len(line.split())==2 and f'VI-Stance-{args.version}-' in line.split()[1]}
entries[archive.name]=sha(archive)
checksums.write_text(''.join(f'{digest}  {name}\n' for name,digest in sorted(entries.items())),encoding='ascii')
print(json.dumps({'archive': str(archive), 'archive_sha256': sha(archive),
                  'plugin_sha256': sha(args.binary), 'members': sorted(files)}, indent=2))
