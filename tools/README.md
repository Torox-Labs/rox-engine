# Rox-Engine Asset Tools

This directory contains command-line utilities, DCC exporter plugins, and default shader/material templates for working with Rox-Engine's native asset formats:

| Format | Extension | Magic Header | Description |
| ------ | --------- | ------------ | ----------- |
| Rox Mesh | `.rms` | `"rox mesh"` (v2) | Binary chunked mesh, material, and skeleton format (`RoxFormats::Rms`) |
| Rox Shader | `.rsh` | Text (`@vertex`, `@fragment`, `@sampler`, ...) | Multi-section shader source (`RoxScene::RoxShader`) |
| Rox Animation | `.ran` | `"rox anim"` (v1) | Binary bone position/rotation/float curve animation (`RoxFormats::RoxAnim`) |

## Contents

- `rox/` — Shared Python 3 library for reading/writing `.rms` (`rox_rms.py`) and `.ran` (`rox_ran.py`) binary files.
- `convert_obj_to_rms.py` — Converts Wavefront `.obj`/`.mtl` meshes to `.rms`:
  ```bash
  python3 tools/convert_obj_to_rms.py model.obj model.rms
  ```
- `convert_nms_to_rms.py` — Migrates legacy `.nms`/`.nan` files to `.rms`/`.ran` (updating headers and `nya_*` -> `rox_*` material keys):
  ```bash
  python3 tools/convert_nms_to_rms.py legacy.nms output.rms
  python3 tools/convert_nms_to_rms.py legacy.nan output.ran
  ```
- `blender_rms_exporter/` — Self-contained Blender 4.2+ / 5.x extension (includes `blender_manifest.toml` and bundled `rox/` subpackage) for `.rms` meshes/skeletons/materials, `.rsh` shaders (with optional `.txt` material files and `.tga`/copied textures), and `.ran` animations. Run `python3 tools/package_blender_extension.py` to build `tools/dist/blender_rms_exporter-1.2.0.zip` (or zip `blender_rms_exporter/` directly) and install via **Edit > Preferences > Get Extensions > Install from Disk...**.
- `package_blender_extension.py` — Syncs `tools/rox/` into `tools/blender_rms_exporter/rox/`, validates `blender_manifest.toml`, and builds the installable Blender extension `.zip` (`--check-sync` to verify sync without writing).
- `maya_rms_exporter.py` & `maya_ran_exporter.py` — Autodesk Maya 2024–2026 (Python 3 + Maya API 2.0) exporters for `.rms` meshes and `.ran` animations. Place alongside `rox/` in Maya's `scripts` folder and run `import maya_rms_exporter; maya_rms_exporter.export()` (or `maya_ran_exporter.export()`).
- `shader_compiler.cpp` — Offline shader transpiler (`glsl2hlsl`, `glsl2glsl3`, `glsl2metal`) and Windows D3D shader cache generator (`hlsl`, `hlsl2asm`, `gencache` for `.rsh` files).
- `default.rsh`, `default.txt`, `obj.rsh`, `obj.txt` — Starter shader and material definitions referenced by the exporters.
