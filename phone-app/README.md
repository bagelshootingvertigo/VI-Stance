# Stance: a phone app for VI-Stance (optional)

This folder is optional and comes in addition to the F6 panel: VI-Stance works as before without it. Its own
home and releases (with the car and rim pictures): https://github.com/bagelshootingvertigo/vise-stance.

An app on the GTA VI phone (VISE 0.5.0) for [VI-Stance](https://github.com/embrayage/VI-Stance) by embrayage,
in the style of an air-suspension controller. It comes in addition to VI-Stance's F6 panel, which keeps
working; the VI-Stance plugin itself is not changed.

- **Home:** an air-ride controller. Its screen always shows the car you sit in from the side: a picture
  rendered from the game's own model of that car (see "Car pictures"), its wheels read live from their
  bones, so lowering, lifting and bigger wheels show as they are. A car without a picture is measured
  once with rays and drawn from that. Under the car: three presets (tap A to go there, hold A to save the
  current stance). Below the screen, every part looks the same: two rubber pads of two grey keys, the
  STANCE badge between them, the pad's name on the left and its value on the right. The badge (A, or
  left/right on it) switches the part: Air (ride height), Camber, Track, Wheel size, Wheel width (front pad
  and rear pad, arrow keys: A presses, held it keeps going; left/right step too), Automatic, Sequence and
  Profile (word keys). Which of them the badge offers is switched in the game's Settings, tab **Mod settings** (see below).
- **Automatic:** VI-Stance's Airfit automatic mode: On/Off and the presets for driving, stopped and parked
  (engine off).
- **Sequence:** the order in which the axles move and the duration.
- **Profile:** save, reload, reset all, delete (delete asks a second time).

Controls are the D-pad / arrow keys, A / Enter and B / Backspace or Escape. With a DualSense that VISE
does not see, the game's own menu buttons work too. Keyboard binds for presets are left out on purpose.
Words follow the game's language (de, en, fr, es, it, pt, pl).

**Mod settings (0.5.0):** the game's Settings get a tab **Mod settings** with a section **Stance phone app** and a switch per part, the game's own switches. That tab comes from [vise-apps](https://github.com/bagelshootingvertigo/vise-apps) 0.2.0 (optional; without it the parts chosen last stay). A part
switched off is not offered on the phone; F6 keeps every part. **Camber and Wheel width are off at first**
(players set them with F6); switch them on to adjust them on the phone too. With every part off, the app
still shows the car and its profile part. The switches are offered by `scripts/vise_stance_settings.luau`, a
script of its own, on VISE's event bus (`vise-mod-settings:offer` / `set`): it keeps the choice in its own store (`scripts/.data/vise_stance_settings.json`) and tells
the app on VISE's event bus (`vise_stance.parts`; the app asks with `vise_stance.parts?`). The panel
script's store is not used for it, as the plugin accepts only its commands there. Without that script the app
keeps camber and wheel width off and says so once in `vise.log`. The switches follow the game's language.

Stance puts its own icon on the phone (`scripts/lib/vise_stance_icon.png`). The phone has room for one
mod icon; with the phone folder (vise-apps) installed, the icon goes into the folder with any other mod app.

**On foot** the app shows the car you left only while VI-Stance keeps it selected. VI-Stance 0.8.1-alpha.1 ends the
selection when you get out, so there the app (like the F6 panel) needs you in the car. Control on foot, within
30 m of the car, needs a VI-Stance with on-foot selection (proposed: embrayage/VI-Stance#2); the app is ready
for it.

## How it works

VI-Stance's plugin writes its status into a 512-byte block (protocol 4) and reads commands from its
panel script's store (`scripts/.data/vi_stance.json`). The app runs in that panel script, beside the panel:

- VI-Stance's own UI template (`../ui/vi_stance.luau`, the F6 panel) starts `scripts/lib/vise_stance_app.luau`
  when it is installed, in the same script; without it the panel runs alone, as before.
- The app sends its commands through the panel's own queue, so F6 and the phone never overwrite each other.

The app sends the same commands as VI-Stance's own panel, so plugin and app must speak the same protocol.
When VI-Stance changes it, the app shows "VI-Stance is not running" until it is updated.

## Install (game closed)

Extract the **VI-Stance-v0.8.3-alpha.1-windows-x64.zip** release beside the runner
executable. The plugin, F6 panel, phone app, icon, pictures and lookup tables are
all included. The phone needs official VISE 0.5.0+, Luau and the UI kit below.
To disable it, rename `scripts/lib/vise_stance_app.luau` to
`vise_stance_app.luau.disabled`. F6 remains available.

### Manual installation from source

1. VI-Stance as its README says (a version whose `ui/vi_stance.luau` starts the phone app): `plugins/vi-stance.asi` and `plugins/vi-stance/` into the
   runner folder (`Larp/bin`). Leave out VI-Stance's `scripts/` file; the plugin writes it itself.
2. Copy this folder's `scripts/vise_stance_settings.luau` into the runner's `scripts/` and its `scripts/lib/` files into the runner's `scripts/lib/` (or take them from a
   [release zip](https://github.com/bagelshootingvertigo/vise-stance/releases), which has the car and rim
   pictures too). VISE's `ui_kit_draw.luau`, `ui_kit_font.luau` and `ui_kit_atlas.png` must be in `scripts/lib/`
   as well (VISE's runner bundle has them).
3. In `vise.ini`, set `enable_overlay = true` and `enable_luau_watch = true` (VI-Stance needs both).

The car and rim pictures are not in this repository (they are rendered from the game's models). Without them
the app still works: every car is drawn from its scan and the rims plainly. Get them one of two ways (see
"Car pictures").

## Car pictures

The app needs nine picture atlases next to its tables, all in the runner's `scripts/lib/`:

    vise_stance_cars_1.png ... vise_stance_cars_6.png   the cars, from the side
    vise_stance_rims_1.png ... vise_stance_rims_3.png   the rims, face-on
    vise_stance_cars.luau, vise_stance_rimpics.luau     where each car and rim sits in the atlases

The two tables are in this repository and match the release's atlases. Atlases you make yourself come with
their own tables: always copy the pictures and the tables of one source together.

### The easy way: download them

1. Download `vise-stance-<version>-assets.zip` from the
   [releases](https://github.com/bagelshootingvertigo/vise-stance/releases).
2. Close the game and copy the contents of the zip's `bin\` folder into the runner's folder (`Larp/bin`),
   replacing the files: it holds `scripts\lib\` with the nine atlases and the tables that go with them.

### Making them yourself

Everything runs on your PC, outside the game, and only reads the game files.

1. Make one tools folder, for example `C:\stance-tools`, and unpack into it:
   - [OpenRAGE 0.8.0](https://github.com/Two-Play/openRAGE/releases/tag/v0.8.0)
     (`openrage-v0.8.0-windows-x86_64.zip`) into a folder `openrage`, so that this file exists:
     `C:\stance-tools\openrage\openrage-v0.8.0-windows-x86_64\openrage.exe`
   - [Blender 5.3.1](https://download.blender.org/release/Blender5.3/blender-5.3.1-windows-x64.zip)
     (the portable zip), so that this file exists: `C:\stance-tools\blender-5.3.1-windows-x64\blender.exe`
2. Open Git Bash (it comes with Git for Windows) in this repository's `phone-app` folder and run, with your
   own GTA VI folder (the one with `game_scarlett_master.exe`):

       export STANCE_TOOLS=/c/stance-tools
       sh tools/carpics/run_all.sh 'C:\path\to\GTA VI'
       sh tools/carpics/rims_all.sh 'C:\path\to\GTA VI'

3. Copy everything in `C:\stance-tools\work\out\` (cars) and `C:\stance-tools\work\rimout\` (rims) into the
   runner's `scripts\lib\`, replacing the tables there.

What they do: `run_all.sh` exports the body of every road vehicle (`export.sh`), renders it from the side,
front to the right, orthographic (`render.py`), and packs the pictures into 2048x2048 atlases with their
table (`pack.py`); `work/sheets/` has one look at each atlas. `rims_all.sh` lists every rim model in the
game's `vehicles_wheels.rpf`, exports and renders each face-on (`render_rims.py`) and packs them
(`pack_rims.py`). A second run only does what is new. Models OpenRAGE cannot read yet are listed in
`work/glb/failed.txt` and `work/rimglb/failed.txt`; the app draws those from the scan.

`vise_stance_rims.luau` (which rim model each wheel mod item shows) is in this repository and does not need
remaking; `rims_table.py` rebuilds it from a list of rim models and a list of the game's wheel-slot item
hashes, should a game update add wheels.

## Tests

`tests/stance_test.luau` runs the app against a fake VISE and a fake VI-Stance plugin. The fake plugin
parses the commands file as the real one does and writes the same status block. It loads `../ui/vi_stance.luau`, so
the F6 panel runs in it too. From this folder, with a Luau runner that offers `__load_script` (the one of
[vise-trailer](https://github.com/bagelshootingvertigo/vise-trailer), `build\tests\luau_runner.exe`) and VISE's
UI-kit scripts copied to `tests\lib\`:

    luau_runner.exe tests\stance_test.luau scripts\lib tests\lib

`sh tests/preview.sh <runner> <VISE scripts/lib>` writes `preview.html`, which shows each page as the
tests drew it, with VISE's UI kit atlas.

## License

The app is under VI-Stance's MIT license ([../LICENSE](../LICENSE)). The car and rim pictures in its release zip
are made from the game's models and are not covered by that license. It speaks
VI-Stance's documented UI protocol. It is not affiliated with Rockstar Games, Take-Two or any maker
of air-suspension systems.
