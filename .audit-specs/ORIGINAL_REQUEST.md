# Original User Request
## Initial Request — 2026-12-16T11:32:35Z
@[Rox Engine Audit Report.pdf](https://drive.google.com/file/d/1v_Bl5bngF5Oyd2m3UIROx9sStXdLsrkI/view?usp=drivesdk) the attached pdf is the Rox Engine Audio 
Remediate ONLY the 71 mechanical, non-architectural defects from `Rox Engine Audit Report.pdf`. Execute strictly in gated milestones with exclusive file ownership per track and strict integrity verification (zero mocked test passes; every fix must compile cleanly and pass real sanitizer/unit-test runs).

## HARD NEGATIVE CONSTRAINTS (DO NOT TOUCH)
Do NOT modify public API signatures, ownership models, class hierarchies, or platform support outside the 71 IDs listed below. Explicitly leave these 42 findings UNTOUCHED for a separate architectural/product pass:
- Excluded Architecture Findings (22): C-22, H-02, H-03, H-06, H-07, H-08, H-13, H-14, H-17, H-21, H-26, H-32, H-41, H-44, H-45, M-06, M-09, M-10, M-16, M-23, M-32, L-09.
- Excluded Keep-vs-Defer Findings (20): C-06, C-07, C-11, C-12, C-13, C-14, C-15, C-16, H-24, H-28, H-29, H-30, H-31, H-40, M-08, M-12, M-28, M-29, M-31, L-05.
- Do NOT change `rox_engine` between SHARED/STATIC, do NOT refactor the `RoxCore <-> RoxGraphics` include graph, and do NOT modify Android, macOS/Apple, or Emscripten build paths.

---

## MILESTONE 1 — CMake Hygiene, Warnings, Sanitizers & Test Harness (7 Findings)
Complete and verify this milestone FIRST before starting Milestones 2 and 3.
- H-42: Add CMake options and presets (`CMakePresets.json`) for ASan+UBSan (`-fsanitize=address,undefined -fno-omit-frame-pointer`) and TSan (`-fsanitize=thread -fno-omit-frame-pointer`).
- H-43: Enable strict compiler warning flags (`-Wall -Wextra -Wundef -Wformat=2` on GCC/Clang; `/W4 /permissive-` on MSVC) and Release hardening flags on engine targets without breaking existing valid code.
- M-26: Fix unguarded `CMAKE_BUILD_TYPE` and unconditional `CMAKE_CONFIGURATION_TYPES` `FORCE` so multi-config generators retain `RelWithDebInfo`/`MinSizeRel` and single-config generators are not corrupted.
- M-27: Set `CMAKE_CXX_EXTENSIONS OFF`, propagate `cxx_std_17` via `target_compile_features`, and set an explicit C standard for `glad.c`.
- M-30: Add `CONFIGURE_DEPENDS` to all `file(GLOB_RECURSE ...)` calls across all 10 engine modules.
- L-13: Add a real CTest unit-test executable (linking the existing static sub-libraries directly so you do NOT depend on fixing C-22/H-44) and wire it into GitHub Actions CI; fix the ignored `-DCMAKE_BUILD_TYPE` flag on multi-config Windows CI (`--config`).
- L-14: Remove dead `link_directories()`, fix `source_group()` variable typos (`${SRC_FILES}` / `${SYSTEM_SRC}`), replace `PDB_OUTPUT_DIRECTORY` with `COMPILE_PDB_OUTPUT_DIRECTORY` on static target `RoxMath`, and fix `.vscode/settings.json` `"Visual Studio 1 2022"` -> `"Visual Studio 17 2022"`.

**Milestone 1 Gate:** Configure, build, and execute the new CTest runner cleanly under both default Debug and the ASan+UBSan preset.

---

## MILESTONE 2 — Parallel Tracks A & B (45 Findings)
Run Track A and Track B with exclusive file ownership (coordinate on `RoxMathExprParser.cpp` for M-15 so only Track B edits `RoxMathExprParser.cpp`).

### Track A — Core C++ Memory Safety & Threading (23 Findings)
- C-01: `RoxTagList::get()` add missing `return` before `invalidObject<T>()`; `remove(int idx)` decrement stored indices `> idx` in `m_tags`.
- C-02: `RoxMemoryResourcesProvider::Resource::readChunk()` copy `out_size` (not full `size`) and prevent `size_t` wraparound in bounds check (`offset > size || out_size > size - offset`).
- C-08: `RoxTmpBuffers::allocate_new()` hold `m_mutex` across allocation/`m_used` marking and `m_buffers.back()` access; fix `copyTo`/`copyFrom` wraparound and null checks; add destructor freeing `m_data`; fix `RoxTmpBufferRef` shallow-copy ownership.
- C-09: `RoxFileReference` guard process-wide static `RoxLru<FILE*, 64>` with a shared static mutex (not per-instance) covering all LRU accesses and `fseek`/`fread`/eviction paths.
- C-10: `RoxSkeleton::addIk()` / `addBound()` guard `m_bones[idx]` even when `allow_invalid == true`; add bounds checks in `updateBone()` and `updateIk()`.
- H-11: `RTextParser` fix `eq == 0` underflow in `skipWhitespacesBack`, fix bounds-before-deref in `getRealTextSize()`, and call `clear()` at start of `loadFromData()`.
- H-12: `RoxShaderCodeParser` add `< code.length()` bounds checks before indexing in `parseVars()`, guard `pos > 0` and `arg_start == 0` underflow in `convertToMetal()`, and check `find("*/") == npos` in `removeComments()`.
- H-15: `RoxIndexedMap::operator=` add `if (this == &m) return *this;` self-assignment guard and fix mismatched `invalid_object.h` / `invalid_object` include/symbol.
- H-16: `RoxMemoryWriter` fix `size_t` underflow in size-counting mode when `m_offset > m_size`, allow empty strings in `writeString("")`, and reject/guard strings `> 65535` bytes.
- H-18: `RoxCompositeResourcesProvider::addProvider()` avoid re-locking non-recursive `m_mutex` inside `rebuildCache()` (use an unlocked internal helper).
- H-19: `RoxMemoryResourcesProvider` check `alignAlloc` null return, guard `data == nullptr && size == 0` before `memcpy`, call `alignFree` on `remove()`, and add a destructor freeing all entries.
- H-20: `RoxFileResourcesProvider` fix `new WCHAR[]` / `delete[]` mismatch, fix `_findfirst` check to `hdl == -1`, and guard `ftell(file) < 0` before assigning to `size_t m_size`.
- H-22: `RoxSystem::getUserPath()` / `getAppPath()` replace unbounded `strcpy`/`strcat` of `APPDATA` with bounded copy and use thread-safe static initialization.
- H-23: `RoxOutputStreamBase::operator<<` replace shared unsynchronized global `char buf[512]` with a stack-local buffer and `snprintf`.
- H-25: `RoxBitmap` fix 1px OOB reads, zero-dim div-by-zero, and signed-shift UB in `bitmapResize()`; fix odd-dimension overflow in `colorToYuv420()`; fix signed `(data[3] << 24)` shift UB and strict-aliasing `uint32_t*` casts in `bitmapRgbToBgr()` using unsigned arithmetic/`std::memcpy`.
- H-27: `SharedMesh` add proper cleanup / copy-move handling for `AdditionalData*` (no double-free or leak); bounds-check `g.material_idx` in `RoxMesh::modifyMaterial()` and validate group index against `getGroupsCount()` in `setMaterial()`.
- M-11: `RoxTileMap::set()` / `resize()` validate `w >= 0 && h >= 0`, check overflow in `size_t`, and add `#include <cstring>`.
- M-13: Initialize enum fields in default constructors of `DirectDrawSurface`, `KhronosTexture`, `TGA`, and `RoxTexture`.
- M-14: `RoxLogger::log()` null-check `fmt` and guard negative `vsnprintf`/`_vscprintf` returns; `RoxPlainFileLog::open()` null-check `file_name`.
- M-15: Cast `char` to `unsigned char` before all `<cctype>` calls (`tolower`, `isalpha`, `isdigit`, `isalnum`) across the non-math parser/normalizer files.
- L-02: `RoxLru` guard `count == 0` before decrementing `m_list.end()` and fix `clear()` typo `on_free` -> `onFree`.
- L-03: `RoxMemoryReader::test()` guard `data == nullptr` before `memcmp`.
- L-04: `RoxTags` widen tag offset storage from `unsigned short` to `uint32_t` (or `size_t`) to prevent 65,535-byte truncation.

### Track B — Math, Camera, Raycast, Quadtree & Expression Parser (22 Findings)
- C-17: `RoxMathExprParser::RoxStackValidator::validateOp()` fix off-by-one enum offset (`type2 - 1`) for `FUNC_LEN` / `FUNC_NORM` and reject scalar `type2 == 1`.
- C-18: `RoxMathExprParser::RoxStack::setConstant()` assign `m_buf[0] = value` (not no-op `m_buf.resize(1, value)`).
- C-19: `infixToRpn()` replace single-pop `if` with a `while` loop popping operators with `>=` precedence (respecting associativity).
- C-20: `Quaternion(const Vector3& from, const Vector3& to)` handle zero-length, overflow (`|v| >= 1e10`), clamped dot in `[-1, 1]`, and 180-degree antiparallel vectors without `NaN`.
- H-33: `Vector4::operator-=` fix typo `w += v.w;` -> `w -= v.w;`.
- H-34: `Aabb::sqDist()` clamp negative component differences to `0.0f` before `lengthSq()`.
- H-35: `Ray::testIntersect`, `testIntersectTriangle`, `testIntersectSphere`, `testIntersectPlane` return `false` on `NaN` inputs (reject non-finite inputs / invert ordered checks).
- H-36: `RoxMathExprParser::setFunction()` validate `0 <= argsCount <= 127` and update `returnCount` + re-validate stack on re-registration.
- H-37: `RoxQuadtree` replace `(int)` truncation and `int(delta)*2` with `floorf`/`ceilf` bounds in `quad(const Aabb&)`, `getter_Aabb`, `GetterVector3`, and `getter_quad::checkAabb`.
- H-38: `RoxMeshInternal::updateAabbTransform()` update `m_groups[i].aabb` when `aabb_bone_extends` is active and rotate extents by `m_transform.getRot()`.
- H-39: `Vector2::angle()` and `Vector3::angle()` clamp dot product to `[-1.0f, 1.0f]` before `acosf`.
- M-15 (math file only): Fix signed-char `<cctype>` and UTF-8 byte stripping (`*c <= ' '`) in `RoxMathExprParser.cpp`.
- M-17: `AngleRad::is_between()` and `AngleDeg::is_between()` normalize inputs and fix dead shortest-arc swap condition.
- M-18: `RoxBezier::get()` clamp `x` to `[0, 1]` (and reject `NaN`/`Inf`) before `(int)` cast on both linear and curved paths.
- M-19: `Quaternion::applyWeight()` flip `q` when `w < 0` and normalize output (including in `RoxMeshInternal::updateSkeleton()`).
- M-20: `RoxMeshInternal::animSetTime()` replace `while` subtraction/addition loops with `fmodf` and guard non-finite `t` / `anim_len_f <= 0`.
- M-21: `RoxMathExprParser` reject unclosed `(` in `infixToRpn()`, add `default:` error path in `calculate()`, fix unary `-` and `/` on vectors, and guard div-by-zero / mod-by-zero / negative `sqrt`.
- M-22: `Matrix4::get_rot()` and `Quaternion(const Matrix4&)` factor out non-unit scale (handling zero scale cleanly) and normalize resulting quaternion.
- M-24: `RoxMeshInternal::initFromShared()` and `RoxMesh::raycast()` reject negative-delta (inverted) AABBs (`delta.x >= 0 && delta.y >= 0 && delta.z >= 0`).
- M-25: `RoxCamera::getFrustum()` invalidate frustum cache when `RoxRender::RoxTransform::setOrientationMatrix()` changes (e.g., via a monotonic revision counter).
- L-06: Replace strict-aliasing pointer casts in `RoxMathExprParser` (`RoxStack::getN<T>()`, `READ_CONST`) with `std::memcpy`.
- L-11: Fix `Matrix4::ortho()` small-frustum epsilon (`0.01f` -> reasonable float epsilon), normalize `axis` in `Quaternion(axis, angle)`, return identity on degenerate `normalize()`, and handle non-unit `invert()`.
- L-12: Fix `RoxFrustum::testIntersect(const Vector3&)` plane equation (`p.n.dot(v) + p.d`) and preserve orientation on zero vector in `RoxCamera::setRot(Vector3)`.

**Milestone 2 Gate:** Add deterministic regression unit tests covering every Critical and High fix in Tracks A and B (including concurrency tests for C-08, C-09, H-22, H-23). All tests must pass under both ASan+UBSan and TSan with zero sanitizer errors.

---

## MILESTONE 3 — Track C: OpenGL State & Windows Adapter (19 Findings)
- C-03: `RoxTexture::getData()` / `RoxRenderOpengl::getTextureData()` fix 64-bit `size_t` sizing, `COLOR_R32F` (`sizeof(float)`), remove stray `break;` for `DEPTH16`/`DEPTH24`, multiply cubemap size by 6, fix cubemap face stride to `w * h`, attach depth textures to `GL_DEPTH_ATTACHMENT`, and set `GL_PACK_ALIGNMENT` to `1` for unaligned rows (restoring after).
- C-04: Initialize `ShaderObj::uniform` (`handler`, `cache_idx`), guard sampler uniforms from indexing `uniform_cache`, fix `RoxShader::setUniform*` element counts (`1` for scalar float / vec2) and uniform-buffer handle passing, and add bounds checks in `RoxRenderObjects::get`/`remove`.
- C-05: `RoxRenderOpengl::resolveTarget()` write pool index `a.tex_idx` (not raw GL handle `tex.tex_id`) to `applied_state.textures[0]`.
- C-21: Fix `RoxWindowsAdapter` singleton mismatch between `createPlatformAdapter()` and `WM_CLOSE` (`pThis->finish(...)`, clean `WM_DESTROY` / `PostQuitMessage`, proper `m_hWnd` clear so loop exits without spinning or leaking WGL context).
- H-01: `RoxRenderOpengl` / `RoxShader` fix GL shader/program/pool leaks on compile & binary-load errors, fix `glValidateProgram` ordering, replace `GLenum*` cast with `std::memcpy`, null-check GLAD `glProgramParameteri`/`glProgramBinary`/`glGetProgramBinary` pointers, populate `m_buf`/`m_uniforms` in `RoxShader::setProgramBinaryShader()`, and fix capacity check / uninitialized vars / stale shader bind in `getProgramBinaryShader()`.
- H-04: `RoxRenderOpengl::setVertexLayout()` clear `applied_state.vertex_buffer` when deleting the currently bound VAO.
- H-05: `RoxWindowsAdapter` initialize all constructor members, add destructor, null-check all WGL proc/extension pointers and recreated handles, abort on `gladLoadGL()` failure, preserve GL 3.3 Core Profile + VSync when `antialiasing > 0`, and release OS/GL handles on early error returns.
- H-09: `RoxTexture::buildTexture()` fix per-mip size accumulation, fix dead `COLOR_BGRA`/`COLOR_RGBA` branch, stop mutating caller's `data_a[i]` with dangling `tmp_buf` pointers; `updateRegion()` change `&&` to `||`, guard `mip >= 32` shift UB, guard `x + width` wraparound, and forward `mip` instead of `-1`.
- H-10: `RoxMaterial::missingTexture()` call `buildCubemap(...)` for cubemap fallbacks; bounds-check `getPassName(int idx)`; reset/adjust `m_last_set_pass_idx` in `removePass()`; initialize `m_uniforms_idxs_map` to `-1`.
- M-01: Track `applied_state.index_buffer` properly and invalidate `VertexBuffer::active_vao_ibuf` on `removeIndexBuffer()` so deleted/reused GL IBO names never skip rebinding.
- M-02: Set `GL_UNPACK_ALIGNMENT` to `1` per mip level when row stride isn't 4-byte aligned in `create_texture_()` and `updateTexture()`.
- M-03: Fix shadowed GL state desyncs (`|| ignore_cache_vp` on `glScissor`, `|| ignore_cache` on `glColorMask`/`glDepthMask`, external texture tracking in `rglBindTexture`, and `default_fbo_idx` initialization before `getTextureData()`).
- M-04: Fix swapped `FILTER_LINEAR`/`FILTER_NEAREST` mipmap minification filters in `gl_setup_filtration()` and check `GL_EXT_texture_filter_anisotropic` availability before querying/setting anisotropy.
- M-05: `RoxMaterialInternal::unset()` restore `depth_test`, `depth_comparison`, `cull_face`, `cull_order`, and unbind fallback/replaced textures.
- M-07: Fix `active_transform_feedback` default (`-1`), unbind `GL_TRANSFORM_FEEDBACK_BUFFER`, restore `GL_RASTERIZER_DISCARD`, reject/validate strip primitives, fix `RoxVBO::transformFeedback()` state copy order, and fix `RoxVBO::draw()`/`getVertexData()`/`getIndexData()` integer overflows.
- L-01: Fix signed left shift `(1 << 31)` -> `(1U << 31)` in `RoxWindowsAdapter::wnd_proc`.
- L-07: Forward `usage` hint in `RoxVBO::setVertexData()`; add destructor to `RoxDebugDraw` and avoid redundant VBO/VAO reallocation when capacity suffices.
- L-08: Fix NPOT DXT compressed block size calculation to `((w + 3) / 4) * ((h + 3) / 4)`.
- L-10: Fix `RoxLinuxAdapter::createWindow()` X-error `glxDestroyContext` leak, null-check `buf.getData()` in `RoxTexture::crop()`, and avoid clobbering valid shaders when `loadRoxShader()` fails in `RoxShader::build()`.

**Milestone 3 Gate:** Full clean build on Linux (and verify Windows syntax/warnings via code inspection + CI workflow), all existing + new unit tests (including CPU-testable texture sizing, material pass indexing, uniform count validation, and state-cache tests) pass under ASan+UBSan, and final audit verifies zero edits were made to any of the 42 excluded findings.
