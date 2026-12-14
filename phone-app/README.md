# Stance: a phone app for VI-Stance (optional)

This folder is optional: VI-Stance works without it, with its F6 panel. Its own home and releases (with the
car and rim pictures): https://github.com/bagelshootingvertigo/vise-stance.

An app on the GTA VI phone (VISE 0.5.0) for [VI-Stance](https://github.com/embrayage/VI-Stance) by embrayage,
in the style of an air-suspension controller. It replaces VI-Stance's F6 panel; the VI-Stance plugin itself
is not changed.

- **Home:** an air-ride controller. Its screen always shows the car you sit in from the side: a picture
  rendered from the game's own model of that car (see "Car pictures"), its wheels read live from their
  bones, so lowering, lifting and bigger wheels show as they are. A car without a picture is measured
  once with rays and drawn from that. Under the car: three presets (tap A to go there, hold A to save the
  current stance). Below the screen, every part looks the same: two rubber pads of two grey keys, the
  STANCE badge between them, the pad's name on the left and its value on the right. The badge (A, or
  left/right on it) switches the part: Air (ride height), Camber, Track, Wheel size, Wheel width (front pad
  and rear pad, arrow keys: A presses, held it keeps going; left/right step too), Automatic, Sequence and
  Profile (word keys).
- **Automatic:** VI-Stance's Airfit automatic mode: On/Off and the presets for driving, stopped and parked
  (engine off).
- **Sequence:** the order in which the axles move and the duration.
- **Profile:** save, reload, reset all, delete (delete asks a second time).

Controls are the D-pad / arrow keys, A / Enter and B / Backspace or Escape. With a DualSense that VISE
does not see, the game's own menu buttons work too. Keyboard binds for presets are left out on purpose.
Words follow the game's language (de, en, fr, es, it, pt, pl).

Stance puts its own icon on the phone (`scripts/lib/vise_stance_icon.png`). The phone has room for one
mod icon; with the phone folder (vise-apps) installed, the icon goes into the folder with any other mod app.

On foot the app shows the car you left while VI-Stance keeps it selected. The original VI-Stance ends the
selection on exit; a VI-Stance with on-foot selection keeps it within 30 m, and the app then works beside the car.

## How it works

VI-Stance's plugin writes its status into a 512-byte block (protocol 4) and reads commands from its
panel script's store (`scripts/.data/vi_stance.json`). This app is that panel script:

- `ui/vi_stance.luau` replaces VI-Stance's UI template (`plugins/vi-stance/ui/vi_stance.luau`). At
  startup the plugin fills in its address and session and installs it as `scripts/vi_stance.luau`.
- That template is a small loader: it starts `scripts/lib/vise_stance_app.luau`, which holds the app.

The app sends the same commands as VI-Stance's own panel, so plugin and app must speak the same protocol.
When VI-Stance changes it, the app shows "VI-Stance is not running" until it is updated.

## Install (game closed)

1. VI-Stance 0.8.1-alpha.1 as its README says: `plugins/vi-stance.asi` and `plugins/vi-stance/` into the
   runner folder (`Larp/bin`). Leave out VI-Stance's `scripts/` file; the plugin writes it itself.
2. Download `vise-stance-<version>.zip` from the [releases](https://github.com/bagelshootingvertigo/vise-stance/releases)
   and copy the contents of its `bin\` folder into that runner folder, replacing
   `plugins/vi-stance/ui/vi_stance.luau`:
   ```
   bin\plugins\vi-stance\ui\vi_stance.luau
   bin\scripts\lib\vise_stance_app.luau
   bin\scripts\lib\vise_stance_icon.png
   bin\scripts\lib\vise_stance_scan.png
   bin\scripts\lib\vise_stance_cars.luau, vise_stance_cars_1.png ... vise_stance_cars_6.png
   bin\scripts\lib\vise_stance_rims.luau, vise_stance_rimpics.luau, vise_stance_rims_1.png ... vise_stance_rims_3.png
   ```
   VISE's `ui_kit_draw.luau`, `ui_kit_font.luau` and `ui_kit_atlas.png` must be in `scripts/lib/` too (VISE's
   runner bundle has them).
3. In `vise.ini`, set `enable_overlay = true` and `enable_luau_watch = true` (VI-Stance needs both).

From this repository instead of the zip: the same files, but the car and rim pictures are not in the
repository; make them with `tools/carpics/` (see "Car pictures"). Without them every car is drawn from
its scan and the rims plainly.

## Car pictures

The release zip has them. `tools/carpics/` makes them once on your PC, outside the game, from your own game
files. Needs OpenRAGE 0.8.0 (reads the game files, only reading) and Blender 5.3 (portable zip), both
unpacked in one folder (`STANCE_TOOLS`):

    STANCE_TOOLS=<that folder> sh tools/carpics/run_all.sh <GTA VI folder>

It exports the body of every road vehicle (`export.sh`), renders it from the side, front to the right,
orthographic (`render.py`), and packs the pictures into 2048x2048 atlases with the table the app reads
(`pack.py`): `work/out/` holds the files for `scripts/lib/`, `work/sheets/` one look at each atlas.
A second run only does what is new. Cars OpenRAGE cannot read yet are listed in `work/glb/failed.txt`.
The rims the same way: `sh tools/carpics/rims_all.sh <GTA VI folder>` (`render_rims.py`, `pack_rims.py`,
`rims_table.py`).

## Tests

`tests/stance_test.luau` runs the app against a fake VISE and a fake VI-Stance plugin. The fake plugin
parses the commands file as the real one does and writes the same status block. Run it with Trailer
Hoes' Luau runner:

    ..\vise-trailer\build\tests\luau_runner.exe tests\stance_test.luau scripts\lib ..\vise-trailer\tests\lib

`sh tests/preview.sh <runner> <VISE scripts/lib>` writes `preview.html`, which shows each page as the
tests drew it, with VISE's UI kit atlas.

## License

The app is under VI-Stance's MIT license ([../LICENSE](../LICENSE)). The car and rim pictures in its release zip
are made from the game's models and are not covered by that license. It speaks
VI-Stance's documented UI protocol. It is not affiliated with Rockstar Games, Take-Two or any maker
of air-suspension systems.
