# Rox-Engine Exporter for Blender (4.2+ / 5.x)

Self-contained Blender extension for exporting **Rox-Engine** native binary and shader assets:

- **`.rms` (Mesh / Skeleton / Materials / Auto Shaders)** — `File > Export > Rox-Engine Mesh (.rms)`
  - Evaluates modifiers (optional), triangulates cleanly, fixes winding for negatively-scaled objects
  - Converts Blender Z-up coordinates to Rox-Engine Y-up right-handed space (optional) + uniform scale
  - Exports normals (`corner_normals`), up to 2 UV sets (with `UV1` packed into `tc0.zw` or separate `tc1`), RGBA vertex colors, and optional vertex deduplication/indexing
  - Exports linked armature skeletons (sorted parent-before-child) and top-4 normalized bone skin weights (`bone_idx`, `bone_weight`)
  - Exports Principled BSDF (plus `EMISSION`, `BSDF_DIFFUSE`, and `BSDF_GLOSSY` fallbacks) textures (walking upstream through Normal Map / Bump / Mix nodes), vector params (`Kd`, `Ks`, `Ns`, `Ke`, `Pbr`, `d`, `use_tex`), and material custom properties (`rox_material`, `rox_shader`, `rox_blend`, `rox_cull`, `rox_zwrite`, ints, floats, vec2–4)
  - Automatically generates ready-to-use **`.rsh` shaders** (and optional companion **`.txt` material files**) wired into each material via `rox_shader` (or `rox_material`):
    - **Per Material** (default): generates `<mesh>_<material>.rsh` (or `<material>.rsh`) declaring only the samplers actually used, so untextured materials never trigger missing-texture blinking
    - **Shared Shader**: generates one `<mesh>.rsh` shared across all materials on the mesh
    - **None (Use Material File)**: legacy behavior referencing **Default Material** (`default.txt`)
  - Optionally copies native textures (`.tga`, `.dds`, `.ktx`) or converts `.png`/`.jpg`/packed/generated images to Rox-compatible uncompressed **`.tga`** files (24-bit BGR for opaque, 32-bit BGRA for transparency)
  - Supports `.rms` v2 (latest) and v1 (legacy)

- **`.rsh` (Standalone Shader)** — `File > Export > Rox-Engine Shader (.rsh)`
  - Exports the active material directly as a Rox-Engine `.rsh` shader (lit PBR-lite or unlit, with normal mapping, alpha clip, optional skeletal skinning, optional companion `.txt`, and optional texture copy/TGA conversion)
  - Compatible with `RoxFormats::RTextParser`, `RoxRender::RoxShaderCodeParser::convertToGlsl3`, and `cube_test_cmake` hover/selection highlighting (`u_highlight`)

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
3. Select `tools/dist/blender_rms_exporter-1.2.0.zip`.

*(You can also zip the `blender_rms_exporter/` folder manually — it includes `rox/` and `blender_manifest.toml`.)*

### Option 2 — Legacy Add-on install
Zip the folder with `--wrap-folder` (`python3 tools/package_blender_extension.py --wrap-folder`) or copy `blender_rms_exporter/` into Blender's `scripts/addons/` directory, then enable **Rox-Engine Exporter (.rms / .rsh / .ran)** under **Edit > Preferences > Add-ons**.

## Texture Semantics

- **Auto** (default): uses `map_Kd` / `map_Bump` / `map_Ks` / `map_Ns` / `map_Pm` / `map_Ke` / `map_d` when **Default Material** is `obj.txt` or `cube.txt`, and `diffuse` / `bump` / `specular` / `roughness` / `metallic` / `emissive` / `alpha` otherwise (matching `default.rsh`).
- Override explicitly via the **Texture Semantics** dropdown or assign a `rox_material` / `rox_shader` custom string property on any Blender material.
