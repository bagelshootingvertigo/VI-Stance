# Geometry backend and verification scope

## Persistent vehicle lifetime

Menu selection and geometry ownership have separate lifetimes. On foot, the car just left stays
selected while it is the player's last vehicle and within 30 m (`kOnFootSelectionRangeMeters`);
walking further away or entering another vehicle invalidates queued menu actions but retains the
instance binding and ten prepared values.
On-foot ticks maintain retained cars, and re-entry reuses the captured baseline
instead of binding an already-adjusted vehicle again. Reset/Delete are the
explicit ways to restore zero offsets and 100% dimensions; the plugin no longer restores on exit,
vehicle switching, observation failure, or shutdown.

Maintenance runs at the existing 0.5-second polling cadence, without disk writes.
Identity, 128-bit handle, vehicle/component address, wheel
addresses, suspension ownership and rig-slot pointers are checked before writes.
Despawn/replaced instances are forgotten. Native lowered-suspension mode still
takes priority; temporary binding/override failures are retried without
recapturing an adjusted baseline.

### Transition recovery (0.5)

Logical identity is handle + vehicle address + model + plate, independent of
wheel/component replacement. A failed apply attempts a fresh guarded binding.
Recognizable applied/original height, basis and track state are reconciled
against the previous baseline before reapplying; offsets are not added on top
of themselves. New verified replacement storage can carry new authored baselines.
Unknown height/orientation overrides in unchanged storage remain refused.

The active player ped is resolved directly. Player-switch transitions defer
writes and invalidate queued UI actions without discarding desired settings.
The last-player-vehicle native can discover a recreated saved car while on foot.
Profile read failures and initially unavailable bindings keep their state and
retry. Recovery logs identify the plate.

### First appearance

The active ped's managed nearby-vehicle native is queried at the same 0.5-second
cadence. Its temporary handle array is copied and bounded before further native
calls; no raw world-pool enumeration is used. Candidates must be streamed,
four-wheel cars within 100 m and match an exact saved model + normalized plate.
Other plates, even for the same model, are never tuned or woken by this path.
Model-wide BIKE identities are deliberately excluded from nearby discovery.

Saved filenames are indexed without writing or creating directories, refreshed
every 2 s and invalidated by in-plugin saves/deletes. A base profile is applied
without player entry. Airfit-only saves are also eligible when automatic mode
is enabled and at least one preset is saved; normal moving/stopped/engine-off
selection still applies. Manual-only slots do not imply a startup preset.

Discovery does not select a vehicle in F6/the phone or change its UI epoch.
It registers the instance with normal guarded lifetime maintenance. Incomplete
plate/geometry initialization is retried. A saved car's unbound component gets
one physics activation request to initialize parked wheel runtimes; successful
initial application also wakes/briefly settles physics. Existing binding and
ownership validation remain required before any geometry write.

### Delivery handoff

The local client detected a delivered car and wrote its saved offsets before
entry. A wheel target is not a measurement of the body's physical height.
For the first 30 seconds after discovery, a tracked four-wheel car with height
offsets can get a single additional settling pass after one second at rest
within 30 m. Require an empty driver seat, no attachment or airborne state,
world collision ready and no active transition. Only an explicitly static
body receives a request to become dynamic. The next guarded geometry frame
replays the height setter and the normal wake path runs for one second.
Entry cancels this check. On two fresh deliveries the four suspension
histories remained unchanged with an alternating pair of values about 8 mm
apart. A physical interaction changed the histories and restored the expected
stance without changing the saved targets. This is a heuristic, not a sensor
for absolute ride height. After a normal wake, compare validated samples for
one second. Only if the unequal A/B/A/B pattern remains unchanged on every
wheel (gap >1 mm), the driver seat is still free, physics is present and
root speed is at most 0.02 m/s, request a single -0.05 m/s vertical velocity.
Preserve X/Y. Do not teleport, unfreeze, change gravity or write travel values.
Log changes after the request without repeating it. The successful in-game delivery used the normal wake. The vertical fallback has simulation coverage only.

Since v0.6 the modified menu companion is removed. A dedicated Luau UI uses
official VISE APIs and a VI-Stance-owned transport. Commands retain the selection
epoch from the rendered vehicle; all geometry operations remain on script ticks.
A row RESET affects one field only. See [UI transport](ui.md).

## Camber

The supported executable is the Xbox Series `1.0.2.1` layout with PE timestamp
`0x6af783d4`, image size `0x0b06d000`, and entry-byte guards. Local static
inspection used an executable with SHA-256
`e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993`.
The new observations came from ordinary PE/Capstone inspection, not REA Evidence
or live execution; the connected REA deep provider was not configured.

The cached slot-0 bind matrix is read by the rig updater at RVA `0x05125b00`
and the transform/animation path at `0x04f527c0`. The existing backend already
uses the translation of this same per-wheel cache for total track width.
The new backend rotates its three basis vectors about vehicle-local Y with
mirrored left/right signs, retaining authored lengths, matrix padding and
translation. It always computes from the captured original basis, not from
last frame's adjusted basis. The per-instance refresh flag used by the engine's
cached-rig updater is marked after basis/track changes.

Height remains a guarded per-wheel suspension-runtime setting. Neither camber
nor track width modifies shared model/handling data. Current bases must match
our last applied basis or the original baseline before modification; unrelated
rotation overrides are refused. Recognized native resets can be reapplied.

## Wheel dimensions (v0.7.1-alpha.1)

Diameter scales the complete rim+tire assembly; wheel width changes thickness,
not track spacing. Each axle remains independent. Diameter is **75–120%**, wheel
width **75–150%**, with integer 1% steps and RESET at 100%.

### Visible mesh and physical support

The supported executable's native radius setter (`0x005ef6f0`) and width setter
(`0x005ef6c0`) update each owned wheel's current dimensions. The per-instance
preset shadow fields are synchronized so a native refresh does not restore an
obsolete size. Captured current dimensions preserve Mod Shop customization;
targets are computed from captured originals, never compounded every tick.

The verified vehicle fragment supplies active render associations. Only supported
tire/rim controller types with four matching active wheel IDs are accepted.
Native tire and rim rebuilds (`0x00afe9c0`, `0x00275d10`) update their own mesh
state. Missing or ambiguous render bindings defer sizing before physical writes.
There is no animation-decoder detour, shared animation-channel edit or global
model/handling modification. Official VISE components remain unchanged.

### True per-instance wheel collision

Read-only sequential captures of the same vehicle at 100%, 110% stationary and
110% after driving isolated the failure: both front runtime course records
(`+0x60/+0x64/+0x68/+0x6c`) became zero, while rear records stayed nonzero and
the height adjustment at `+0x48` remained zero. RESET to 100% and driving restored
nonzero front course. These are bounded observations, not atomic game frames.

At 110%, native wheel radius was 0.54505 m but the actual vehicle-owned collision
cylinder remained 0.4955 m. The shared model cylinder remained 0.433 m and was
not the active instance override. Dev.6.3's mount basis had lengths 1/1.1/1.1;
there was no accumulating scale, but the suspension frame itself was enlarged.

The corrected backend removes that scale: the cached mount basis is used for camber rotation
only. Collision parts are resolved through the owner's physical rig, compound
part mapping and wheel geometry tag, rather than assuming equal part/tag indices.
The compound root must match the controller's physics instance. Four unique
supported cylinder parts with finite radius/width are required before size writes.

Native `0x00274ee0` makes a part's shape instance-unique when it still references
the shared model bound. Only verified private copies are changed. Cylinder half
width is half the native tire-width parameter; `0x0101e710` recomputes radius,
AABB, inertia and volume using the actual cylinder implementation. Native
`0x002b3bd0` then refits the compound and broadphase before the existing contact
rebuild. Shared model geometry remains untouched, including on RESET.

RESET restores captured current wheel dimensions, including Mod Shop settings.
Changed ownership, ambiguous mapping, unsupported shapes, failed cloning or
readback mismatch defer the operation. Native refit failures preserve pending
work for retry even when the shape dimensions were already updated.

CPU fixtures cover non-identity part mapping, cloning only changed shared parts,
no changes to global model shapes, radius/width/AABB reconstruction, RESET,
1,000 unchanged ticks without repeated clone/refit, foreign owner refusal and
an actual raised native exception followed by refit retry. Suspension-frame
lengths remain unchanged while the collision radius follows the requested size.
The maintainer subsequently validated the corrected suspension in game,
including the larger sizes that caused the previous high-position lock.

### Bounds and compatibility

The controls, profile validation and native dimension backend enforce the
**120% maximum diameter (+20%)**. Older valid saved diameters of 121–150% load
as 120% in memory, without rewriting the files or changing unrelated settings.
Explicit Save stores the capped values. Invalid data outside the formerly
supported range is still rejected. Width retains its 75–150% range.

### Suspension regression

The former high-position suspension lock is fixed in the maintainer's tests.
Physical collision dimensions now follow wheel size without enlarging the
suspension frame. The requested +20% diameter cap remains in this release.

## What has and has not been tested

- MSVC Release build with warnings treated as errors.
- Profile schema 4 round trips and strict rejection; nondestructive schema 1/2/3 migration.
- Real plugin tick/command logic with a simulated host/backend: 0.1-degree
  front/rear commands, 1% diameter/width commands, bounds, exit/re-entry, repeated transitions, switching,
  unsaved values, reset, override recovery, despawn and handle reuse.
- Matrix math: axle/sign isolation, lengths, orthogonality, zero reset and
  repeated computation without drift, native dimension/setter routing, guarded
  render ownership, native cache recovery, RESET and no sizing accumulation. Plugin ABI without a menu dependency and
  dedicated UI transport/runtime integration are also tested.
- These tests do **not** establish in-game visual correctness, tire contact
  physics, steering interaction or driving stability. Camber is a cached-bind
  orientation adjustment, not a validated physical alignment model. Live checks
  on supported cars are still required.
