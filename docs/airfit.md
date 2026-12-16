# Airfit — v0.8.3-alpha.1

Airfit and mouse UI clicks were validated in game by the maintainer. CPU suites
and the official Luau integration fixture pass. The final Ctrl/F6 camera fix
has offline regression coverage; its live confirmation remains pending in this
alpha release. Transitions are deliberately silent; no audio event is used.

## Presets

Each model + plate identity can have three saved presets. A preset stores six
values: front/rear ride height, camber and total track width. Wheel diameter and
wheel thickness remain common to the vehicle and are never interpolated.

Set the stance, then select **Save Preset 1 / 2 / 3**. Saving is explicit and
immediate; it captures the current displayed stance, including an intermediate
position during a transition. A saved slot can be overwritten the same way.
Apply buttons and key binds refuse empty slots. Different model/plate identities
remain isolated, including queued UI requests after a vehicle switch.

## Smooth transitions

The duration is the TOTAL time, adjustable from 0.25 to 10 seconds, default 2 s.
Quintic easing gives gradual starts/stops. All six fields interpolate with
fractional precision on game script ticks, not the 0.5-second discovery poll.

- **All four:** both axles move together for the full duration.
- **Front first:** front height/camber/track finish, then rear starts.
- **Rear first:** rear finishes, then front starts.
- In sequential mode both phases share the duration equally. If only one axle
  needs changing, it uses the full duration rather than waiting on an empty phase.

Selecting another preset starts from the actual intermediate position, without
jumping to an earlier preset. Manual tuning cancels the transition at its current
stance before applying the edit. Geometry failure pauses transition time rather
than silently advancing an animation that did not reach the car.

The continuous path does not resize collision cylinders or reset spring/contact
caches every frame. It reuses validated per-wheel height/rig transforms and
original baselines. Existing wheel sizing/collision maintenance remains separate.

## Automatic stopped / moving / Parked mode

Choose moving and stopped preset slots, save them, then enable **Automatic stop /
moving / parked**. **Parked: Off** preserves the original two-state behavior.
Choose **Parked: Preset 1/2/3** to enable the engine-off preset for that vehicle.
The checkbox cannot enable with an empty selected slot (including Parked when
configured). While enabled, slot cycling skips empty presets; Off remains available.

- Parked: engine is off, regardless of speed; this takes priority over stopped/moving.
- Engine shutdown and restart: wait 0.5 s before starting the automatic transition.
  A reversal cancels the pending change. A manual selection during the delay wins.
  First observation of a parked car is not a shutdown and adds no delay.
- Restarting: return to Moving above 2 km/h at the end of the delay, otherwise Stopped.
  The selected duration/axle order still makes the resulting stance transition smooth.
- Moving: above 2 km/h.
- Stopped: below 0.5 km/h for 2 seconds.
- Between thresholds, retain the previous state to prevent oscillation.
- A manual preset takes priority until the next real engine/movement-state change.
- An unavailable engine result is unknown: it never triggers Parked or fabricates a restart.
- A tracked car can finish its transition and use automatic mode after exit.
- Character switches pause processing; missing/replaced geometry is guarded.

On the measured Stance setup, the game adds a 40 mm secondary height offset
while moving, then removes it at a stop. Airfit captures a front/rear native
reference when the first preset is saved and persists it with vehicle settings.
While saved presets exist, it compensates that changing secondary offset so the
native height animation is not added on top of the selected Airfit stance or
the sequential axle movement. Disabling automatic mode selects manual control;
it does not re-enable a second native height animation. No native mode flag is
forcibly cleared. Other native exclusive lowered modes still pause the backend.

## Bindings

Bindings are global slots, applying to the current vehicle's presets. Select a
**Bind** button, then press a key; Ctrl, Shift and Alt combinations are accepted.
Escape cancels capture, **Clear bind** unassigns it. F6 and duplicate combinations
are refused. No default keys are assigned. Other mods' bindings are not enumerated.

Preset hotkeys run only with the game in the foreground and the tuning panel
closed. While the panel is open use Apply buttons or keyboard/gamepad menu
navigation. Capturing a binding never also activates a preset. Holding a key does
not repeatedly restart transitions. With F6 open the mouse interacts with the panel by default; hold Ctrl for
camera motion, then release Ctrl to resume UI control. Gameplay actions remain locked.

## Persistence

The original `profiles/` files remain schema 4 and compatible. Airfit uses a
separate `plugins/vi-stance/airlift/` tree. The directory retains its legacy
spelling for compatibility; the feature is named **Airfit**. Existing local
development presets and binds are read in place, with no migration or reset.
Vehicle settings gain optional `parked=0` (Off), or `1/2/3`. Old files load
with Off and are not rewritten until an explicit settings/save action:

```text
airlift/
  bindings.ini                  # three global key/modifier combinations
  vehicles/<model+plate>.ini     # auto slots, order, duration, native references
  presets/1/<model+plate>.ini    # six stance values, wheel dimensions neutral
  presets/2/<model+plate>.ini
  presets/3/<model+plate>.ini
```

Each settings/preset write uses exclusive temporary creation and atomic
replacement. Switching/animating presets does not write files every frame.
**Save profile** captures the current stance, not an unreached future target.
**Delete profile** also deletes that car's Airfit presets/settings, after the
existing confirmation; global key bindings are preserved.

No sound controls, placeholder sound or extracted game audio are included, and
no audio native event is called.

## Physics wake during transitions (v0.8.3-alpha.1)

The engine can sleep at rest even while programmed wheel heights reach their
targets. Airfit now wakes the validated vehicle after successful interpolation
frames throughout both axle phases, and for a bounded 0.5 s settling period at
the endpoint. Static maintenance stays wake-free afterward. Reapplying the same
preset can also wake a body stuck at an older pose. A failed native wake pauses
logical progress rather than declaring the target reached. Easing, order,
duration, saved values and collision/contact handling are unchanged. No velocity,
force or teleport workaround is used for Airfit transitions. The maintainer
validated the local transition fix in game. The separate first-delivery wake
experiment is described in [geometry](geometry.md).
