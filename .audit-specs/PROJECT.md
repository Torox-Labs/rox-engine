# Project: Rox Engine 71-Defect Remediation

## Authoritative Reference Artifacts
- **Original Request (immutable, mandatory read for all agents)**: `/home/antigravity/Torox-Labs/rox-engine/.agents/teamwork/ORIGINAL_REQUEST.md`
- **Full 71-Finding Audit Specification Catalog**: `/home/antigravity/Torox-Labs/rox-engine/.agents/teamwork/spec_miner_survey_1/audit_spec_catalog.md`
- **42-Finding Excluded Guard List & 27-File Shared-Boundary Matrix**: `/home/antigravity/Torox-Labs/rox-engine/.agents/teamwork/spec_miner_survey_1/excluded_findings_guard.md`
- **Build & Milestone 1 Technical Analysis**: `/home/antigravity/Torox-Labs/rox-engine/.agents/teamwork/explorer_survey_2/analysis.md`
- **64-Finding Source & File Ownership Map**: `/home/antigravity/Torox-Labs/rox-engine/.agents/teamwork/explorer_survey_3/ownership_map.md`
- **Audit Report Scratch Copy (outside repo & `/tmp`)**: `/home/antigravity/rox-audit-scratch/Rox_Engine_Audit_Report.pdf` & `/home/antigravity/rox-audit-scratch/audit_report.txt`

---

## Architecture
- **Target Repository**: `/home/antigravity/Torox-Labs/rox-engine` (baseline commit `623ea1b` on `master`).
- **Build Structure**: Root `CMakeLists.txt` + `Dependencies/CMakeLists.txt` (`GLAD` `OBJECT` library) + `Engine/CMakeLists.txt` (`rox_engine` `SHARED` library — **DO NOT CHANGE SHARED/STATIC**) + 10 static sub-libraries (`RoxApp`, `RoxFormats`, `RoxInput`, `RoxLogger`, `RoxMath`, `RoxMemory`, `RoxResources`, `RoxSystem`, `RoxRender`, `RoxScene`).
- **Acyclic Static Archive Link Order (Verified)**:
  `RoxScene RoxApp RoxRender RoxFormats RoxSystem RoxResources RoxMemory RoxMath RoxLogger RoxInput` + `Threads::Threads` (and platform libs `${CMAKE_DL_LIBS}` / `X11` on Linux as already linked by `RoxApp`). Test targets link these static archives directly so they do NOT depend on excluded `C-22`/`H-44`.
- **Headless CPU Testability Enabler**: `RoxRender::setRenderAPI(IRoxRenderAPI*)` (`Engine/RoxGraphics/RoxRender/IRoxRenderAPI.h:223`) allows Track C and E2E tests to inject a recording `IRoxRenderAPI` backend to execute real `RoxTexture`, `RoxShader`, `RoxVBO`, `RoxDebugDraw`, `RoxMaterial`, `RoxScene::RoxTexture`, and `RoxScene::RoxShader` logic under ASan+UBSan without an OpenGL context.
- **Strict Negative Constraints (ZERO TOLERANCE)**:
  - Leave all **42 excluded findings** completely untouched:
    - **22 Excluded Architecture**: `C-22, H-02, H-03, H-06, H-07, H-08, H-13, H-14, H-17, H-21, H-26, H-32, H-41, H-44, H-45, M-06, M-09, M-10, M-16, M-23, M-32, L-09`
    - **20 Excluded Keep-vs-Defer**: `C-06, C-07, C-11, C-12, C-13, C-14, C-15, C-16, H-24, H-28, H-29, H-30, H-31, H-40, M-08, M-12, M-28, M-29, M-31, L-05`
  - Do NOT change `rox_engine` between `SHARED` and `STATIC` (`Engine/CMakeLists.txt:23`).
  - Do NOT refactor the `RoxCore <-> RoxGraphics` include graph.
  - Do NOT modify Android, macOS/Apple (`CMakeLists.txt:12-18, 22-28, 58-91`, `RoxRender/CMakeLists.txt:18-22`, module `if(APPLE)` branches), or Emscripten build paths.
  - Do NOT modify public API signatures, ownership models, class hierarchies, or platform support outside the 71 listed IDs.
  - For **L-08**: fix ONLY `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp:878` (do NOT edit `RoxDirectDrawSurface.cpp` [excluded `C-13`] or `RoxRenderBuffered.cpp` [excluded `C-06`/`C-07`]).
  - For **H-43**: do NOT add `-Werror`, `/WX`, `/sdl`, or `/utf-8` (existing code has ~1,200 warnings, 9 ISO-8859 source files, and excluded `M-31` intentionally leaves `#if WIN32` / `#elif TARGET_OS_IPHONE` untouched). Use `SHELL:-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2` gated on Release configs on GCC/Clang so Ubuntu 24.04 GCC 13's predefined `_FORTIFY_SOURCE=3` causes zero redefinition warnings.

---

## Code Layout
```text
/home/antigravity/Torox-Labs/rox-engine/
├── CMakeLists.txt                       # M1: H-42, H-43, M-26, M-27, L-13, L-14
├── CMakePresets.json                    # M1: H-42 (debug, release, asan-ubsan, tsan)
├── .github/workflows/ci.yml             # M1: L-13 (CTest + Windows --config fix)
├── .vscode/settings.json                # M1: L-14 ("Visual Studio 17 2022")
├── Dependencies/CMakeLists.txt          # M1: M-27 (GLAD C11 standard)
├── Engine/
│   ├── CMakeLists.txt                   # M1: H-43/M-27 target link only (KEEP SHARED!)
│   ├── RoxCore/
│   │   ├── CMakeLists.txt               # M1: L-14
│   │   ├── RoxApp/                      # M1 (M-30, L-14), M3-C3 (C-21, H-05, L-01, L-10)
│   │   ├── RoxFormats/                  # M1 (M-30, L-14), M2-A3 (H-11, M-13, M-15), M2-B1 (C-17, C-18, C-19, H-36, M-15, M-21, L-06)
│   │   ├── RoxInput/                    # M1 (M-30)
│   │   ├── RoxLogger/                   # M1 (M-30), M2-A3 (H-23, M-14)
│   │   ├── RoxMath/                     # M1 (M-30, L-14), M2-B2 (C-20, H-33..H-35, H-37, H-39, M-17..M-19, M-22, L-11, L-12)
│   │   ├── RoxMemory/                   # M1 (M-30), M2-A1 (C-01, C-08, H-15, H-16, M-11, L-02, L-03)
│   │   ├── RoxResources/                # M1 (M-30), M2-A2 (C-02, C-09, H-18..H-20, M-15)
│   │   └── RoxSystem/                   # M1 (M-30), M2-A3 (H-22)
│   └── RoxGraphics/
│       ├── CMakeLists.txt               # M1: L-14
│       ├── RoxRender/                   # M1 (M-30), M2-A4 (C-10, H-12, H-25, M-13, M-15), M2-B3 (M-25), M3-C1/C2 (C-03..C-05, H-01, H-04, H-09, M-01..M-04, M-07, L-07, L-08)
│       └── RoxScene/                    # M1 (M-30), M2-A4 (L-04), M2-B3 (H-27, H-38, M-19, M-20, M-24, M-25, L-12), M3-C2 (H-09, H-10, M-05, L-10)
└── tests/                               # Modular zero-conflict CTest layout (created in M1)
    ├── CMakeLists.txt                   # Shared helper function + optional track subdirectories
    ├── rox_test_framework.h             # Lightweight header-only test runner/macros
    ├── smoke/                           # M1: smoke tests (no unfixed M2 UB paths)
    ├── track_a/                         # M2-A exclusive regression & concurrency tests
    ├── track_b/                         # M2-B exclusive regression tests
    ├── track_c/                         # M3 exclusive CPU/recording-API regression tests
    └── e2e/                             # E2E Testing Track exclusive opaque-box suite (Tiers 1-5)
```

---

## Feature Inventory (All 71 In-Scope Findings — 100% Assigned)

| # | Finding ID | Description | Milestone | Exclusive File(s) | Source |
|---:|---|---|---|---|---|
| 1 | H-42 | ASan+UBSan & TSan CMake options and `CMakePresets.json` | M1 | `CMakeLists.txt`, `CMakePresets.json` | survey/pdf |
| 2 | H-43 | Strict compiler warnings & Release hardening flags on engine targets | M1 | `CMakeLists.txt`, engine target `CMakeLists.txt` | survey/pdf |
| 3 | M-26 | Guard `CMAKE_BUILD_TYPE` and remove unconditional `CMAKE_CONFIGURATION_TYPES` `FORCE` | M1 | `CMakeLists.txt:35-41` | survey/pdf |
| 4 | M-27 | `CMAKE_CXX_EXTENSIONS OFF`, `cxx_std_17` `target_compile_features`, C11 for `glad.c` | M1 | `CMakeLists.txt`, `Dependencies/CMakeLists.txt`, engine `CMakeLists.txt` | survey/pdf |
| 5 | M-30 | `CONFIGURE_DEPENDS` on all 13 `file(GLOB_RECURSE ...)` calls across 10 modules | M1 | All 10 module `CMakeLists.txt` | survey/pdf |
| 6 | L-13 | Real CTest unit-test executable linking static sub-libs + CI wiring + Windows `--config` fix | M1 | `CMakeLists.txt`, `tests/*`, `.github/workflows/ci.yml` | survey/pdf |
| 7 | L-14 | Remove dead `link_directories`, fix `source_group` typos, `COMPILE_PDB_OUTPUT_DIRECTORY`, VS Code typo | M1 | `CMakeLists.txt`, `RoxCore/CMakeLists.txt`, `RoxGraphics/CMakeLists.txt`, `RoxApp/CMakeLists.txt`, `RoxFormats/CMakeLists.txt`, `RoxMath/CMakeLists.txt`, `.vscode/settings.json` | survey/pdf |
| 8 | C-01 | `RoxTagList::get()` missing `return`; `remove(int)` decrement indices `> idx` | M2-A (A1) | `Engine/RoxCore/RoxMemory/RoxTagList.h` | survey/pdf |
| 9 | C-08 | `RoxTmpBuffers` locking, wraparound/null checks, destructor, `RoxTmpBufferRef` ownership | M2-A (A1) | `Engine/RoxCore/RoxMemory/RoxTmpBuffers.{h,cpp}` | survey/pdf |
| 10 | H-15 | `RoxIndexedMap::operator=` self-assignment guard + `RoxInvalidObject.h` / `invalidObject` fix | M2-A (A1) | `Engine/RoxCore/RoxMemory/RoxIndexedMap.h` | survey/pdf |
| 11 | H-16 | `RoxMemoryWriter` size-counting `size_t` underflow, `writeString("")`, `> 65535` guard | M2-A (A1) | `Engine/RoxCore/RoxMemory/RoxMemoryWriter.h` | survey/pdf |
| 12 | M-11 | `RoxTileMap::set`/`resize` non-negative & overflow validation + `#include <cstring>` | M2-A (A1) | `Engine/RoxCore/RoxMemory/RoxTileMap.h` | survey/pdf |
| 13 | L-02 | `RoxLru` `count == 0` guard + `clear()` typo `on_free` -> `onFree` | M2-A (A1) | `Engine/RoxCore/RoxMemory/RoxLru.h` | survey/pdf |
| 14 | L-03 | `RoxMemoryReader::test()` null guard before `memcmp` | M2-A (A1) | `Engine/RoxCore/RoxMemory/RoxMemoryReader.h` | survey/pdf |
| 15 | C-02 | `RoxMemoryResourcesProvider::Resource::readChunk()` copy `out_size` + wraparound check | M2-A (A2) | `Engine/RoxCore/RoxResources/RoxMemoryResourcesProvider.cpp` | survey/pdf |
| 16 | C-09 | `RoxFileReference` shared static mutex guarding static `RoxLru<FILE*, 64>` + `fseek`/`fread`/eviction | M2-A (A2) | `Engine/RoxCore/RoxResources/RoxFileResourcesProvider.cpp` | survey/pdf |
| 17 | H-18 | `RoxCompositeResourcesProvider::addProvider()` unlocked `rebuildCacheUnlocked()` helper | M2-A (A2) | `Engine/RoxCore/RoxResources/RoxCompositeResourcesProvider.{h,cpp}` | survey/pdf |
| 18 | H-19 | `RoxMemoryResourcesProvider` `alignAlloc` null check, empty `memcpy` guard, `alignFree` on `remove()`, dtor | M2-A (A2) | `Engine/RoxCore/RoxResources/RoxMemoryResourcesProvider.{h,cpp}` | survey/pdf |
| 19 | H-20 | `RoxFileResourcesProvider` `delete[] wname`, `_findfirst` `hdl == -1`, `ftell(file) < 0` | M2-A (A2) | `Engine/RoxCore/RoxResources/RoxFileResourcesProvider.cpp` | survey/pdf |
| 20 | H-11 | `RTextParser` `eq == 0` underflow, `getRealTextSize()` bounds-before-deref, `clear()` in `loadFromData()` | M2-A (A3) | `Engine/RoxCore/RoxFormats/RoxTextParser.cpp` | survey/pdf |
| 21 | H-22 | `RoxSystem::getUserPath`/`getAppPath` bounded `APPDATA` copy + thread-safe static init | M2-A (A3) | `Engine/RoxCore/RoxSystem/RoxSystem.cpp` | survey/pdf |
| 22 | H-23 | `RoxOutputStreamBase::operator<<` stack-local buffer + `snprintf` (remove global `buf[512]`) | M2-A (A3) | `Engine/RoxCore/RoxLogger/RoxOutputStream.cpp` | survey/pdf |
| 23 | M-13 | Default-ctor enum initialization (`DirectDrawSurface`, `KhronosTexture`, `TGA`, `RoxTexture`) | M2-A (A3+A4) | `RoxDirectDrawSurface.h`, `RoxKhronosTexture.h`, `RoxTruevisionGraphicsAdapter.h` (A3); `RoxRender/RoxTexture.h` (A4) | survey/pdf |
| 24 | M-14 | `RoxLogger::log()` null `fmt` & negative `vsnprintf`/`_vscprintf` guard; `RoxPlainFileLog::open()` null `file_name` | M2-A (A3) | `Engine/RoxCore/RoxLogger/RoxLogger.cpp`, `RoxPlainFileLog.cpp` | survey/pdf |
| 25 | M-15 | Cast `char` to `unsigned char` before `<cctype>` (4 non-math files in Track A; `RoxMathExprParser.cpp` + `*c <= ' '` in Track B) | M2-A (A2/A3/A4) + M2-B (B1) | Track A: `RoxSharedResources.h` (A2), `RoxCompositeResourcesProvider.cpp` (A2), `RoxStringConvert.cpp` (A3), `RoxShaderCodeParser.cpp` (A4); Track B: `RoxMathExprParser.cpp` (B1) | survey/pdf |
| 26 | C-10 | `RoxSkeleton::addIk`/`addBound` guard `m_bones[idx]` even with `allow_invalid == true`; bounds checks in `updateBone`/`updateIk` | M2-A (A4) | `Engine/RoxGraphics/RoxRender/RoxSkeleton.cpp` | survey/pdf |
| 27 | H-12 | `RoxShaderCodeParser` EOF bounds in `parseVars()`, `pos>0`/`arg_start==0` in `convertToMetal()`, `npos` in `removeComments()` | M2-A (A4) | `Engine/RoxGraphics/RoxRender/RoxShaderCodeParser.cpp` | survey/pdf |
| 28 | H-25 | `RoxBitmap` `bitmapResize` OOB/div0/shift UB; `colorToYuv420` odd dims; `bitmapRgbToBgr` & aliasing `uint32_t*` casts | M2-A (A4) | `Engine/RoxGraphics/RoxRender/RoxBitmap.cpp` | survey/pdf |
| 29 | L-04 | `RoxTags` widen offset storage from `unsigned short` to `uint32_t`/`size_t` | M2-A (A4) | `Engine/RoxGraphics/RoxScene/RoxTags.h` | survey/pdf |
| 30 | C-17 | `RoxMathExprParser::RoxStackValidator::validateOp()` `type2 - 1` for `FUNC_LEN`/`FUNC_NORM`, reject scalar | M2-B (B1) | `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` | survey/pdf |
| 31 | C-18 | `RoxMathExprParser::RoxStack::setConstant()` assign `m_buf[0] = value` | M2-B (B1) | `Engine/RoxCore/RoxFormats/RoxMathExprParser.h` | survey/pdf |
| 32 | C-19 | `infixToRpn()` `while` loop popping `>=` precedence operators (respecting associativity) | M2-B (B1) | `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` | survey/pdf |
| 33 | H-36 | `RoxMathExprParser::setFunction()` validate `0 <= argsCount <= 127`, update `returnCount` & re-validate | M2-B (B1) | `Engine/RoxCore/RoxFormats/RoxMathExprParser.{h,cpp}` | survey/pdf |
| 34 | M-21 | `RoxMathExprParser` reject unclosed `(`, `default:` error in `calculate()`, unary `-`/`/` on vectors, div/mod/sqrt guards | M2-B (B1) | `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` | survey/pdf |
| 35 | L-06 | `RoxMathExprParser` replace strict-aliasing casts (`getN<T>`, `READ_CONST`) with `std::memcpy` | M2-B (B1) | `Engine/RoxCore/RoxFormats/RoxMathExprParser.{h,cpp}` | survey/pdf |
| 36 | C-20 | `Quaternion(from, to)` zero-len, overflow (`>=1e10`), clamped dot, 180° antiparallel without `NaN` | M2-B (B2) | `Engine/RoxCore/RoxMath/RoxQuaternion.cpp` | survey/pdf |
| 37 | H-33 | `Vector4::operator-=` fix `w += v.w;` -> `w -= v.w;` | M2-B (B2) | `Engine/RoxCore/RoxMath/RoxVector.h` | survey/pdf |
| 38 | H-34 | `Aabb::sqDist()` clamp negative component differences to `0.0f` | M2-B (B2) | `Engine/RoxCore/RoxMath/RoxAabb.h` | survey/pdf |
| 39 | H-35 | `Ray::testIntersect*` return `false` on `NaN` inputs | M2-B (B2) | `Engine/RoxCore/RoxMath/RoxRay.cpp` | survey/pdf |
| 40 | H-37 | `RoxQuadtree` `floorf`/`ceilf` bounds in `quad(Aabb)`, `getter_Aabb`, `GetterVector3`, `checkAabb` | M2-B (B2) | `Engine/RoxCore/RoxMath/RoxQuadtree.cpp` | survey/pdf |
| 41 | H-39 | `Vector2::angle()` & `Vector3::angle()` clamp dot product to `[-1.0f, 1.0f]` | M2-B (B2) | `Engine/RoxCore/RoxMath/RoxVector.h` | survey/pdf |
| 42 | M-17 | `AngleRad::is_between()` & `AngleDeg::is_between()` normalize inputs & fix dead shortest-arc swap | M2-B (B2) | `Engine/RoxCore/RoxMath/RoxAngle.h` | survey/pdf |
| 43 | M-18 | `RoxBezier::get()` clamp `x` to `[0, 1]` & reject `NaN`/`Inf` before `(int)` cast on both paths | M2-B (B2) | `Engine/RoxCore/RoxMath/RoxBezier.cpp` | survey/pdf |
| 44 | M-19 | `Quaternion::applyWeight()` flip `w < 0` & normalize (+ normalize in `RoxMeshInternal::updateSkeleton()`) | M2-B (B2+B3) | `RoxQuaternion.cpp` (B2), `RoxScene/RoxMesh.cpp` (B3) | survey/pdf |
| 45 | M-22 | `Matrix4::get_rot()` & `Quaternion(const Matrix4&)` factor out scale (zero-scale safe) & normalize | M2-B (B2) | `Engine/RoxCore/RoxMath/RoxMatrix.cpp`, `RoxQuaternion.cpp` | survey/pdf |
| 46 | L-11 | `Matrix4::ortho()` epsilon, `Quaternion(axis, angle)` normalize axis, degenerate `normalize()`, non-unit `invert()` | M2-B (B2) | `RoxMatrix.cpp`, `RoxQuaternion.{h,cpp}` | survey/pdf |
| 47 | L-12 | `RoxFrustum::testIntersect(Vector3)` `p.n.dot(v) + p.d`; `RoxCamera::setRot(zero)` preserve orientation | M2-B (B2+B3) | `RoxFrustum.cpp` (B2), `RoxScene/RoxCamera.cpp` (B3) | survey/pdf |
| 48 | H-27 | `SharedMesh` `AdditionalData*` cleanup/copy-move; `RoxMesh::modifyMaterial`/`setMaterial` bounds checks *(reassigned from Track A to Track B for exclusive `RoxMesh.{h,cpp}` ownership)* | M2-B (B3) | `Engine/RoxGraphics/RoxScene/RoxMesh.{h,cpp}` | survey/pdf |
| 49 | H-38 | `RoxMeshInternal::updateAabbTransform()` update `m_groups[i].aabb` & rotate `aabb_bone_extends` | M2-B (B3) | `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` | survey/pdf |
| 50 | M-20 | `RoxMeshInternal::animSetTime()` `fmodf` + guard non-finite `t` & `anim_len_f <= 0` | M2-B (B3) | `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` | survey/pdf |
| 51 | M-24 | `RoxMeshInternal::initFromShared()` & `RoxMesh::raycast()` reject inverted negative-delta AABBs | M2-B (B3) | `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` | survey/pdf |
| 52 | M-25 | `RoxCamera::getFrustum()` invalidate cache when `RoxRender::RoxTransform::setOrientationMatrix()` changes | M2-B (B3) | `RoxRender/RoxTransform.{h,cpp}`, `RoxScene/RoxCamera.{h,cpp}` | survey/pdf |
| 53 | C-03 | `RoxTexture::getData` / `RoxRenderOpengl::getTextureData` sizing, `R32F`, `DEPTH16/24`, cubemap `*6` & `w*h` stride, `GL_DEPTH_ATTACHMENT`, `GL_PACK_ALIGNMENT=1` | M3 (C1+C2) | `RoxRenderOpengl.cpp` (C1), `RoxRender/RoxTexture.cpp` (C2) | survey/pdf |
| 54 | C-04 | `ShaderObj::uniform` init, sampler cache guard, `RoxShader::setUniform*` counts & `m_buf`, `RoxRenderObjects` bounds | M3 (C1+C2) | `RoxRenderOpengl.cpp` & `RoxRenderObjects.h` (C1), `RoxRender/RoxShader.cpp` (C2) | survey/pdf |
| 55 | C-05 | `RoxRenderOpengl::resolveTarget()` write pool index `a.tex_idx` to `applied_state.textures[0]` | M3 (C1) | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | survey/pdf |
| 56 | H-01 | `RoxRenderOpengl`/`RoxShader` GL handle/pool leaks, `glValidateProgram` ordering, `memcpy`, GLAD null checks, binary shader `m_buf`/`m_uniforms` & `getProgramBinaryShader` fixes | M3 (C1+C2) | `RoxRenderOpengl.cpp` (C1), `RoxRender/RoxShader.cpp` (C2) | survey/pdf |
| 57 | H-04 | `RoxRenderOpengl::setVertexLayout()` clear `applied_state.vertex_buffer` when deleting bound VAO | M3 (C1) | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | survey/pdf |
| 58 | M-01 | Track `applied_state.index_buffer` & invalidate `VertexBuffer::active_vao_ibuf` on `removeIndexBuffer()` | M3 (C1) | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | survey/pdf |
| 59 | M-02 | Per-mip `GL_UNPACK_ALIGNMENT=1` in `create_texture_()` and `updateTexture()` | M3 (C1) | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | survey/pdf |
| 60 | M-03 | Shadowed GL state desyncs (`glScissor`, `glColorMask`, `glDepthMask`, `rglBindTexture`, `default_fbo_idx`) | M3 (C1) | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | survey/pdf |
| 61 | M-04 | Fix swapped mipmap minification filters & guard `GL_EXT_texture_filter_anisotropic` | M3 (C1) | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | survey/pdf |
| 62 | M-07 | `active_transform_feedback = -1`, unbind TF buffer, restore `GL_RASTERIZER_DISCARD`, strip validation, `RoxVBO` state copy & overflows | M3 (C1+C2) | `RoxRenderOpengl.cpp` (C1), `RoxRender/RoxVBO.cpp` (C2) | survey/pdf |
| 63 | L-08 | Fix NPOT DXT block size `((w + 3) / 4) * ((h + 3) / 4)` (`RoxRenderOpengl.cpp:878` ONLY) | M3 (C1) | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | survey/pdf |
| 64 | H-09 | `RoxTexture::buildTexture` mip size, dead branch, non-mutating `data_a`; `updateRegion` `\|\|`, `mip>=32`, wraparound, forward `mip` | M3 (C2) | `RoxRender/RoxTexture.cpp`, `RoxScene/RoxTexture.cpp` | survey/pdf |
| 65 | H-10 | `RoxMaterial::missingTexture` cubemap, `getPassName` bounds, `removePass` `m_last_set_pass_idx`, `m_uniforms_idxs_map = -1` | M3 (C2) | `Engine/RoxGraphics/RoxScene/RoxMaterial.{h,cpp}` | survey/pdf |
| 66 | M-05 | `RoxMaterialInternal::unset()` restore depth/cull states & unbind fallback/replaced textures | M3 (C2) | `Engine/RoxGraphics/RoxScene/RoxMaterial.cpp` | survey/pdf |
| 67 | L-07 | Forward `usage` in `RoxVBO::setVertexData()`; `~RoxDebugDraw()` & capacity-based reuse | M3 (C2) | `RoxRender/RoxVBO.cpp`, `RoxRender/RoxDebugDraw.{h,cpp}` | survey/pdf |
| 68 | C-21 | `RoxWindowsAdapter` singleton mismatch (`pThis->finish`), `WM_DESTROY`/`PostQuitMessage`, clear `m_hWnd` | M3 (C3) | `Engine/RoxCore/RoxApp/RoxWindowsAdapter.{h,cpp}` | survey/pdf |
| 69 | H-05 | `RoxWindowsAdapter` member init, dtor, WGL proc/ext null checks, `gladLoadGL` failure abort, AA Core Profile + VSync, cleanup | M3 (C3) | `Engine/RoxCore/RoxApp/RoxWindowsAdapter.{h,cpp}` | survey/pdf |
| 70 | L-01 | `RoxWindowsAdapter::wnd_proc` `(1 << 31)` -> `(1U << 31)` | M3 (C3) | `Engine/RoxCore/RoxApp/RoxWindowsAdapter.cpp` | survey/pdf |
| 71 | L-10 | `RoxLinuxAdapter` X-error `glXDestroyContext`; `RoxTexture::crop()` null guard; `RoxShader::build()` failure guard | M3 (C2+C3) | `RoxScene/RoxTexture.cpp` & `RoxScene/RoxShader.cpp` (C2), `RoxCore/RoxApp/RoxLinuxAdapter.cpp` (C3) | survey/pdf |

*(Verified count: 7 [M1] + 22 [M2-A] + 23 [M2-B] + 19 [M3] = **71 unique in-scope findings**; 0 unassigned.)*

---

## Milestones

| # | Name | Scope | Dependencies | Status | Sub-Orchestrator Conv ID |
|---|------|-------|-------------|--------|--------------------------|
| 1 | **M1: CMake Hygiene, Warnings, Sanitizers & Test Harness** | 7 findings (`H-42, H-43, M-26, M-27, M-30, L-13, L-14`) + modular `tests/` harness (`smoke/`, hooks for `track_a/`, `track_b/`, `track_c/`, `e2e/`). Gate: Debug + ASan+UBSan (+ Release + TSan) configure/build/CTest pass. | none | DONE (Iter 1 PASS, 5/5 verifiers, 8/8 smoke tests across all 4 presets) | 5ba29f1774cf84c901ff0f16b972620c |
| 2 | **M2-A: Track A — Core C++ Memory Safety & Threading** | 22 findings across 28 exclusive files (sub-milestones A1–A4) + deterministic regression & concurrency unit tests in `tests/track_a/` (incl. C-08, C-09, H-22, H-23). | M1 | IN_PROGRESS (gen2) | bbd923bfa9a4dca8227e0946af49972f |
| 3 | **M2-B: Track B — Math, Camera, Raycast, Quadtree, Parser & Mesh** | 23 unique findings + M-15 math across 18 exclusive files (sub-milestones B1–B3, incl. reassigned `H-27` on `RoxMesh.{h,cpp}`) + deterministic regression unit tests in `tests/track_b/`. | M1 | IN_PROGRESS (gen2) | 67f5f43f2512429f7874fc266a0cb563 |
| 4 | **M2-Gate: Milestone 2 Integrated Sanitizer & Diff Gate** | Integrated build + CTest across Debug, Release, ASan+UBSan, and TSan for all M1+M2-A+M2-B tests + Forensic Audit verifying zero regressions and zero edits to 42 excluded findings. | M2-A, M2-B | PLANNED | [TBD] |
| 5 | **M3: Track C — OpenGL State, Scene Graphics & Platform Adapters** | 19 findings across 14 exclusive files (sub-milestones C1–C3) + CPU/recording-`IRoxRenderAPI` unit tests in `tests/track_c/` + Linux clean build + Windows static/CI check + ASan+UBSan Gate. | M2-Gate | PLANNED | [TBD] |
| 6 | **E2E-Track: Opaque-Box Verification Test Suite** | Independent requirement-driven E2E suite in `tests/e2e/` (`TEST_INFRA.md` → `TEST_READY.md`) covering Tiers 1–4 across all 71 remediated behaviors + sanitizer/negative/excluded-42 guard checks. | M1 | IN_PROGRESS (gen2) | d60aa48f0fc4be72fda06ca85d45c0d3 |
| 7 | **Final Milestone: E2E Pass (Tiers 1–4) + Tier-5 Adversarial Hardening + Whole-Project Forensic Audit** | Phase 1: pass 100% of `TEST_READY.md` Tiers 1–4 under Debug, Release, ASan+UBSan, and TSan. Phase 2: Tier-5 adversarial coverage hardening (white-box Challenger loop) + Whole-Project Forensic Audit verifying all 71 fixes & zero edits to all 42 excluded findings. | M3, E2E-Track | PLANNED | [TBD] |

---

## Interface Contracts

### 1. Modular CTest Harness (`tests/CMakeLists.txt` ↔ Tracks A, B, C, E2E)
- Created in **M1** with `tests/rox_test_framework.h` and `tests/smoke/test_smoke.cpp`.
- `tests/CMakeLists.txt` defines helper `rox_add_unit_test(<name> <sources...>)` linking the 10 static engine archives in verified acyclic order:
  `RoxScene RoxApp RoxRender RoxFormats RoxSystem RoxResources RoxMemory RoxMath RoxLogger RoxInput` + `Threads::Threads` (plus `rox_sanitizer_options` and `cxx_std_17`).
- `tests/CMakeLists.txt` conditionally includes per-track subdirectories ONLY if present:
  ```cmake
  foreach(_track_dir IN ITEMS smoke track_a track_b track_c e2e)
      if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_track_dir}/CMakeLists.txt")
          add_subdirectory("${_track_dir}")
      endif()
  endforeach()
  ```
- **Zero-Conflict Guarantee**: Each track creates and owns ONLY its own `tests/<track_dir>/` directory and `tests/<track_dir>/CMakeLists.txt` — parallel Track A, Track B, and E2E-Track NEVER edit `tests/CMakeLists.txt` or each other's files.
- **Note on Presets**: `CMakePresets.json` (version 3) provides `debug`, `release`, `asan-ubsan`, and `tsan` configure/build/test presets with strict sanitizer env vars (`UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1`, `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`, `TSAN_OPTIONS=halt_on_error=1`) and `-fno-sanitize-recover=undefined`.

### 2. `RoxTmpBufferRef` Ownership (`C-08` ↔ Track C callers)
- `RoxTmpBufferRef` is returned by value in `RoxResources.cpp:71` and `RoxScene/RoxTexture.cpp:407, 415`, and passed as a temporary into `RoxTmpBufferScoped(const RoxTmpBufferRef&)` at `RoxScene/RoxTexture.cpp:485, 614, 660`.
- Track A's `C-08` fix MUST preserve value-return compatibility and existing public API signatures (e.g., move semantics / refcount / safe ownership transfer without breaking `RoxTmpBufferScoped` callers).

### 3. `SharedMesh` Copy-Assignment (`H-27` ↔ `RoxScene/RoxSharedResources.h`)
- `Engine/RoxGraphics/RoxScene/RoxSharedResources.h:65` executes `*ref.get() = res;` on `SharedMesh`.
- Track B's `H-27` fix for `SharedMesh::AdditionalData*` MUST support copy-construction and copy-assignment safely (e.g., deep copy or `std::shared_ptr<AdditionalData>` / proper Rule-of-5) without double-free or leak and without breaking public field/API compatibility.

### 4. `RoxRender::RoxTransform` Orientation Revision (`M-25` ↔ `RoxCamera`)
- `Engine/RoxGraphics/RoxRender/RoxTransform.{h,cpp}` exposes a monotonic `uint64_t` revision getter incremented on `setOrientationMatrix()` (preserving existing Latin-1 header bytes or clean non-breaking edits).
- `Engine/RoxGraphics/RoxScene/RoxCamera.{h,cpp}` stores the last observed revision and invalidates `m_frustum` in `getFrustum()` when the revision changes.

### 5. Headless `IRoxRenderAPI` Test Backend (`Track C` & `E2E-Track`)
- `RoxRender::setRenderAPI(IRoxRenderAPI*)` (`IRoxRenderAPI.h:223`) is used in tests to register a lightweight recording `IRoxRenderAPI` implementation (always restoring the previous pointer via RAII guard at test exit) to verify real production wrapper behavior headlessly under ASan+UBSan.
