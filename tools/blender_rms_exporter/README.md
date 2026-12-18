# Rox-Engine Exporter for Blender (4.2+ / 5.x)

Self-contained Blender extension for exporting **Rox-Engine** native binary assets:

- **`.rms` (Mesh / Skeleton / Materials)** — `File > Export > Rox-Engine Mesh (.rms)`
  - Evaluates modifiers (optional), triangulates cleanly, fixes winding for negatively-scaled objects
  - Converts Blender Z-up coordinates to Rox-Engine Y-up right-handed space (optional) + uniform scale
  - Exports normals (`corner_normals`), up to 2 UV sets (with `UV1` packed into `tc0.zw` or separate `tc1`), RGBA vertex colors, and optional vertex deduplication/indexing
  - Exports linked armature skeletons (sorted parent-before-child) and top-4 normalized bone skin weights (`bone_idx`, `bone_weight`)
  - Exports Principled BSDF textures (walking upstream through Normal Map / Bump / Mix nodes), vector params (`Kd`, `Ks`, `Ns`, `Ke`, `d`, `use_tex`), and material custom properties (`rox_material`, `rox_shader`, `rox_blend`, `rox_cull`, `rox_zwrite`, ints, floats, vec2–4)
  - Supports `.rms` v2 (latest) and v1 (legacy)

- **`.ran` (Armature Animation)** — `File > Export > Rox-Engine Animation (.ran)`
  - Samples active action or scene frame range with configurable frame step and scale
  - Exports rest-relative bone position & quaternion curves matching `RoxSkeleton::baseUpdateBone` with shortest-path quaternion hemisphere continuity

## Installation

The `rox/` Python package is **bundled directly inside this folder** with relative imports, so the extension is completely self-contained.

### Option 1 — Build the extension `.zip` (recommended)
```bash
python3 tools/package_blender_extension.py
```
Then in Blender **4.2+ / 5.x**:
1. Open **Edit > Preferences > Get Extensions**.
2. Click the top-right **∨** menu and choose **Install from Disk...**.
3. Select `tools/dist/blender_rms_exporter-1.1.0.zip`.

*(You can also zip the `blender_rms_exporter/` folder manually — it includes `rox/` and `blender_manifest.toml`.)*

### Option 2 — Legacy Add-on install
Zip the folder with `--wrap-folder` (`python3 tools/package_blender_extension.py --wrap-folder`) or copy `blender_rms_exporter/` into Blender's `scripts/addons/` directory, then enable **Rox-Engine Exporter (.rms / .ran)** under **Edit > Preferences > Add-ons**.

## Texture Semantics

- **Auto** (default): uses `map_Kd` / `map_Bump` / `map_Ks` / `map_Ns` / `map_Ke` / `map_d` when **Default Material** is `obj.txt` or `cube.txt`, and `diffuse` / `bump` / `specular` / `roughness` / `emissive` / `alpha` otherwise (matching `default.rsh`).
- Override explicitly via the **Texture Semantics** dropdown or assign a `rox_material` / `rox_shader` custom string property on any Blender material.
