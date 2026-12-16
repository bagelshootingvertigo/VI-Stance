# Profile format

The filename combines a 16-digit lowercase model identifier, `__`, and the
hex-encoded bytes of the normalized plate. For example, the **fictional** model
`0123456789abcdef` and plate `ABC123` produce:

```text
0123456789abcdef__414243313233.ini
```

Schema 4 stores ten independent settings: height/track in millimetres, camber
in integer tenths of a degree (for example `-1` means `-0.1` degree), and visual
wheel dimensions in integer percentages of the original size:

```ini
schema=4
model=0123456789abcdef
plate_hex=414243313233
front_height_mm=-20
rear_height_mm=10
front_track_width_mm=40
rear_track_width_mm=20
front_camber_tenths=-35
rear_camber_tenths=-10
front_wheel_diameter_percent=110
rear_wheel_diameter_percent=105
front_wheel_width_percent=120
rear_wheel_width_percent=115
```

- Negative height lowers the chosen axle relative to the captured baseline.
- Positive track width widens the chosen axle by that **total** amount.
- In v0.7.1-alpha.1, height/track must be integers in `[-200, 200]`.
  Earlier releases accept only `[-100, 100]` and reject saved values outside it.
- Camber must be integer tenths in `[-150, 150]` (-15 to +15 degrees).
  Negative values lean the tire tops inward; positive values lean outward.
  The menu changes camber by one tenth (0.1 degree) per action.
- The embedded model and plate must match the requested vehicle's identity.
- Diameter must be an integer percentage in `[75, 120]` (maximum +20%).
  Width remains an integer percentage in `[75, 150]`; **100** is neutral for both.
  Older valid schema-4 saved diameters in `[121, 150]` load as **120** in memory,
  without rewriting the file. Values outside the old range remain invalid.
  The menu changes each by **1%**; its row RESET returns only that field to 100.
  Diameter scales the whole rim+tire radially; width scales thickness rather
  than track. The corrected physical/visible sizing and suspension were validated in game;
  v0.7.1-alpha.1 retains the requested +20% diameter cap.
- Plates allow at most eight ASCII letters, digits or spaces before trimming.
  Case and outer padding are normalized; internal spaces remain significant.

Unknown, missing, duplicate, mixed-schema, truncated and out-of-range fields are
rejected. A failed load does not silently substitute default values. Saves use
a complete temporary file followed by atomic replacement, preserving an old
profile if replacement fails.

## Legacy migration

Schema 1 uses `height_mm` and `track_width_mm`. These values load symmetrically
onto both axles. Schema 2 stores the four independent height/track fields shown
above, with no camber fields. Both legacy formats load with zero camber offsets.
Schema 3 adds the two camber fields. Schemas 1/2/3 load with all four wheel
dimension fields at 100%. Reading does not change the file; the next explicit
Save writes schema 4. Older plugin versions cannot read schema 4 profiles.
Keep a backup before manually editing profiles.

## Runtime lifetime

Exiting or switching cars does not restore original geometry or save to disk.
Unsaved edits remain associated with the same live vehicle instance, preserving
its original geometry baseline on re-entry. Reset clears height/track/camber and
returns all four wheel dimension fields to 100%;
Delete also removes the saved profile. Reload explicitly replaces unsaved edits
with the saved profile. A new/spawned instance loads its saved model + plate
profile on first entry or when exposed by the game's last-player-vehicle native.
Streamed four-wheel cars returned by the nearby vehicle query can also load
their settings before first entry, within 100 m of the active player. This does
not select the car in the UI. See [first appearance](geometry.md#first-appearance).
Read errors are retried without substituting a zero-offset profile. Initially
unavailable geometry retains its selected profile for later application on foot.
Despawned instances are discarded, not kept alive. A different plate remains a
different profile; this recovery does not enable a model-wide fallback.
