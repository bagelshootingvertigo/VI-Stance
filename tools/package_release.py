"""Package VI-Stance, its F6 panel and the phone app in one ZIP. Never distribute modified VISE components."""
from pathlib import Path
import argparse
import hashlib
import json
import re
import struct
import zipfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--version', default='v0.8.3-alpha.1')
parser.add_argument('--binary', type=Path, default=root/'build/Release/vi-stance.asi')
parser.add_argument('--out', type=Path, default=root/'dist')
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
# Keep the atlas lookup tables and pictures from the same pinned release.
files['plugins/vi-stance/PHONE-APP-README.md'] = root/'phone-app/README.md'
phone = root/'phone-app/scripts/lib'
for name in ('vise_stance_app.luau', 'vise_stance_icon.png', 'vise_stance_scan.png'):
    files['scripts/lib/'+name] = phone/name
# The phone app's switches in the game's Settings run as their own script with their own store.
files['scripts/vise_stance_settings.luau'] = root/'phone-app/scripts/vise_stance_settings.luau'
assets = {'vise_stance_cars.luau', 'vise_stance_rims.luau', 'vise_stance_rimpics.luau'}
assets.update(f'vise_stance_cars_{i}.png' for i in range(1, 7))
assets.update(f'vise_stance_rims_{i}.png' for i in range(1, 4))
if not args.phone_assets.is_dir():
    parser.error('Run python tools/fetch_phone_assets.py before packaging')
for name in sorted(assets):
    files['scripts/lib/'+name] = args.phone_assets/name
for member, source in files.items():
    if not source.is_file() or source.is_symlink() or not source.stat().st_size:
        parser.error('Missing, empty or unsafe release file: '+member)
assert not any(Path(name).name in {'vise-menu.asi','vise-luau.asi','vise_core.dll','xinput1_4.dll'} for name in files)
args.out.mkdir(parents=True, exist_ok=True)
archive = args.out/f'VI-Stance-{args.version}-windows-x64.zip'
with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED) as z:
    for member, source in files.items():
        z.write(source, member)
with zipfile.ZipFile(archive) as z:
    assert z.namelist() == list(files)
    for member, source in files.items():
        assert z.read(member) == source.read_bytes(), 'Corrupt release member: '+member
sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
digest = sha(archive)
(args.out/'SHA256SUMS.txt').write_text(f'{digest}  {archive.name}\n', encoding='ascii')
print(json.dumps({'archive': str(archive), 'archive_sha256': digest,
                  'plugin_sha256': sha(args.binary), 'members': sorted(files)}, indent=2))
