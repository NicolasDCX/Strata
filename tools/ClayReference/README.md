# Brush reference (Clay, Grab, Smooth)

Compares our Clay, Move (Grab) and Smooth brushes with Blender's essentials presets
(Blender 5.3) on the same strokes. Clay is Blender's standard Clay brush, not Clay Strips.

1. Blender run. Drives the real interactive stroke path with simulated mouse events, so
   spacing, overlap attenuation and auto-smooth all apply. It opens a Blender window; don't
   touch the input while it runs. Writes one `.npy` of vertex positions per stroke.
   Brush `size` is a diameter in Blender 5.x; the script sets it from the radius.

   | Variable | Meaning |
   |---|---|
   | `CLAYREF_OUT` | Output directory |
   | `CLAYREF_SEQ` | `brow` (default), `bump`, `carve`, `grab` (pull, reverse, lift) or `smooth` (a bumpy ridge, three passes) |
   | `CLAYREF_BRUSH` | Essentials brush name: `Clay` (default), `Grab`, `Smooth` |
   | `CLAYREF_VIEW` | Front-view distance, 2.4 (default); 3.2 for `grab`, so the silhouette is in view |

   ```powershell
   $env:CLAYREF_OUT = "ref"; $env:CLAYREF_SEQ = "brow"
   & "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" --factory-startup --enable-event-simulate --python tools\ClayReference\blender_clay_reference.py
   ```

2. Same strokes in this engine. Level 7 matches Blender's icosphere subdivisions 8 (327,680 triangles).
   Arguments: level, directory, sequence, radius, strength, brush (`clay`, `draw`, `move`, `smooth`).

   ```powershell
   .\build\release\bin\se_bench.exe claydump 7 ours brow 0.3 0.3
   .\build\release\bin\se_bench.exe claydump 7 ours_grab grab 0.4 1 move
   .\build\release\bin\se_bench.exe claydump 7 ours_smooth smooth 0.3 0.7 smooth
   ```

3. Compare.

   ```powershell
   python tools\ClayReference\compare_profiles.py ref ours brow    # Clay: cross-section heights (x1000), row by row
   python tools\ClayReference\compare_grab.py ref_grab warmup      # Grab: grabbed-point motion and falloff; run again with ours_grab start
   python tools\ClayReference\compare_smooth.py ref_smooth ours_smooth   # Smooth: bumps, ridge and cross-section left
   ```

Coordinates: our sphere front is +Z, seen along -Z. Blender's front view looks along +Y,
so ours (x, y, z) = Blender (x, -z, y). The Blender runs save their pristine state as
`warmup.npy` (the first stroke of a run is swallowed, so a warm-up stroke off the mesh goes
first); ours save `start.bin`.
