# Changelog

## Unreleased — Phone parts under Mod settings

- Choose which parts the Stance phone app offers in the game's Settings, tab **Mod settings**, section **Stance phone
  app** (the tab comes from vise-apps 0.2.0, optional): a switch per part (Height, Camber, Track, Wheel size, Wheel width, Automatic, Sequence, Profile).
  **Camber and Wheel width are off at first** (set them with F6, or switch them on). F6 keeps every part.
- New `phone-app/scripts/vise_stance_settings.luau` (in the ZIP as `scripts/vise_stance_settings.luau`) owns the
  switches and keeps the choice in its own store; it offers them to the Mod settings tab and tells the app on
  VISE's event bus. No VISE Settings rows: they did not show in game. The panel
  script's store stays commands-only, as the plugin requires. The switches follow the game's language.
- Phone app 0.5.0 also brings the phone app changes of vise-stance 0.4.2: on a motorbike the badge offers
  only wheel size, wheel width and profile and no ride height is shown; car pictures of 17 motorbikes and
  3 quads (`tools/carpics/export.sh` exports them); the game's menu buttons are read beside VISE's pad at
  all times and `vise.log` names the controller VISE reads.
- Tests: 143 checks in `phone-app/tests/stance_test.luau`, including the Mod settings switches with the real
  settings script on a fake event bus, broken or foreign switches, a reload, a language change and a missing
  settings script.

## v0.8.3-alpha.1 — Saved cars at first appearance, Airfit and phone bundle

- Ship one Windows ZIP containing VI-Stance, F6, the optional phone interface
  and its matching car/rim tables and pictures. Official VISE remains separate.
- Detect streamed four-wheel cars within 100 m by exact model and plate before
  entry. Retry late wheel initialization and support automatic Airfit without a
  base profile. Do not select nearby cars in F6 or apply model-wide bike profiles.
- Recheck stationary deliveries after handoff. If normal activation leaves all
  four suspension histories frozen, try one guarded vertical wake (-0.05 m/s).
  In-game tests confirmed a personal car at startup and a fresh Scooter Bros
  delivery. The successful delivery used the normal wake; the extra vertical
  wake has only been verified in simulation.
- Wait 0.5 s after engine shutdown and restart before automatic preset changes.
  Cancel brief reversals and respect manual input during the delay.
- Keep suspension physics active throughout both axle phases, then for a bounded
  0.5 s settling period, so a stopped car reaches the selected pose without a
  throttle nudge. Covers Front first, Rear first and All four, up and down.
- Preserve the easing, axle order, duration, preset values and wheel/contact
  handling. Idle maintenance does not keep waking the car afterward.
- Reapplying an unchanged preset briefly wakes a body stuck at an older pose.
  A temporary native wake failure pauses transition progression.
- Give F6 input priority over the optional phone; opening F6 closes the phone
  tuning view so keys cannot operate both interfaces at once.
- Isolate optional phone tick/unload errors so the F6 controls and input lease
  continue working if the app fails.
- Add sleeping-body regression cases and an actual official-Luau failure test
  to CI. Keep the production SDK unchanged; extend only the headless test host.
- Suspension behavior validated in game by the maintainer on the local test build.

## v0.8.2-alpha.1 — On-foot tuning, optional phone app and motorbike wheels

Contributions by [bagelshootingvertigo](https://github.com/bagelshootingvertigo): [#2](https://github.com/embrayage/VI-Stance/pull/2), [#4](https://github.com/embrayage/VI-Stance/pull/4), [#5](https://github.com/embrayage/VI-Stance/pull/5).

### On-foot selection

- Keep the car just left selected while it is the player's last vehicle and within 30 m, so a UI
  such as a phone app can keep adjusting it on foot. Walking away or entering another vehicle ends
  the selection as before; queued actions still carry the selection generation.

### Optional phone app

- Add `phone-app/`: Stance, an optional app on the in-game phone (VISE 0.5.0) in addition to the F6 panel.
- `ui/vi_stance.luau` starts it when its files are installed and gives it the panel's command queue, so F6 and
  the phone app work side by side. Without the app the panel is unchanged; the plugin is unchanged.

### Motorbike wheel size

- Accept two-wheel vehicles (wheel count 2, front wheel 30 and rear wheel 32) for wheel diameter and
  tire width only, front and rear separately, through the same native Mod Shop dimension, collision,
  contact and tire/rim render-controller path as cars. Height, track, camber and Airfit stay four-wheel
  only: their values are kept but not applied to a motorbike, and Airfit reports "Airfit needs a
  four-wheel car".
- Motorbikes carry no plate data: they are stored per model under the plate `BIKE`. Cars still need
  their real plate; there is no model-wide fallback for them.
- The dimension backend takes the wheel count (2 or 4) instead of assuming four; four-wheel behaviour
  is unchanged. The CPU suite adds a two-wheel scenario (resize, ownership, collision, RESET).
- Tested in game on the Sanchez: diameter and width change front and rear, collision and contacts follow.

### Distribution

- Keep the standard plugin/F6 package separate from the optional phone addon.
- The phone addon includes matching car/rim atlases and tables from the author's v0.4.2 assets release, plus its source app; no third-party compiled plugin is included.
- Preserve the original PR behavior; the separate local F6/phone priority and error-isolation experiment is not included.
- Original author commits remain in history. Official VISE and runner binaries stay unchanged.

## v0.8.1-alpha.1 — Parked / engine-off preset

- Add a per-vehicle Parked preset selector (Off or slot 1/2/3) to Airfit automatic mode.
- Detect actual engine state; engine off takes priority over speed classification.
- Restore Stopped/Moving on engine restart, with the same smooth/ordered transitions.
- Continue Parked detection and animation on tracked vehicles after exit.
- Preserve manual priority until the next real engine/movement-state change.
- Treat unavailable engine reads as unknown, not as engine off.
- Read existing settings with Parked disabled by default; save its optional slot key.
- Extend the 512-byte UI snapshot to protocol 4 with Parked slot and actual mode.
- Leave GTA VI save synchronization out of this release; local persistence is unchanged.
- Ten CPU suites and official Luau/UI integration cover the engine-off/restart flow.


## v0.8.0-alpha.1 — Airfit presets, automatic stance and mouse controls

- Add **Airfit**: three presets per model+plate, containing front/rear height,
  camber and total axle track only. Diameter and tire thickness stay separate.
- Save/apply slots from the UI and configure global preset keys, including
  Ctrl/Shift/Alt combinations. Reserve F6 and reject duplicate bindings.
- Add smooth, interruptible transitions: All four / Front first / Rear first,
  with configurable total duration (default 2 s, range 0.25–10 s).
- Add per-car automatic moving/stopped presets, speed hysteresis, stop delay
  and manual override until the next movement-state change.
- Retain transitions after leaving a car. Compensate native stop/move lowering
  through the captured per-vehicle reference, without stacking both animations.
- Keep full collision rebuilds and spring resets out of frame-by-frame changes.
- Add an independent, clickable HUD pointer and scrolling, without changing
  VISE's shared UI bridge or needing the trainer menu open.
- Mouse operates the UI by default. Hold Ctrl for camera motion; gameplay keys,
  buttons, wheel, movement and triggers remain locked in either mode.
- Reserve F6 at the real game window as well as host imports, preventing runner
  capture toggles that blocked Ctrl camera. Show the Ctrl-camera status in UI.
- Keep existing schema-4 profiles and the legacy preset/binding storage paths;
  rename user-facing and source branding to Airfit. No data migration required.
- No audio events, placeholder sound or VISE/runner binaries are distributed.
- Ten CPU suites and actual official Luau/UI integration pass. Airfit and UI
  clicks were validated in game; the latest Ctrl/F6 correction awaits live confirmation.

## v0.7.1-alpha.1 — wheel collision and suspension fix

- Fix visible resizing of the complete rim+tire assembly through the game's
  per-instance tire/rim mesh controllers; retain separate front/rear settings.
- Replace the scaled suspension-frame workaround with true per-instance cylinder
  collision resizing. Clone shared bounds through the native engine, update radius
  and width, recompute bounds/inertia, refit the compound and then refresh contacts.
- Preserve the original suspension frame scale; camber still rotates it. A native
  refit failure retains pending work for a retry, without modifying global models.
- Limit diameter to **75–120%** (maximum **+20%**), with 1% steps and RESET 100%.
  Wheel width remains **75–150%**, independently from axle track.
- Expand front/rear ride height and total track limits to **−200…+200 mm**,
  retaining 5 mm steps. Camber retains independent 0.1-degree steps.
- Read older valid saved diameters of 121–150% as 120%, without rewriting user
  files or discarding other settings. Explicit Save persists the capped value.
- Keep official VISE unchanged; no experimental animation hook is included.
- Fix suspension locking in the high position after driving with resized wheels:
  actual wheel collision dimensions now follow the requested diameter/width while
  the suspension frame keeps its original scale.
- Nine CPU suites and official Luau/UI integration pass. The maintainer validated
  the corrected suspension in game, including previously problematic sizes.

## v0.7.0-alpha.1 — independent visual wheel dimensions

- Add front/rear diameter for the complete rim+tire assembly and front/rear wheel
  width (thickness), separately from axle track. 1% steps, 75–150%, RESET to 100%.
- Expand the dedicated UI to ten RESET/minus/plus rows; rename the old width rows
  to track so wheel thickness and axle spacing are clearly distinguished.
- Compose per-instance dimension scaling with camber from the original baseline,
  retaining exit/re-entry and recognized rebuild/reset recovery without stacking.
- Save all ten settings in schema 4; read schemas 1/2/3 with neutral 100% wheel
  dimensions without rewriting personal profiles. Only explicit Save upgrades them.
- Eight CPU suites and actual UI/backend integration pass with unmodified official
  VISE Lua 0.3.2 and 0.4.0. No modified VISE components are distributed.
- Dimensions affect rendering only; stock collision/handling dimensions remain
  unchanged. Live wheel rendering and driving validation remain pending.

## v0.6.1-alpha.1 — lock gameplay input while tuning

- Filter only the runner's in-memory keyboard, raw mouse and XInput import paths
  while the dedicated panel is open. Official VISE/Luau UI input stays unfiltered.
- Reserve F6 before dispatch to Larp's WndProc so its native mouse-capture toggle
  no longer fires alongside VI-Stance's open/close shortcut.
- Release on close/unload; drain held exit keys/buttons and expire the lease if
  UI heartbeats stop. Missing UI rendering also closes/releases the panel.
- Preserve pre-existing/late hook chains instead of clearing another menu's lock.
- Eight CPU suites plus official Lua/UI/backend integration pass; required runner
  import paths verified offline. Real in-game input verification remains pending.

## v0.6.0-alpha.2 — reliable rapid UI commands

- Detect command-store changes by bounded contents rather than timestamps.
  Fast atomic replacements can share an NTFS timestamp and must not drop a click.
- Add an explicit same-timestamp replacement regression; retain session/ID replay
  protection and old-vehicle command rejection.

## v0.6.0-alpha.1 — dedicated UI, official VISE unchanged

- Remove the modified VISE Menu companion and its build/distribution path.
- Dedicated F6 window using the official VISE Luau UI APIs: six value rows with
  RESET/minus/plus, keyboard/gamepad navigation and profile actions.
- Retain C++ geometry, transition recovery and existing profile formats.
- Add a session-bound, acknowledged UI command channel and read-only versioned
  snapshot; stale-car commands and previous game-session requests are rejected.
- UI render callbacks never call game natives or write vehicle profiles.
- Seven CPU suites plus actual UI/backend integration using the unmodified official
  Luau runtime pass offline. Standalone layout rendered; live input/mission checks pending.

## v0.5.0-alpha.1 — transition recovery and compact controls

- Recover verified per-wheel bindings after suspension/rig reconstruction,
  preserving recognizable original baselines even when offsets were carried over.
- Resolve the active protagonist and defer writes during player-switch transitions.
- Retry failed profile reads and initially unavailable bindings, including on foot.
- Discover saved last-player vehicles without requiring re-entry; no world scan.
- Six inline rows: front height/camber/width, then rear height/camber/width.
  Each has current value and RESET/minus/plus; Left/Right adjust, Enter/A resets
  only that setting. Camber remains 0.1 degrees; height/width remain 5 mm.
- Include an MIT VISE v0.3.2 menu companion for inline rows; stock-menu fallback
  remains available. VISE core, MNK bindings and profile schema are unchanged.
- Seven plugin suites, two menu suites and actual-plugin/companion ABI smoke check
  pass offline; sample layout rendered. Exact live mission transitions remain untested.

## v0.4.0-alpha.1 — persistent stance and independent camber

- Keep each tuned live vehicle's settings after exit or switching vehicles,
  including unsaved edits; reuse its original baseline on re-entry.
- Maintain tracked cars on foot and discard despawned/replaced instances without
  stale-pointer writes. Recognized native resets are reapplied.
- Add front/rear camber in **0.1-degree steps**, bounded to -15 through +15 degrees.
- Save all six offsets using schema 3; schema 1/2 load with zero camber and are
  never rewritten merely by reading.
- Reset/Delete clear all six offsets. Height/track retain their existing units.
- Five passing offline suites, including simulated tick/lifetime regression tests.
- Camber uses guarded per-instance cached-bind transforms. No shared handling edits.
  New live camber/parked-vehicle checks are pending; this remains experimental.

## v0.3.1-alpha.1 — first public prerelease

- Independent front/rear ride height and total track width.
- Model + normalized license plate profiles, schema 2.
- Read-only compatibility with legacy symmetric schema 1 profiles.
- English interface, tooltips and documentation.
- Original-value restore and guarded per-instance bindings for game build 1.0.2.1.
- Four passing offline test suites.

The earlier symmetric prototype was tested on one SUV. The independent-axle
version's menu loaded in-game, but live asymmetric adjustment and broader driving
compatibility remain unverified. This release intentionally remains experimental.
