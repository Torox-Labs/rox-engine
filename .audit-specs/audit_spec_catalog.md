# Rox Engine Audit Specification Catalog — 71 In-Scope Findings

**Authoritative Source**: `Rox Engine Audit Report.pdf` (Google Drive ID `1v_Bl5bngF5Oyd2m3UIROx9sStXdLsrkI`, 38 pages, 113 total unique findings: 22 Critical, 45 High, 32 Medium, 14 Low)
**Local Reference Copy**: `/home/antigravity/rox-audit-scratch/Rox_Engine_Audit_Report.pdf` (extracted text: `/home/antigravity/rox-audit-scratch/audit_report.txt`; rendered pages: `/home/antigravity/rox-audit-scratch/pages/page_01.png`–`page_38.png`)
**Cross-Checked Against**: `/home/antigravity/Torox-Labs/rox-engine/.agents/teamwork/ORIGINAL_REQUEST.md` and read-only inspection of `/home/antigravity/Torox-Labs/rox-engine`

> **Note on PDF `Location:` fields**: In the exported PDF, inline markdown file links inside the `Location:` bullet were stripped during vector rendering (leaving only separators like `Location: , ,`). Every finding's symbols and inline `:line` citations are preserved verbatim in the PDF, and exact repository file paths have been verified read-only against `/home/antigravity/Torox-Labs/rox-engine` below.

---

## Executive Count & Ownership Verification

| Milestone / Track | Unique Finding Count | Finding IDs |
|---|---:|---|
| **Milestone 1** (CMake Hygiene, Warnings, Sanitizers & Test Harness) | **7** | H-42, H-43, M-26, M-27, M-30, L-13, L-14 |
| **Milestone 2 — Track A** (Core C++ Memory Safety & Threading) | **23** | C-01, C-02, C-08, C-09, C-10, H-11, H-12, H-15, H-16, H-18, H-19, H-20, H-22, H-23, H-25, H-27, M-11, M-13, M-14, M-15 *(non-math: 4 files)*, L-02, L-03, L-04 |
| **Milestone 2 — Track B** (Math, Camera, Raycast, Quadtree & Expression Parser) | **22** *(+ M-15 math)* | C-17, C-18, C-19, C-20, H-33, H-34, H-35, H-36, H-37, H-38, H-39, *(M-15 math: `RoxMathExprParser.cpp`)*, M-17, M-18, M-19, M-20, M-21, M-22, M-24, M-25, L-06, L-11, L-12 |
| **Milestone 3 — Track C** (OpenGL State & Windows Adapter) | **19** | C-03, C-04, C-05, C-21, H-01, H-04, H-05, H-09, H-10, M-01, M-02, M-03, M-04, M-05, M-07, L-01, L-07, L-08, L-10 |
| **Total In-Scope Unique Findings** | **71** | 13 Critical + 25 High + 21 Medium + 12 Low = **71** |
| **Total Excluded Findings** *(see `excluded_findings_guard.md`)* | **42** | 9 Critical + 20 High + 11 Medium + 2 Low = **42** (22 Arch + 20 Keep-vs-Defer) |
| **Grand Total (Matches PDF Executive Summary p.1)** | **113** | 22 Critical + 45 High + 32 Medium + 14 Low = **113** |

> **CRITICAL CROSS-TRACK COORDINATION ALERT (Milestone 2 Track A vs Track B)**:
> 1. **`Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp`**: Explicitly split for **M-15** — ONLY Track B edits `RoxMathExprParser.cpp` (covers C-17, C-18, C-19, H-36, M-15 math, M-21, L-06). Track A handles the other 4 files of M-15.
> 2. **`Engine/RoxGraphics/RoxScene/RoxMesh.cpp` (and `RoxMesh.h`)**: **DISCOVERED OVERLAP!** Track A owns **H-27** (`SharedMesh` in `RoxMesh.h`, `RoxMesh::modifyMaterial` at `:587`/`:601`, `RoxMesh::setMaterial` at `:621`/`:623`), while Track B owns **H-38** (`updateAabbTransform`), **M-19** (`updateSkeleton`), **M-20** (`animSetTime`), and **M-24** (`initFromShared`, `raycast`) — ALL in `Engine/RoxGraphics/RoxScene/RoxMesh.cpp`! The orchestrator MUST serialize edits to `RoxMesh.cpp`/`RoxMesh.h` or assign exclusive file ownership across Track A and Track B before running them in parallel.
> 3. **`Engine/RoxGraphics/RoxRender/RoxTexture.h`**: Track A touches default constructor initializer (`m_format`) for **M-13**; Track C touches `RoxRender/RoxTexture.cpp` for **C-03** and **H-09** (Milestone 3 runs after Milestone 2, so sequential).

---

## Features Discovered — Summary Matrix (All 71 In-Scope Findings)

| # | Category | Feature (ID) | Description (PDF Title) | Inputs / Trigger | Expected Outputs / Fix Requirements | Error Behavior / PDF Impact | Discovered Via |
|---|---|---|---|---|---|---|---|
| 1 | Milestone 1 / CMake | **H-42** | Complete absence of sanitizer setup (ASan, UBSan, TSan, LSan, MSan) | CMake configure/build presets (`CMakePresets.json`) & CMake options | ASan+UBSan (`-fsanitize=address,undefined -fno-omit-frame-pointer`) and TSan (`-fsanitize=thread -fno-omit-frame-pointer`) options & presets | Memory corruption, leaks, UB, and data races go undetected | PDF p.24 |
| 2 | Milestone 1 / CMake | **H-43** | Zero compiler warning flags and zero binary/hardening flags | Engine targets under GCC/Clang and MSVC (Debug & Release) | `-Wall -Wextra -Wundef -Wformat=2` (GCC/Clang), `/W4 /permissive-` (MSVC), Release hardening flags (`-fstack-protector-strong`, `-D_FORTIFY_SOURCE=2`, `-Wl,-z,relro,-z,now` where appropriate) | Real bugs compile silently; Release binaries ship unhardened | PDF p.24–25 |
| 3 | Milestone 1 / CMake | **M-26** | Unconditional `CMAKE_CONFIGURATION_TYPES ... FORCE` and unguarded `CMAKE_BUILD_TYPE ... FORCE` corrupt build configs | Single-config and multi-config CMake generators | Guard `CMAKE_BUILD_TYPE` with `GENERATOR_IS_MULTI_CONFIG`; remove unconditional `CMAKE_CONFIGURATION_TYPES ... FORCE` | Deletes `RelWithDebInfo`/`MinSizeRel`; corrupts single-config generator detection | PDF p.33–34 |
| 4 | Milestone 1 / CMake | **M-27** | Missing `CMAKE_CXX_EXTENSIONS OFF`, `target_compile_features`, and `CMAKE_C_STANDARD` | GCC/Clang/MSVC builds & `glad.c` | `CMAKE_CXX_EXTENSIONS OFF`, propagate `cxx_std_17` via `target_compile_features`, set explicit C standard for `glad.c` | GNU extensions compile silently on Linux & break MSVC; headers break older consumer C++ std | PDF p.34 |
| 5 | Milestone 1 / CMake | **M-30** | `file(GLOB_RECURSE ...)` without `CONFIGURE_DEPENDS` across all 10 modules | Adding/deleting/renaming `.cpp`/`.h` in any of 10 modules | Add `CONFIGURE_DEPENDS` to all `file(GLOB_RECURSE ...)` calls in all 10 engine modules | Stale incremental builds until manual reconfiguration | PDF p.35 |
| 6 | Milestone 1 / CMake / CI | **L-13** | CI never links a consumer binary/test and passes `-DCMAKE_BUILD_TYPE` on multi-config Windows | CTest unit-test target + `.github/workflows/ci.yml` | Add CTest executable linking existing static sub-libs directly (no C-22/H-44 dep), run in CI, use `--config` on multi-config Windows | Unlinked static archives & ignored `-DCMAKE_BUILD_TYPE` on `windows-latest` | PDF p.38 |
| 7 | Milestone 1 / CMake | **L-14** | Dead/copy-paste CMake directives, no-op `PDB_OUTPUT_DIRECTORY` on `STATIC` target, and broken VS Code generator typo | Root/module `CMakeLists.txt` and `.vscode/settings.json` | Remove empty `link_directories()`, fix `${SRC_FILES}`/`${SYSTEM_SRC}` in `source_group()`, use `COMPILE_PDB_OUTPUT_DIRECTORY` on `RoxMath`, fix `"Visual Studio 1 2022"` -> `"Visual Studio 17 2022"` | Dead directives, broken source groups, ignored PDB setting, broken VS Code generator | PDF p.38 |
| 8 | M2 Track A / C++ Safety | **C-01** | `RoxTagList::get()` missing `return` and `remove()` corrupting tag indices | Out-of-bounds `idx` (e.g., `-1` from missing tag) or `remove(non-last idx)` | Add `return` before `invalidObject<T>()` in both `get()` overloads; decrement stored indices `> idx` in `m_tags` on `remove(int idx)` | OOB vector read/write; corrupts `m_draw_cache[mesh_idx]` in `RoxLocation` | PDF p.2 |
| 9 | M2 Track A / C++ Safety | **C-02** | `RoxMemoryResourcesProvider::Resource::readChunk()` copies full `size` instead of `out_size` | Partial or offset `readChunk` (`out_size < size` or `offset > 0` or wraparound) | Copy `out_size` bytes; check `offset > size || out_size > size - offset` | Heap/stack write overflow into `out_data` and heap over-read past `data` | PDF p.2 |
| 10 | M2 Track A / C++ Safety | **C-08** | `RoxTmpBuffers::allocate_new()` unlocks mutex before allocating/marking `m_used` + integer wraparound & leak | Concurrent `allocate_new()`, wraparound `size + offset`, null `data`/`m_data`, `RoxTmpBufferRef` copy | Hold `m_mutex` across `allocate(size)`/`m_used` and `m_buffers.back()`; fix `copyTo`/`copyFrom` overflow & null checks; free `m_data` in destructor; fix `RoxTmpBufferRef` shallow-copy ownership | Double-allocate/UAF/double-free race; heap overflow in `memcpy`; memory leak | PDF p.5 |
| 11 | M2 Track A / C++ Safety | **C-09** | `RoxFileReference` guards process-wide static `RoxLru<FILE*, 64>` with a per-instance mutex | Concurrent file reads across distinct `RoxFileResource` instances | Use a shared static mutex protecting `getLru()` and all LRU accesses, `fseek`/`fread`, and eviction `fclose` paths | Unsynchronized race on `std::map`/`std::list` (heap corruption) + `fclose` UAF during `fseek`/`fread` | PDF p.5 |
| 12 | M2 Track A / C++ Safety | **C-10** | `RoxSkeleton::addIk()` and `addBound()` write `m_bones[idx]` OOB when `allow_invalid == true` | `allow_invalid == true` with OOB bone indices; invalid `eff`/`src`/`link` in `updateBone`/`updateIk` | Guard `m_bones[target_bone_idx]` and `m_bones[bone_idx]` bounds even when `allow_invalid == true`; bounds-check `updateBone()` and `updateIk()` | Direct heap buffer overflow write / OOB read | PDF p.6 |
| 13 | M2 Track A / C++ Safety | **H-11** | `RTextParser` heap underflow on `=value` lines, 1-byte OOB read on non-NUL buffers, and stale state across reuses | `=value` line (`eq == 0`), non-NUL-terminated buffer, reused `RTextParser` | Guard `eq == 0` before `skipWhitespacesBack(eq - 1)`; check `t < text + supposedSize` before `*t` in `getRealTextSize()`; call `clear()` in `loadFromData()` | Heap underflow `text[SIZE_MAX]` / SIGSEGV; 1-byte heap over-read; stale sections/names | PDF p.14 |
| 14 | M2 Track A / C++ Safety | **H-12** | `RoxShaderCodeParser` OOB string reads at EOF, `SIZE_MAX` underflow in `convertToMetal`, and infinite loop in `removeComments` | `uniform`/`varying`/`out` at EOF; `pos == 0` or `arg_start == 0` in `convertToMetal`; unclosed `/*` | Check `< code.length()` before indexing `type_from`/`name_from`; guard `pos > 0` and `arg_start == 0`; check `find("*/") == npos` | Heap OOB read / SIGSEGV or infinite loop hang | PDF p.15 |
| 15 | M2 Track A / C++ Safety | **H-15** | `RoxIndexedMap::operator=` self-assignment corrupts map into OOB vector access | `map = map;` self-assignment; broken header include/symbol | Add `if (this == &m) return *this;`; fix `#include "invalid_object.h"` -> `RoxInvalidObject.h` and `invalid_object` -> `invalidObject` | Clears `m_keys`/`m_indices` while leaving `m_objects` non-empty -> OOB read in `getByIdx(0)` | PDF p.16 |
| 16 | M2 Track A / C++ Safety | **H-16** | `RoxMemoryWriter` `size_t` underflow in size-counting mode & broken empty-string write | `m_data == nullptr` + `seek(offset > m_size)` then `write()`; `writeString("")`; string > 65535 bytes | Guard `m_offset > m_size` before `m_size - m_offset`; allow `writeString("")` to succeed; guard/reject strings `> 65535` bytes | Underestimated buffer sizes -> downstream heap buffer overflows; silent length truncation | PDF p.16 |
| 17 | M2 Track A / C++ Safety | **H-18** | `RoxCompositeResourcesProvider::addProvider()` self-deadlocks on re-adding a provider | Re-adding an already-registered provider | Extract unlocked internal `rebuildCacheUnlocked()` helper so `addProvider()` does not re-lock non-recursive `m_mutex` | Guaranteed self-deadlock (or UB) | PDF p.16–17 |
| 18 | M2 Track A / C++ Safety | **H-19** | `RoxMemoryResourcesProvider` leaks memory on `remove()`/destruction and omits null checks | `add()` OOM or `data == nullptr && size == 0`; `remove()`; destruction | Check `alignAlloc` null return; guard `size > 0` / `data != nullptr` before `memcpy`; `alignFree` in `remove()`; add destructor freeing all entries | Memory leaks on `remove()` and teardown; null deref on OOM or empty memcpy UB | PDF p.17 |
| 19 | M2 Track A / C++ Safety | **H-20** | `RoxFileResourcesProvider` mismatched `new[]`/`delete`, wrong `_findfirst` check, and unchecked `ftell` | Windows wide-char paths, `_findfirst` failure (`-1`), non-seekable `ftell` (`-1L`) | Replace `delete wname` with `delete[] wname`; check `hdl == -1` instead of `!hdl`; guard `ftell(file) < 0` before storing in `size_t m_size` | Heap corruption/UB and invalid-parameter crash on Windows; `SIZE_MAX` alloc attempt | PDF p.17 |
| 20 | M2 Track A / C++ Safety | **H-22** | `RoxSystem::getUserPath()` unbounded `strcpy` of `APPDATA` + unsynchronized lazy static init | `APPDATA >= 4095` bytes on Windows; concurrent first call on any platform | Bounded copy/concatenation for `APPDATA` + `"/"`; thread-safe C++11 static initialization (`getAppPath`, `getUserPath`) | Static buffer overflow; data race on concurrent first call | PDF p.18 |
| 21 | M2 Track A / C++ Safety | **H-23** | `RoxOutputStreamBase::operator<<` formats into a shared unsynchronized global `char buf[512]` | Multi-threaded logging or reentrant `output()` | Stack-local `char buf[...]` and `snprintf` inside each overload | Data race (UB) or buffer corruption | PDF p.18 |
| 22 | M2 Track A / C++ Safety | **H-25** | `RoxBitmap` OOB reads on 1px resize, YUV420 overflow on odd dimensions, and signed-shift/aliasing UB | `width == 1`/`height == 1`/`new_width == 0`/`width >= 32768` in `bitmapResize`; odd dims in `colorToYuv420`; alpha >= 128 & `uint32_t*` casts in `bitmapRgbToBgr` | Clamp indices & guard zero-dim / unsigned fixed-point math in `bitmapResize`; handle odd dims in `colorToYuv420`; unsigned shifts + `std::memcpy` in `bitmapRgbToBgr` (and lines 81, 117–118, 361, 384, 386, 486–487, 503–504) | Heap over-read/overflow; div-by-zero; signed-shift UB on opaque RGBA; strict-aliasing UB | PDF p.18–19 |
| 23 | M2 Track A / C++ Safety | **H-27** | `SharedMesh` raw `AdditionalData*` double-free/leak + `RoxMesh` `modifyMaterial`/`setMaterial` OOB | Value-copying `SharedMesh` in `RoxSceneShared::create()`; invalid `g.material_idx`; invalid group index in `setMaterial` | Safe ownership/copy-move/destructor for `SharedMesh::add_data`; bounds-check `g.material_idx` in `modifyMaterial()`/`getMatIdx()`; check `idx < getGroupsCount()` in `setMaterial()` | Double-free/leak of `AdditionalData`; heap OOB read; corrupting `invalidObject<RoxMaterial>()` | PDF p.19 |
| 24 | M2 Track A / C++ Safety | **M-11** | `RoxTileMap` unchecked negative dimensions, signed `int` overflow, and missing `<cstring>` | `w < 0 \|\| h < 0` or large `w * h` in `set()`/`resize()` | Validate `w >= 0 && h >= 0`, check multiplication overflow in `size_t`, add `#include <cstring>` | OOM / signed overflow UB / header portability failure | PDF p.29 |
| 25 | M2 Track A / C++ Safety | **M-13** | Uninitialized enum members in 4 format/texture constructors | Default-constructing `DirectDrawSurface`, `KhronosTexture`, `TGA`, `RoxTexture` | Initialize `DirectDrawSurface::type`/`pixel_format`, `KhronosTexture::pf`, `TGA::channels`, `RoxTexture::m_format` in default ctors | Reading uninitialized enum triggers UB (e.g., via H-09) | PDF p.30 |
| 26 | M2 Track A / C++ Safety | **M-14** | `RoxLogger::log()` and `RoxPlainFileLog::open()` missing null/negative-return checks | `fmt == nullptr`, negative `vsnprintf`/`_vscprintf`, `file_name == nullptr` | Null-check `fmt` and guard `< 0` format return in `RoxLogger::log()`; null-check `file_name` in `RoxPlainFileLog::open()` | Crash/OOM on null logger inputs or formatting errors | PDF p.30 |
| 27 | M2 Track A (+ B) / C++ Safety | **M-15** | Signed `char` passed directly to `<cctype>` (`tolower`/`isalpha`/`isdigit`/`isalnum`) across 5 files | Non-ASCII bytes (`>= 0x80`) on signed-`char` platforms | Cast to `unsigned char` before all `<cctype>` calls in 4 non-math files (Track A) + `RoxMathExprParser.cpp` and `*c <= ' '` UTF-8 stripping fix (Track B) | UB / OOB ctype table lookup / MSVC Debug CRT assertion; silent UTF-8 stripping | PDF p.30 |
| 28 | M2 Track A / C++ Safety | **L-02** | `RoxLru` UB on `count == 0` and uncompilable `clear()` typo | `RoxLru<T, 0>` / `count == 0` eviction; instantiating `clear()` | Guard `count == 0` before decrementing `m_list.end()`; rename `on_free` -> `onFree` in `clear()` | Decrementing `m_list.end()` on empty list (UB); compile failure if `clear()` instantiated | PDF p.36 |
| 29 | M2 Track A / C++ Safety | **L-03** | `RoxMemoryReader::test()` passes `nullptr` to `memcmp` | `test(nullptr, 0)` or `data == nullptr` | Guard `data == nullptr` before invoking `memcmp` | `memcmp(..., nullptr, 0)` is UB in C/C++ | PDF p.36 |
| 30 | M2 Track A / C++ Safety | **L-04** | `RoxTags` truncates tag offsets at 65,535 bytes | Total tag buffer `> 65535` bytes | Widen offset storage (`m_inds` / `idx`) from `unsigned short` to `uint32_t` or `size_t` | Silent truncation corrupting tag reads | PDF p.36 |
| 31 | M2 Track B / Math | **C-17** | `RoxMathExprParser` off-by-one enum dispatch for `length()`/`normalize()` causes OOB stack read/write | `length(vec2/3/4/scalar)`, `normalize(vec2/3/4/scalar)` | Use `type2 - 1` offset in `validateOp()` (`:780`, `:784`) and reject scalar `type2 == 1` | OOB stack read/write, `m_pos` underflow, wrong opcode dispatch | PDF p.8 |
| 32 | M2 Track B / Math | **C-18** | `RoxMathExprParser` constant expressions always evaluate to `0.0f` | Any constant expression (e.g., `"42"`, `"pi"`) | Assign `m_buf[0] = value;` (or ensure size 1 then assign) in `RoxStack::setConstant()` instead of no-op `m_buf.resize(1, value)` | Constant expressions silently return `0.0f` | PDF p.8 |
| 33 | M2 Track B / Math | **C-19** | Shunting-yard `infixToRpn()` pops only one operator instead of looping, corrupting precedence | `"1 - 2 * 3 + 4"`, `"10 / 2 ^ 2 * 3"` | Replace single `if` with `while` loop popping operators with `>=` precedence (respecting right-associativity of `^` if applicable) | Wrong evaluation (`-9` instead of `-1`, `0.833` instead of `7.5`) | PDF p.8–9 |
| 34 | M2 Track B / Math | **C-20** | `Quaternion(from, to)` produces `NaN` for antiparallel vectors | Antiparallel, scaled antiparallel, zero-length, or huge (`\|v\| >= 1e10`) vectors | Handle zero-length, avoid `lengthSq()*lengthSq()` overflow, clamp `dot/len` to `[-1, 1]`, handle 180° antiparallel rotation via orthogonal axis | `NaN` quaternion or `+Inf` overflow | PDF p.9 |
| 35 | M2 Track B / Math | **H-33** | `Vector4::operator-=` adds `w` instead of subtracting it | Any `Vector4::operator-=` (e.g., `OP_SUB_VEC4`) | Fix line 413 `w += v.w;` -> `w -= v.w;` | Corrupts `w` (`vec4(1,2,3,4) - vec4(1,1,1,1)` -> `(0,1,2,5)`) | PDF p.21 |
| 36 | M2 Track B / Math | **H-34** | `Aabb::sqDist()` omits zero-clamping, returning non-zero squared distances for interior points | Interior or partially-inside points | Clamp `Vector3::abs(origin - p) - delta` to `>= 0.0f` (`Vector3::max(..., Vector3::zero())`) before `lengthSq()` | Returns `300.0f` instead of `0.0f` for center, `225.0f` instead of `25.0f` for `(15,0,0)` | PDF p.21–22 |
| 37 | M2 Track B / Math | **H-35** | All `Ray::testIntersect*()` methods return `true` (phantom hit) on `NaN` inputs | `NaN` ray origin/dir or `NaN` AABB/triangle/sphere/plane | Reject non-finite inputs / invert ordered checks so `NaN` returns `false` | Phantom hits in `RoxMesh::raycast` / `RoxLocation::raycast` | PDF p.22 |
| 38 | M2 Track B / Math | **H-36** | `RoxMathExprParser::setFunction()` lacks `argsCount` bounds validation (heap OOB write) & drops `returnCount` on re-registration | `argsCount < 0` or `argsCount > 127`; re-registering existing function name | Validate `0 <= argsCount <= 127`; update `returnCount` and re-validate `m_stack` on re-registration | Heap OOB write/underflow in `RoxStack::call`; wrong stack arity | PDF p.22 |
| 39 | M2 Track B / Math | **H-37** | `RoxQuadtree` integer truncation and `int(delta) * 2` cause false misses in spatial queries | `delta < 1.0f`, fractional bounds like `[0.8, 4.6]`, negative coords like `-1.5f` | Use `floorf`/`ceilf` bounds (`min = floorf(origin - delta)`, `max = ceilf(origin + delta)`, `size = max - min`) in `quad(Aabb)`, `getter_Aabb`, `GetterVector3`, `getter_quad::checkAabb` | `getObjects(Aabb)` / `getObjects(Vector3)` silently miss intersecting objects | PDF p.22–23 |
| 40 | M2 Track B / Math | **H-38** | Animated meshes with `aabb_bone_extends` never update group AABBs, breaking frustum culling | Animated mesh with `aabb_bone_extends` & rotation | Update `m_groups[i].aabb` when `aabb_bone_extends` is active and rotate `ext.radius` extents by `m_transform.getRot()` | Animated mesh groups vanish when origin/stale static AABB leaves frustum | PDF p.23 |
| 41 | M2 Track B / Math | **H-39** | `Vector2::angle()` and `Vector3::angle()` pass unclamped dot products to `acosf`, returning `NaN` | Identical or antiparallel vectors (e.g., `Vector3(3,4,5)`, `Vector2(2,3)`) | Clamp dot product to `[-1.0f, 1.0f]` before `acosf` | Returns `NaN` instead of `0.0f` or `pi` | PDF p.23 |
| 42 | M2 Track B / Math | **M-17** | `AngleRad::is_between()` and `AngleDeg::is_between()` have dead shortest-arc swap logic and fail on unnormalized inputs | Unnormalized inputs or wrap-around arcs (e.g., `is_between(-100, 350, 10)`) | Normalize `angle`, `from`, `to` prior to comparison and fix dead `diff >= pi` / `diff >= 180.0f` swap condition | Shortest-arc swap never runs; wrap-around returns false positives | PDF p.31 |
| 43 | M2 Track B / Math | **M-18** | `RoxBezier::get()` extrapolates discontinuously for `x` in `(-1/16, 0)` and triggers float-to-int UB on large/`NaN` `x` | `x < 0`, `x > 1`, `±Inf`, `NaN` on linear and curved paths | Reject `NaN` and clamp `x` to `[0.0f, 1.0f]` before `(int)` cast on both linear (`:48-49`) and curved paths | Negative extrapolation for `(-1/16, 0)`, jump at `-1/16`, float-to-int UB on `±Inf`/`NaN` | PDF p.31 |
| 44 | M2 Track B / Math | **M-19** | `Quaternion::applyWeight()` lacks antipodal `w < 0` flip and leaves output unnormalized (propagated into `RoxMesh`) | `Quaternion(0,0,0,-1).applyWeight(0.5f)` or bone quats with `w < 0` | Flip `q` when `w < 0` and normalize output (and normalize in `RoxMeshInternal::updateSkeleton()` `:944`) | Collapses to `(0,0,0,0)`; 180° long-way blend; non-unit quats scale skinned meshes | PDF p.31–32 |
| 45 | M2 Track B / Math | **M-20** | `RoxMeshInternal::animSetTime()` can infinite-loop for large `t` or `±Inf` on looping animations | Large `dt`/`t` (`\|t\| >= 2^24 * anim_len_f`), `±Inf`, `NaN`, `anim_len_f <= 0` | Replace `while` loops with `fmodf`; guard non-finite `t` and `anim_len_f <= 0` | Main thread hangs indefinitely | PDF p.32 |
| 46 | M2 Track B / Math | **M-21** | `RoxMathExprParser` accepts unclosed `(`, misapplies unary `-`/`/` to vectors, and lacks div/mod/sqrt guards | `"(1 + 2"`, `"sin(1"`, `"-vec3(1,2,3)"`, `"vec3(1,2,3)/2"`, div/mod by 0, `sqrt(-1)` | Reject unclosed `(` in `infixToRpn()`; add `default:` error path in `calculate()`; fix/validate unary `-` and `/` on vectors; guard div-by-0, mod-by-0, negative `sqrt` | Silent mis-evaluation and `Inf`/`NaN` injection | PDF p.32 |
| 47 | M2 Track B / Math | **M-22** | `Matrix4::get_rot()` and `Quaternion(const Matrix4&)` corrupt rotations on scaled matrices | Scaled matrices (non-unit scale or zero scale) | Factor out upper 3x3 column/row scale cleanly (return identity on zero scale) and normalize quaternion | Non-unit/corrupted quaternion (zero scale yields `(0,0,0.5,0)` instead of identity) | PDF p.32 |
| 48 | M2 Track B / Math | **M-24** | `RoxMesh` AABB presence checks accept inverted negative-delta AABBs | Inverted/empty AABB (`min > max`, negative delta) | Require `delta.x >= 0 && delta.y >= 0 && delta.z >= 0` in `RoxMeshInternal::initFromShared()` and `RoxMesh::raycast()` | Sets `m_has_aabb = true` -> permanent frustum culling & failed raycasts | PDF p.33 |
| 49 | M2 Track B / Math | **M-25** | `RoxCamera::getFrustum()` cache is not invalidated when `RoxRender::RoxTransform::setOrientationMatrix()` changes | Calling `setOrientationMatrix()` without changing camera transform/proj | Track orientation matrix revision counter in `RoxRender::RoxTransform` and invalidate frustum cache in `RoxCamera::getFrustum()` | Frustum culling uses stale orientation | PDF p.33 |
| 50 | M2 Track B / Math | **L-06** | Strict-aliasing pointer casts in `RoxMathExprParser` | `RoxStack::getN<T>()`, `READ_CONST` | Replace `float*`/`int*` pointer reinterpretation with `std::memcpy` | Strict-aliasing UB | PDF p.37 |
| 51 | M2 Track B / Math | **L-11** | `Matrix4::ortho()` rejects valid small frustum extents (`< 0.01f`) & `Quaternion(axis, angle)` / `normalize()` / `invert()` edge cases | Small ortho box (e.g., `[-0.004, 0.004]`), non-unit `axis`, near-zero quat, non-unit quat `invert()` | Lower `Matrix4::ortho()` epsilon (`0.01f` -> reasonable float epsilon); normalize `axis` in `Quaternion(axis, angle)`; return identity on degenerate `normalize()`; divide by `lengthSq()` in `invert()` | Zoomed-in ortho collapses to identity; non-unit/degenerate quaternion errors | PDF p.38 |
| 52 | M2 Track B / Math | **L-12** | `RoxFrustum::testIntersect(const Vector3&)` diverges on degenerate planes & `RoxCamera::setRot(zero)` snaps to `+X` | Plane with `\|p.n\| <= 1e-4`; `RoxCamera::setRot(Vector3(0,0,0))` | Evaluate `p.n.dot(v) + p.d` in `RoxFrustum::testIntersect(Vector3)`; preserve orientation on zero direction in `RoxCamera::setRot(Vector3)` | Nullifies `p.d` on degenerate plane; snaps camera to `(1,0,0)` on zero vector | PDF p.38 |
| 53 | M3 Track C / OpenGL | **C-03** | Heap buffer overflow on `COLOR_R32F` / `DEPTH16` / `DEPTH24` / cubemap / unaligned texture readback | `RoxTexture::getData()` on `R32F`, `DEPTH16`, `DEPTH24`, cubemaps, non-4-byte-aligned `RGB`/`GREYSCALE` | 64-bit `size_t` sizing, `sizeof(float)` for `R32F`, remove stray `break;` for `DEPTH16`/`DEPTH24`, `* 6` for cubemaps, `w * h` cubemap stride, `GL_DEPTH_ATTACHMENT` for depth, `GL_PACK_ALIGNMENT = 1` (restored after) | 2x–6x heap buffer overflow; incomplete FBO on depth readback | PDF p.3 |
| 54 | M3 Track C / OpenGL | **C-04** | Uninitialized `ShaderObj::uniform::cache_idx` heap corruption & `GL_INVALID_OPERATION` on `float`/`vec2` uniforms | `setUniform` on sampler uniform; `RoxShader::setUniform` on scalar `float`/`vec2`; OOB `RoxRenderObjects::get`/`remove` | Initialize `handler`/`cache_idx`; guard sampler uniforms from `uniform_cache`; fix `RoxShader::setUniform*` counts (`1` for scalar/vec2) and pass `m_buf`; bounds-check `RoxRenderObjects::get`/`remove` | Arbitrary heap corruption; `GL_INVALID_OPERATION` leaving scalar/vec2 unchanged | PDF p.3 |
| 55 | M3 Track C / OpenGL | **C-05** | `RoxRenderOpengl::resolveTarget()` corrupts shadowed texture state with raw GL texture ID | `resolveTarget()` followed by `set_texture(-1, 0)` / `applyState` / `removeTexture` | Write pool index `a.tex_idx` instead of `tex.tex_id` to `applied_state.textures[0]` (`:1245`) | OOB `std::vector` access/crash whenever `tex_id >= textures.m_objects.size()` | PDF p.4 |
| 56 | M3 Track C / OpenGL | **C-21** | Windows `WM_CLOSE` calls `finish()` on wrong singleton, leaking WGL context and spinning on destroyed `HWND` | Closing window on Windows (`WM_CLOSE`) | Fix `createPlatformAdapter()` vs `WM_CLOSE` singleton mismatch (`pThis->finish(...)`, clean `WM_DESTROY`/`PostQuitMessage`, clear `pThis->m_hWnd`) | Skips `onFree()`, leaks `m_hglrc`/`m_hdc`, infinite spin in `while (m_hWnd)` | PDF p.9 |
| 57 | M3 Track C / OpenGL | **H-01** | Shader/program GL leaks on compile/binary-load failure, unchecked GL 4.1 extension pointers, and broken binary shader wrapper | Shader compile/binary errors; GL 3.3 drivers lacking `GL_ARB_get_program_binary`; binary shader use | Free shader/program/pool slots on errors; check `GL_LINK_STATUS` before `glValidateProgram`; `std::memcpy` instead of `GLenum*` cast; null-check `glProgramParameteri`/`glProgramBinary`/`glGetProgramBinary`; populate `m_buf`/`m_uniforms` in `RoxShader::setProgramBinaryShader`; fix capacity/init/stale-bind in `getProgramBinaryShader` | GL handle/pool leaks; null-pointer crash on GL 3.3; empty uniform tables | PDF p.10 |
| 58 | M3 Track C / OpenGL | **H-04** | `setVertexLayout()` deletes bound VAO without clearing `applied_state.vertex_buffer` | Changing vertex layout of most recently drawn VBO | Clear `applied_state.vertex_buffer = -1` when deleting the currently bound VAO | Next `draw()` skips VAO recreation and draws with VAO 0 (`GL_INVALID_OPERATION`) | PDF p.11–12 |
| 59 | M3 Track C / OpenGL | **H-05** | Windows WGL context creation: unchecked WGL proc pointers, MSAA downgrades to legacy context, handle leaks, uninitialized ctor members | Windows startup, missing WGL extensions, `antialiasing > 0`, early init errors | Initialize all ctor members; add destructor; null-check all WGL proc/ext pointers & handles; abort on `gladLoadGL()` failure; preserve GL 3.3 Core Profile + VSync with `antialiasing > 0`; clean up OS/GL handles on early errors | Crash on missing WGL extensions; MSAA loses Core Profile & VSync; handle leaks | PDF p.12 |
| 60 | M3 Track C / OpenGL | **H-09** | `RoxTexture::buildTexture()` fallback conversion bugs & `updateRegion()` broken `&&` guard / shift UB / ignored `mip` | Fallback texture conversion with `mip_count > 1` or `RGBA`; `updateRegion` on unbuilt 2D tex, cubemap, `mip >= 32`, `x+width` wrap, nonzero `mip` | Fix per-mip size accumulation; fix dead `COLOR_BGRA` branch; stop mutating caller's `data_a[i]` with dangling `tmp_buf`; change `&&` -> `\|\|`, guard `mip >= 32` & `x + width` wrap, forward `mip` | Heap OOB read, uninitialized upload, dangling pointers, `textures.get(-1)` OOB, `GL_INVALID_ENUM` | PDF p.13–14 |
| 61 | M3 Track C / OpenGL | **H-10** | `RoxMaterial::missingTexture()` uploads stack pointers as 2D texture instead of cubemap + `RoxMaterial` OOB pass indexing | Missing cubemap texture; invalid `getPassName(idx)`; `removePass()` while bound; `Pass::updateMaps` | Call `buildCubemap(...)` in `missingTexture(true)`; bounds-check `getPassName(int idx)`; reset/adjust `m_last_set_pass_idx` in `removePass()`; initialize `m_uniforms_idxs_map` to `-1` | Stack pointer bytes leaked to GPU; heap OOB reads | PDF p.14 |
| 62 | M3 Track C / OpenGL | **M-01** | VAO caches stale IBO GL handle (`active_vao_ibuf`) across IBO deletion/reuse; `applied_state.index_buffer` is dead | Deleting & reusing an IBO GL handle name | Track `applied_state.index_buffer` and invalidate `VertexBuffer::active_vao_ibuf` on `removeIndexBuffer()` | Reused IBO name skips `glBindBuffer` and draws with EBO 0 (`GL_INVALID_OPERATION`) | PDF p.26 |
| 63 | M3 Track C / OpenGL | **M-02** | `GL_UNPACK_ALIGNMENT` missing in `updateTexture()` and incomplete for multi-mip uploads in `create_texture_()` | Multi-mip `RGB`/`GREYSCALE` textures (e.g., 2x2/1x1 mips); unaligned `updateRegion` | Set `GL_UNPACK_ALIGNMENT` per mip level in `create_texture_()` and in `updateTexture()` (restoring afterward) | Corrupted pixels and OOB buffer reads | PDF p.26 |
| 64 | M3 Track C / OpenGL | **M-03** | Shadowed GL state desync in `apply_viewport_state`, `clear`, `rglBindTexture`, and `getTextureData` | State invalidation, external texture bind, early `getTextureData()` | Add `\|\| ignore_cache_vp` on `glScissor`, `\|\| ignore_cache` on `glColorMask`/`glDepthMask`, track external texture in `rglBindTexture`, initialize `default_fbo_idx` before `getTextureData()` | Stale scissor, skipped clears, leaked external texture bindings, `GL_INVALID_OPERATION` | PDF p.26–27 |
| 65 | M3 Track C / OpenGL | **M-04** | Inverted mipmap minification filter logic and unchecked anisotropic filtering extension | Mipmapped textures; drivers without `GL_EXT_texture_filter_anisotropic` | Swap `FILTER_LINEAR`/`FILTER_NEAREST` mipmap minification filters in `gl_setup_filtration()`; check extension before querying/setting anisotropy | Inverted minification filter; `GL_INVALID_ENUM` without ext | PDF p.27 |
| 66 | M3 Track C / OpenGL | **M-05** | `RoxMaterialInternal::unset()` leaks render states and fallback/replaced texture bindings | Material modifying `depth_test`/`cull_face` or using fallback/`global_textures_replace` | Restore `depth_test`, `depth_comparison`, `cull_face`, `cull_order` and unbind fallback/replaced texture slots in `unset()` | Corrupts subsequent non-material draws (`RoxDebugDraw`, `RoxScreenQuad`, raw `RoxVBO`) | PDF p.27 |
| 67 | M3 Track C / OpenGL | **M-07** | Transform feedback bugs & `RoxVBO` count/overflow defects | `removeVertexBuffer(0)`, TF draw with strips, `RoxVBO::transformFeedback`/`draw`/`getVertexData`/`getIndexData` | Default `active_transform_feedback = -1`; unbind `GL_TRANSFORM_FEEDBACK_BUFFER`; restore `GL_RASTERIZER_DISCARD`; reject/validate strip primitives; fix `RoxVBO::transformFeedback()` state copy order; fix integer overflows in `draw`/`getVertexData`/`getIndexData` | Rasterizes into active FBO, leaks TF bindings, errors on strips, signed/unsigned overflows | PDF p.28 |
| 68 | M3 Track C / OpenGL | **L-01** | Signed left shift into sign bit `(1 << 31)` in `RoxWindowsAdapter::wnd_proc` | Executing `wnd_proc` | Change `(1 << 31)` to `(1U << 31)` | Signed left-shift UB in C++17 | PDF p.36 |
| 69 | M3 Track C / OpenGL | **L-07** | `RoxVBO::setVertexData()` ignores `usage` hint; `RoxDebugDraw` lacks destructor and churns VBO/VAO per frame | `setVertexData` with non-static usage; `RoxDebugDraw` teardown / varying primitive counts | Forward `usage` to `createVertexBuffer`; add `~RoxDebugDraw()`; avoid reallocating VBO/VAO when capacity suffices | Always `STATIC_DRAW`; GPU leak if `release()` skipped; per-frame VBO/VAO churn | PDF p.37 |
| 70 | M3 Track C / OpenGL | **L-08** | NPOT DXT compressed texture size undercalculation | Non-multiple-of-4 DXT dimensions (e.g., 6x6) | Replace `(w > 4 ? w : 4) / 4 * (h > 4 ? h : 4) / 4` with `((w + 3) / 4) * ((h + 3) / 4)` | `GL_INVALID_VALUE` in `glCompressedTexImage2D` | PDF p.37 |
| 71 | M3 Track C / OpenGL | **L-10** | Minor context/resource lifecycle edge cases (`RoxLinuxAdapter`, `RoxScene::RoxTexture::crop`, `RoxScene::RoxShader::build`) | X error on `glXCreateContextAttribsARB`; null `buf.getData()` in `crop()`; failed `loadRoxShader` in `build()` | Call `glXDestroyContext` on X error before nulling `m_context`; null-check `buf.getData()` before `bitmapCrop()`; do not call `create(s)` when `loadRoxShader` fails | GLX context leak; null deref in `bitmapCrop`; clobbers valid shader | PDF p.37–38 |

---

## Detailed Finding Specifications (Verbatim/Faithful PDF Details)

---

### MILESTONE 1 — CMake Hygiene, Warnings, Sanitizers & Test Harness (7 Findings)

#### H-42 — Complete absence of sanitizer setup (ASan, UBSan, TSan, LSan, MSan)
- **Severity / PDF Domain**: High `[CMake / Build]` (PDF p.24)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `Sanitizer CMake options / presets / CI jobs (all absent)`
  - Repo Files: `CMakeLists.txt` (root), new `CMakePresets.json`, `.github/workflows/ci.yml`
- **Root Cause (PDF)**: The build system provides no options, presets, or flags (`-fsanitize=address,undefined`, `-fsanitize=thread`, `-fno-omit-frame-pointer`) to enable sanitizers, and CI executes only plain Debug/Release builds with no sanitizer runs or test suite.
- **Impact / Trigger (PDF)**: Memory corruption, leaks, UB, and data races (`C-01`–`C-17`, `H-11`–`H-31`) go completely undetected in development and CI.
- **Recommended Fix & Edge Cases**:
  - Add CMake options (e.g., `ROX_ENABLE_ASAN_UBSAN` / `ROX_ENABLE_TSAN` or unified sanitizer option, mutually exclusive) and `CMakePresets.json` presets for ASan+UBSan (`-fsanitize=address,undefined -fno-omit-frame-pointer`) and TSan (`-fsanitize=thread -fno-omit-frame-pointer`), applying sanitizer flags to both compile and link steps.
  - **Nuance vs `ORIGINAL_REQUEST.md`**: `ORIGINAL_REQUEST.md` specifically scopes H-42 to ASan+UBSan and TSan options/presets (LSan is bundled with ASan on Linux; MSan requires instrumented libc++ and is not requested). Keep sanitizer flags gated cleanly on GCC/Clang so MSVC builds do not break.

#### H-43 — Zero compiler warning flags and zero binary/hardening flags
- **Severity / PDF Domain**: High `[CMake / Build]` (PDF p.24–25)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `target_compile_options` / `target_link_options` / `CMAKE_CXX_VISIBILITY_PRESET` (all absent)
  - Repo Files: `CMakeLists.txt` (root), `Engine/CMakeLists.txt`, and/or `Engine/RoxCore/*/CMakeLists.txt`, `Engine/RoxGraphics/*/CMakeLists.txt` (do NOT apply strict engine C++ warning flags to third-party `Dependencies/glad/src/glad.c` if it breaks).
- **Root Cause (PDF)**: No warning flags (`-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wuninitialized -Wundef -Wformat=2` or `/W4 /permissive-`) and no hardening/visibility flags (`-fstack-protector-strong`, `-D_FORTIFY_SOURCE=2`, `-Wl,-z,relro,-z,now`, `CMAKE_CXX_VISIBILITY_PRESET hidden`) are configured on any target or in CI.
- **Impact / Trigger (PDF)**: Real bugs (missing `return` paths, uninitialized members, signed/unsigned narrowing, MSVC C4273 DLL mismatch, `#if WIN32` / `#elif TARGET_OS_IPHONE` `-Wundef` bugs) compile silently, and Release binaries ship unhardened.
- **Recommended Fix & Edge Cases**:
  - **Nuance vs `ORIGINAL_REQUEST.md` (IMPORTANT)**:
    - `ORIGINAL_REQUEST.md` explicitly scopes the warning flags to **`-Wall -Wextra -Wundef -Wformat=2` on GCC/Clang** and **`/W4 /permissive-` on MSVC** plus **Release hardening flags** (`-fstack-protector-strong`, `-D_FORTIFY_SOURCE=2`, `-Wl,-z,relro,-z,now` on Release GCC/Clang Linux) on engine targets without breaking existing valid code.
    - Notice the PDF also mentions `CMAKE_CXX_VISIBILITY_PRESET hidden` and `-Wpedantic -Wshadow -Wconversion` — do NOT add `-Werror` or `CMAKE_CXX_VISIBILITY_PRESET hidden` in a way that breaks linking or triggers excluded C-22 (`rox_engine` SHARED export visibility) or excluded M-31 (`#if WIN32` / `#elif TARGET_OS_IPHONE` which will emit `-Wundef` warnings unless handled carefully — note `-Wundef` is a warning, NOT an error unless `-Werror` is set!).
    - On Release `-D_FORTIFY_SOURCE=2`: note `-D_FORTIFY_SOURCE=2` requires `-O1`+ (Release/RelWithDebInfo) and may warn if already defined by distro toolchain (`-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2` or generator expression `$<$<CONFIG:Release>:...>`).

#### M-26 — Unconditional `CMAKE_CONFIGURATION_TYPES ... FORCE` and unguarded `CMAKE_BUILD_TYPE ... FORCE` corrupt build configs
- **Severity / PDF Domain**: Medium `[CMake / Build]` (PDF p.33–34)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `CMAKE_BUILD_TYPE`, `CMAKE_CONFIGURATION_TYPES`
  - Repo File: `CMakeLists.txt` (lines 18, 36–38, 41)
- **Root Cause (PDF)**: Lines 36–38 force `CMAKE_BUILD_TYPE` without checking `GENERATOR_IS_MULTI_CONFIG`. Line 41 unconditionally forces `CMAKE_CONFIGURATION_TYPES` to `"Debug;Release"` across *all* generators, overwriting macOS `"Release;Debug"` (`:18`), deleting `RelWithDebInfo`/`MinSizeRel` on Visual Studio/Xcode, and making single-config generators falsely appear multi-config.
- **Impact / Trigger (PDF)**: Developers/CI cannot use `RelWithDebInfo` or `MinSizeRel`, and downstream multi-config detection breaks.
- **Recommended Fix & Edge Cases**:
  - Check `get_property(isMultiConfig GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)`.
  - Only set a default `CMAKE_BUILD_TYPE` when `NOT isMultiConfig AND NOT CMAKE_BUILD_TYPE` (without `FORCE`).
  - Remove unconditional `set(CMAKE_CONFIGURATION_TYPES "Debug;Release" ... FORCE)` so multi-config generators retain `Debug;Release;RelWithDebInfo;MinSizeRel` and single-config generators leave `CMAKE_CONFIGURATION_TYPES` unset.
  - **Guard**: Do NOT touch the `elseif(APPLE)` block (`:18`) beyond removing the unconditional line 41 override (see excluded M-29).

#### M-27 — Missing `CMAKE_CXX_EXTENSIONS OFF`, `target_compile_features`, and `CMAKE_C_STANDARD`
- **Severity / PDF Domain**: Medium `[CMake / Build]` (PDF p.34)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `CMAKE_CXX_STANDARD 17`
  - Repo Files: `CMakeLists.txt` (root), `Engine/CMakeLists.txt` / engine module `CMakeLists.txt`, `Dependencies/CMakeLists.txt` (for `GLAD` / `glad.c`)
- **Root Cause (PDF)**: Leaving `CMAKE_CXX_EXTENSIONS` unset defaults GCC/Clang to `-std=gnu++17` instead of strict ISO `-std=c++17`; global `CMAKE_CXX_STANDARD` does not propagate `cxx_std_17` as a `PUBLIC` target usage requirement; `glad.c` has no explicit C standard.
- **Impact / Trigger (PDF)**: GNU extensions silently compile on Linux and break MSVC; consumers with an older default C++ standard fail on engine headers.
- **Recommended Fix & Edge Cases**:
  - Set `set(CMAKE_CXX_EXTENSIONS OFF)` (and `CMAKE_C_STANDARD 11` or `99` + `CMAKE_C_EXTENSIONS OFF` or `target_compile_features(GLAD PRIVATE c_std_99)` / `c_std_11` for `glad.c`).
  - Propagate `target_compile_features(<target> PUBLIC cxx_std_17)` on engine targets.
  - Verify `glad.c` and all Linux/POSIX engine headers (`RoxMutex.cpp`, `RoxLinuxAdapter.cpp`, `RoxSystem.cpp`, etc.) compile cleanly under strict `-std=c++17` (no GNU extensions, e.g., watch out for `M_PI` or POSIX macros if `-std=c++17` hides `_GNU_SOURCE`/`_POSIX_C_SOURCE`).

#### M-30 — `file(GLOB_RECURSE ...)` without `CONFIGURE_DEPENDS` across all 10 modules
- **Severity / PDF Domain**: Medium `[CMake / Build]` (PDF p.35)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `file(GLOB_RECURSE ...)`
  - Repo Files (ALL 10 engine modules, 13 calls total verified via grep):
    1. `Engine/RoxCore/RoxApp/CMakeLists.txt` (lines 3, 5)
    2. `Engine/RoxCore/RoxFormats/CMakeLists.txt` (line 2)
    3. `Engine/RoxCore/RoxInput/CMakeLists.txt` (lines 3, 5)
    4. `Engine/RoxCore/RoxLogger/CMakeLists.txt` (line 2)
    5. `Engine/RoxCore/RoxMath/CMakeLists.txt` (line 2)
    6. `Engine/RoxCore/RoxMemory/CMakeLists.txt` (line 2)
    7. `Engine/RoxCore/RoxResources/CMakeLists.txt` (line 2)
    8. `Engine/RoxCore/RoxSystem/CMakeLists.txt` (lines 3, 5)
    9. `Engine/RoxGraphics/RoxRender/CMakeLists.txt` (line 2)
    10. `Engine/RoxGraphics/RoxScene/CMakeLists.txt` (line 2)
- **Root Cause (PDF)**: Every engine module discovers sources via `file(GLOB_RECURSE)` without `CONFIGURE_DEPENDS`.
- **Impact / Trigger (PDF)**: Adding, deleting, or renaming `.cpp`/`.h` files produces stale incremental builds until manual reconfiguration.
- **Recommended Fix & Edge Cases**:
  - Change every `file(GLOB_RECURSE <VAR> ...)` in all 10 modules to `file(GLOB_RECURSE <VAR> CONFIGURE_DEPENDS ...)`.
  - **Guard**: Do NOT change the `*.mm` patterns in `RoxScene/CMakeLists.txt` or Apple `if(APPLE)` branches (excluded M-29).

#### L-13 — CI never links a consumer binary/test and passes `-DCMAKE_BUILD_TYPE` on multi-config Windows
- **Severity / PDF Domain**: Low `[CMake / CI]` (PDF p.38)
- **Exact File(s) & Symbol(s)**:
  - Repo Files: `.github/workflows/ci.yml`, `CMakeLists.txt` (enable `CTest` / `add_subdirectory(tests)` or test target), new unit-test source files under `tests/` (never under `.agents/teamwork/`).
- **Root Cause (PDF)**: CI builds only unlinked static archives and the empty `rox_engine` stub with no test/sample target, no warning/sanitizer flags, and passes ignored `-DCMAKE_BUILD_TYPE` to Visual Studio on `windows-latest`, allowing `C-22`, `H-41`, `H-44`, and `H-45` to pass CI green.
- **Impact / Trigger (PDF)**: Silent build/link regressions and zero test execution in CI.
- **Recommended Fix & Edge Cases**:
  - Add a real CTest unit-test executable linking the existing static sub-libraries directly (`RoxMath`, `RoxMemory`, `RoxFormats`, `RoxResources`, `RoxLogger`, `RoxSystem`, `RoxRender`, `RoxScene`, etc. — plus system libs like `Threads::Threads`/`dl`/`X11`/`GL` as needed by the test target ONLY, NOT modifying `rox_engine` SHARED/STATIC or C-22/H-44!).
  - Wire CTest execution into `.github/workflows/ci.yml` (and sanitizer CI job if appropriate).
  - Fix Windows multi-config CI build/test to pass `--config Debug` / `--config Release` (and `-C Debug`/`-C Release` to `ctest`) instead of ignored `-DCMAKE_BUILD_TYPE`.

#### L-14 — Dead/copy-paste CMake directives, no-op `PDB_OUTPUT_DIRECTORY` on `STATIC` target, and broken VS Code generator typo
- **Severity / PDF Domain**: Low `[CMake / Build]` (PDF p.38)
- **Exact File(s) & Symbol(s)**:
  - Repo Files (exact lines verified):
    - `CMakeLists.txt:53` — empty `link_directories(...)`
    - `CMakeLists.txt:94` — `source_group(TREE ${CMAKE_SOURCE_DIR} FILES ${SRC_FILES})` (`${SRC_FILES}` is empty)
    - `Engine/RoxCore/CMakeLists.txt:40` — `source_group(TREE ${CMAKE_SOURCE_DIR} PREFIX "Core" FILES ${SRC_FILES})` (`${SRC_FILES}` is empty)
    - `Engine/RoxGraphics/CMakeLists.txt:29` — `source_group(TREE ${CMAKE_SOURCE_DIR} PREFIX "Graphics" FILES ${SRC_FILES})` (`${SRC_FILES}` is empty)
    - `Engine/RoxCore/RoxApp/CMakeLists.txt:37` — `source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SYSTEM_SRC})` (typo for `${APP_SRC}`)
    - `Engine/RoxCore/RoxFormats/CMakeLists.txt:20` — `source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SYSTEM_SRC})` (typo for `${FORMATS_SRC}`)
    - `Engine/RoxCore/RoxMath/CMakeLists.txt:17` — `PDB_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/$<CONFIG>` (no-op on `STATIC` target `RoxMath`; needs `COMPILE_PDB_OUTPUT_DIRECTORY`)
    - `.vscode/settings.json:99` — `"cmake.generator": "Visual Studio 1 2022"` (typo for `"Visual Studio 17 2022"`)
- **Root Cause (PDF)**: Empty `link_directories()`; `source_group()` passed empty `${SRC_FILES}` or typoed `${SYSTEM_SRC}` (for `${APP_SRC}`/`${FORMATS_SRC}`); `PDB_OUTPUT_DIRECTORY` is a no-op on `STATIC` target `RoxMath` (needs `COMPILE_PDB_OUTPUT_DIRECTORY`); `.vscode/settings.json:99` has `"cmake.generator": "Visual Studio 1 2022"` (typo for `"Visual Studio 17 2022"`).
- **Recommended Fix & Edge Cases**:
  - Remove dead `link_directories()` and dead `${SRC_FILES}` `source_group()` calls (note also check `CMakeLists.txt:97` only if related — wait: `CMakeLists.txt:97` is cited in excluded H-44, so leave `:97` untouched!).
  - Fix `${SYSTEM_SRC}` -> `${APP_SRC}` in `RoxApp/CMakeLists.txt` and `${SYSTEM_SRC}` -> `${FORMATS_SRC}` in `RoxFormats/CMakeLists.txt`.
  - Replace `PDB_OUTPUT_DIRECTORY` with `COMPILE_PDB_OUTPUT_DIRECTORY` in `Engine/RoxCore/RoxMath/CMakeLists.txt:17` (do NOT change `${CMAKE_BINARY_DIR}` -> `${PROJECT_BINARY_DIR}` — that's excluded M-32!).
  - Fix `.vscode/settings.json:99` to `"Visual Studio 17 2022"`.

---

### MILESTONE 2 — TRACK A: Core C++ Memory Safety & Threading (23 Findings)

#### C-01 — `RoxTagList::get()` missing `return` and `remove()` corrupting tag indices
- **Severity / PDF Domain**: Critical `[C++ Safety]` (PDF p.2)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxTagList::get`, `RoxTagList::remove`
  - Repo File: `Engine/RoxCore/RoxMemory/RoxTagList.h`
- **Root Cause (PDF)**: Both `get(int idx)` overloads call `invalidObject<t>();` without `return`, falling through to `return m_elements[idx];`. Additionally, `remove(int idx)` erases `m_elements[idx]` without decrementing stored indices `> idx` in `m_tags`.
- **Impact / Trigger (PDF)**: Any out-of-bounds `idx` (including `get(tag, idx)` on a missing tag where `getIdx` returns `-1`) or any tag lookup after removing a non-last element performs an OOB vector read/write (and corrupts `m_draw_cache[mesh_idx]` in `RoxLocation`).
- **Recommended Fix & Edge Cases**:
  - Add `return` before `invalidObject<t>();` in both `const` and non-`const` `get(int idx)` overloads (also ensure negative `idx` and `idx >= size` are caught).
  - In `remove(int idx)`, validate `idx`, erase tag entries pointing to `idx` (if not already done), and decrement every stored index `> idx` in `m_tags`.
  - **Guard**: Do NOT modify `RoxInvalidObject.h` (`invalidObject<T>()`) — that is excluded H-17.

#### C-02 — `RoxMemoryResourcesProvider::Resource::readChunk()` copies full `size` instead of `out_size`
- **Severity / PDF Domain**: Critical `[C++ Safety]` (PDF p.2)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `Resource::readChunk`
  - Repo File: `Engine/RoxCore/RoxResources/RoxMemoryResourcesProvider.cpp` (lines 49, 52)
- **Root Cause (PDF)**: Line 52 executes `memcpy(out_data, data + offset, size);` using the full resource `size` instead of `out_size`. Line 49 (`out_size + offset > size`) is also vulnerable to `size_t` wraparound.
- **Impact / Trigger (PDF)**: Every partial or offset `readChunk` call (`out_size < size` or `offset > 0`) overflows the caller's `out_data` buffer (heap/stack write overflow) and reads `offset` bytes past `data` (heap over-read).
- **Recommended Fix & Edge Cases**:
  - Validate `offset > size || out_size > size - offset` (plus guard `out_size == 0` / `out_data == nullptr` / `data == nullptr` safely).
  - Copy `out_size` bytes: `if (out_size > 0) memcpy(out_data, data + offset, out_size);`.

#### C-08 — `RoxTmpBuffers::allocate_new()` unlocks mutex before allocating/marking `m_used` + integer wraparound & leak
- **Severity / PDF Domain**: Critical `[C++ Safety]` (PDF p.5)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxTmpBuffers::allocate_new`, `RoxTmpBuffer::copyTo`, `copyFrom`
  - Repo Files: `Engine/RoxCore/RoxMemory/RoxTmpBuffers.h`, `Engine/RoxCore/RoxMemory/RoxTmpBuffers.cpp` (lines 70, 79, 113–114, 120–121, 127–128)
- **Root Cause (PDF)**: `allocate_new()` unlocks `m_mutex` (lines 113, 120, 127) *before* calling `allocate(size)` (lines 114, 121, 128), which sets `m_used = true` and calls `alignFree`/`alignAlloc`; line 128 also dereferences `m_buffers.back()` outside the lock. `copyTo`/`copyFrom` (lines 70, 79) check `size + offset > m_size` (vulnerable to `size_t` wraparound) and omit null checks on `data` and `m_data`. `RoxTmpBuffers` has no destructor freeing `m_data`, and `RoxTmpBufferRef` permits shallow copying of raw `m_buf`.
- **Impact / Trigger (PDF)**: Concurrent `allocate_new()` calls race on `m_used == false`, double-allocate the same buffer, and concurrently `alignFree`/`alignAlloc` `m_data` (double-free / UAF); `size + offset` wraparound causes heap buffer overflow in `memcpy`.
- **Recommended Fix & Edge Cases**:
  - Keep `m_mutex` locked across finding/pushing buffer, setting `m_used = true`, allocating, and returning the buffer reference (also ensure `release()` / `m_used = false` is synchronized under `m_mutex` for TSan cleanliness!).
  - In `copyTo`/`copyFrom`, check `offset > m_size || size > m_size - offset`, handle `size == 0` cleanly, and verify `data != nullptr && m_data != nullptr`.
  - Add `~RoxTmpBuffers()` calling `alignFree` on all buffers' `m_data`.
  - Fix `RoxTmpBufferRef` ownership semantics (move-only or reference-counted / proper copy-assignment handling — verify existing callers in `RoxTexture::getData` return-by-value so C++17 move/copy elision or shared refcount compiles without breaking public API!).
  - **Edge case**: Watch `RoxTmpBuffers` destruction order vs static destruction and callers that return `RoxTmpBufferRef` by value (`Engine/RoxGraphics/RoxScene/RoxTexture.cpp:407` returns `RoxTmpBufferRef` by value, so move ctor/assign or refcount MUST work seamlessly!).

#### C-09 — `RoxFileReference` guards process-wide static `RoxLru<FILE*, 64>` with a per-instance mutex
- **Severity / PDF Domain**: Critical `[C++ Safety]` (PDF p.5)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxFileReference`, `RoxFileResource`
  - Repo File: `Engine/RoxCore/RoxResources/RoxFileResourcesProvider.cpp` (lines 76, 79–83, 87, 356–362, 393–399)
- **Root Cause (PDF)**: `RoxFileReference` declares a non-static member `RoxMutex m_mutex` (line 87) to protect a single process-wide static `RoxLru<FILE*, 64>` (`getLru()`, lines 79–83).
- **Impact / Trigger (PDF)**: Concurrent file reads across different `RoxFileResource` instances race unsynchronized on `RoxLru`'s `std::map`/`std::list` (heap corruption), and LRU eviction calls `fclose(f)` (line 76) while another thread executes `fseek`/`fread` (lines 356–362, 393–399) — UAF on `FILE*`.
- **Recommended Fix & Edge Cases**:
  - Replace per-instance `m_mutex` with a function-local static / class-static `RoxMutex` (e.g., `static RoxMutex& getMutex()`) and hold it across EVERY LRU access, eviction (`fclose`), and `fseek`/`fread`/`ftell` operation on the borrowed `FILE*` (do not release the lock while holding a raw `FILE*` that another thread could evict and `fclose()`!).

#### C-10 — `RoxSkeleton::addIk()` and `addBound()` write `m_bones[idx]` OOB when `allow_invalid == true`
- **Severity / PDF Domain**: Critical `[C++ Safety]` (PDF p.6)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxSkeleton::addIk`, `addBound`, `updateBone`, `updateIk`
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxSkeleton.cpp` (lines 105, 205, 208, 220, 269, 272, 278, 316, 323, 326, 384, 386)
- **Root Cause (PDF)**: Passing `allow_invalid == true` bypasses the bounds guards on lines 205/208/269/272, yet lines 220 (`m_bones[target_bone_idx].ik_idx`) and 278 (`m_bones[bone_idx].bound_idx`) unconditionally index `m_bones` out-of-bounds. Invalid `eff`/`src`/`link` indices also cause OOB access in `updateBone` (line 105) and `updateIk` (lines 316, 323, 326, 384, 386).
- **Impact / Trigger (PDF)**: Direct heap buffer overflow write whenever `addIk`/`addBound` is invoked with `allow_invalid == true` and an out-of-range bone index.
- **Recommended Fix & Edge Cases**:
  - Guard `target_bone_idx >= 0 && target_bone_idx < (int)m_bones.size()` before writing `m_bones[target_bone_idx].ik_idx` in `addIk()`, and `bone_idx >= 0 && bone_idx < (int)m_bones.size()` before writing `m_bones[bone_idx].bound_idx` in `addBound()`, even when `allow_invalid == true`.
  - Add bounds checks on all bone / `eff` / `src` / `link` / `parent` indices in `updateBone()` (`:105`) and `updateIk()` (`:316, 323, 326, 384, 386`).

#### H-11 — `RTextParser` heap underflow on `=value` lines, 1-byte OOB read on non-NUL buffers, and stale state across reuses
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.14)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RTextParser::getSubsectionsCount`, `getRealTextSize`, `skipWhitespacesBack`, `loadFromData`
  - Repo File: `Engine/RoxCore/RoxFormats/RoxTextParser.cpp` (line 430, etc.) & `RoxTextParser.h`
- **Root Cause (PDF)**: (a) A subsection line starting with `=` (`eq == 0`) passes `eq - 1` (`SIZE_MAX`) to `skipWhitespacesBack`, reading `text[SIZE_MAX]` (`text[-1]`) and scanning backwards through memory. (b) `getRealTextSize` (`:430`: `while (*t && t < text + supposedSize)`) dereferences `*t` before checking bounds — 1-byte OOB read past every non-NUL-terminated input buffer. (c) `loadFromData` never calls `clear()`, leaving stale `subsectionParsed` / `subsections` / `names` across reuses.
- **Impact / Trigger (PDF)**: Heap underflow / `SIGSEGV` on `=value` lines; 1-byte heap over-read on every non-NUL-terminated buffer parsed by `RTextParser`.
- **Recommended Fix & Edge Cases**:
  - Guard `eq == 0` before calling `skipWhitespacesBack` (and also verify `skipWhitespacesBack` itself handles `pos == 0` without underflow!).
  - Reverse condition in `getRealTextSize`: `while (t < text + supposedSize && *t)`.
  - Call `clear()` at the beginning of `loadFromData()`.
  - **Guard**: Do NOT touch `#include "RoxRender/..."` in `RoxTextParser.h:18` (excluded H-44).

#### H-12 — `RoxShaderCodeParser` OOB string reads at EOF, `SIZE_MAX` underflow in `convertToMetal`, and infinite loop in `removeComments`
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.15)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `parseVars`, `convertToMetal`, `removeComments`
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxShaderCodeParser.cpp` (lines 552, 586–597, 844–848, 857–858, 866–867)
- **Root Cause (PDF)**: (a) `parseVars` indexes `code[type_from]` (`:858`, computed at `:857`) and `code[name_from]` (`:867`, computed at `:866`) *before* checking `< code.length()` — OOB read when `uniform`/`varying`/`out` appears at EOF. (b) `convertToMetal` reads `m_code[pos - 1]` without checking `pos > 0` (`:552`) and underflows `name_start = name_end - 1` to `SIZE_MAX` when `arg_start == 0` (`:586-597` -> `m_code[SIZE_MAX]`). (c) `removeComments` (`:844-848`) omits checking `find("*/") == npos`; for an unclosed `/*` at offset `1`, `(npos - 1) + 2 == 0` loops `erase(1, 0)` forever.
- **Impact / Trigger (PDF)**: Heap OOB read / `SIGSEGV` or infinite hang on malformed shader inputs.
- **Recommended Fix & Edge Cases**:
  - Check `type_from < code.length()` and `name_from < code.length()` before indexing in `parseVars()`.
  - Guard `pos > 0` at `:552`, and guard `arg_start == 0` / `name_end == 0` / `name_start > 0` before decrementing in `convertToMetal()`.
  - In `removeComments()`, if `find("*/", pos + 2) == std::string::npos`, erase to end of string (`m_code.erase(pos)`) and break.

#### H-15 — `RoxIndexedMap::operator=` self-assignment corrupts map into OOB vector access
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.16)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxIndexedMap::operator=`, `getByIdx`
  - Repo File: `Engine/RoxCore/RoxMemory/RoxIndexedMap.h` (lines 16, 84, 164, 168)
- **Root Cause (PDF)**: Missing `if (this == &m) return *this;`. Self-assignment clears `m_keys` (`:164`) and `m_indices` (`:168`) before iterating them while leaving `m_objects` non-empty. Next `getByIdx(0)` checks `idx >= m_objects.size()` (`:84`) and reads `m_indices[0]` on an empty vector. (Also `#include "invalid_object.h"` at `:16` / `invalid_object` do not match `RoxInvalidObject.h` / `invalidObject`.)
- **Impact / Trigger (PDF)**: Self-assignment `map = map;` breaks invariants and causes heap OOB read on next lookup.
- **Recommended Fix & Edge Cases**:
  - Add `if (this == &m) return *this;` at the top of `operator=`.
  - Fix `#include "invalid_object.h"` -> `#include "RoxInvalidObject.h"` and `invalid_object` -> `invalidObject`.
  - Check `idx < 0 || idx >= m_indices.size()` in `getByIdx()` as defensive hardening if needed.

#### H-16 — `RoxMemoryWriter` `size_t` underflow in size-counting mode & broken empty-string write
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.16)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMemoryWriter::write`, `seek`, `writeString`
  - Repo File: `Engine/RoxCore/RoxMemory/RoxMemoryWriter.h` (lines 32, 35)
- **Root Cause (PDF)**: In size-counting mode (`m_data == nullptr`), `seek(offset)` allows `m_offset > m_size`. Next `write()` computes `m_size - m_offset` (`:35`), underflowing `size_t` to `~SIZE_MAX` and skipping `m_size = m_offset + size`. `writeString("")` returns `false` (`:32` rejects `size == 0`) after writing the 2-byte length, and strings `> 65535` bytes silently truncate `len`.
- **Impact / Trigger (PDF)**: Underestimated buffer sizes in callers using size-counting mode lead to downstream heap buffer overflows.
- **Recommended Fix & Edge Cases**:
  - In `write()`, check `if (m_offset > m_size || size > m_size - m_offset)` (and guard `m_offset + size` overflow) before updating `m_size = m_offset + size`.
  - In `writeString()`, reject strings with `len > 65535` (`UINT16_MAX`) before writing anything; when `len == 0`, return `true` after writing the 2-byte zero length without calling `write(str, 0)` (or let `write(str, 0)` succeed cleanly when `size == 0` without calling `memcpy` with null).

#### H-18 — `RoxCompositeResourcesProvider::addProvider()` self-deadlocks on re-adding a provider
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.16–17)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxCompositeResourcesProvider::addProvider`, `rebuildCache`
  - Repo File: `Engine/RoxCore/RoxResources/RoxCompositeResourcesProvider.cpp` (lines 56, 64, 190) & `.h`
- **Root Cause (PDF)**: Acquires `RoxLockGuardWrite lock(m_mutex)` (`:56`) and calls `rebuildCache()` (`:64`), which acquires `RoxLockGuardWrite lock(m_mutex)` (`:190`) again on a non-recursive lock.
- **Impact / Trigger (PDF)**: Guaranteed self-deadlock (or UB) whenever an already-registered provider is added again.
- **Recommended Fix & Edge Cases**:
  - Extract a private `rebuildCacheUnlocked()` called by both `rebuildCache()` (after acquiring write lock) and `addProvider()` (while already holding write lock). Check if any other methods call `rebuildCache()` while holding `m_mutex` too!

#### H-19 — `RoxMemoryResourcesProvider` leaks memory on `remove()`/destruction and omits null checks
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.17)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMemoryResourcesProvider::add`, `remove`
  - Repo Files: `Engine/RoxCore/RoxResources/RoxMemoryResourcesProvider.h`, `Engine/RoxCore/RoxResources/RoxMemoryResourcesProvider.cpp`
- **Root Cause (PDF)**: `add()` allocates via `alignAlloc(size, 16)` without checking null (and passes `nullptr` to `memcpy` when `data == nullptr && size == 0`). `remove()` erases the entry without `alignFree`, and the class has no destructor.
- **Impact / Trigger (PDF)**: Memory leak on every `remove()` and provider teardown; null dereference on allocation failure.
- **Recommended Fix & Edge Cases**:
  - In `add()`: if `size > 0`, verify `data != nullptr`, check `alignAlloc` return for `nullptr` (fail cleanly without inserting/leaking), and only call `memcpy` when `size > 0`. If `add()` overwrites an existing entry with the same name, free the old entry's memory too!
  - In `remove()`: call `alignFree` on the removed resource's `data` before erasing.
  - Add `~RoxMemoryResourcesProvider()` freeing all remaining entries via `alignFree`.
  - **Guard**: Do NOT touch `IRoxResourcesProvider` virtual destructor (excluded M-09).

#### H-20 — `RoxFileResourcesProvider` mismatched `new[]`/`delete`, wrong `_findfirst` check, and unchecked `ftell`
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.17)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxFileReference::RoxLru::onAccess`, `has`, `enumerateFolder`, `RoxFileResource::open`
  - Repo File: `Engine/RoxCore/RoxResources/RoxFileResourcesProvider.cpp` (lines 66/69, 166/170, 248, 425)
- **Root Cause (PDF)**: (a) Mismatched `new WCHAR[len]` / scalar `delete wname;` (`:66/69`, `166/170`, Windows). (b) `_findfirst` failure check tests `if (!hdl)` instead of `if (hdl == -1)` (`:248`, Windows), passing `-1` to `_findclose(-1)`. (c) `m_size = ftell(file);` (`:425`) ignores `-1L`, converting it to `SIZE_MAX`.
- **Impact / Trigger (PDF)**: Heap corruption/UB and invalid-parameter crashes on Windows; `SIZE_MAX` allocation attempt on non-seekable files.
- **Recommended Fix & Edge Cases**:
  - Change scalar `delete wname;` to `delete[] wname;` at both `:69` and `:170` (check all other `new WCHAR[...]` in the file too).
  - Change `if (!hdl)` to `if (hdl == -1)` at `:248` (note `_findfirst` returns `intptr_t`, `-1` on failure).
  - At `:425`, capture `long pos = ftell(file);`, if `pos < 0` fail cleanly (close/return false / set `m_size = 0`) instead of casting `-1L` to `size_t`.

#### H-22 — `RoxSystem::getUserPath()` unbounded `strcpy` of `APPDATA` + unsynchronized lazy static init
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.18)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxSystem::getAppPath`, `RoxSystem::getUserPath`
  - Repo File: `Engine/RoxCore/RoxSystem/RoxSystem.cpp`
- **Root Cause (PDF)**: Unbounded `strcpy(path, p)` + `strcat(path, "/")` of `getenv("APPDATA")` into `static char path[4096]` on Windows, plus unsynchronized lazy init of `static path` / `has_path` on all platforms.
- **Impact / Trigger (PDF)**: Static buffer overflow when `APPDATA >= 4095` bytes; data race on concurrent first call.
- **Recommended Fix & Edge Cases**:
  - Use C++11 thread-safe function-local `static const std::string` (or `std::call_once` / lambda-initialized `static`) in both `getAppPath()` and `getUserPath()` so concurrent first calls are 100% race-free under TSan.
  - On Windows, use bounded copy (`snprintf` or `std::string` capped / bounded copy into buffer) instead of unbounded `strcpy`/`strcat`, and handle `getenv("APPDATA") == nullptr` safely.
  - **Guard**: Do NOT touch `#elif TARGET_OS_IPHONE` (`:145`, excluded M-31) or `#pragma comment(lib, "winmm.lib")` (`:178`, excluded H-44).

#### H-23 — `RoxOutputStreamBase::operator<<` formats into a shared unsynchronized global `char buf[512]`
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.18)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxOutputStreamBase::operator<<`
  - Repo File: `Engine/RoxCore/RoxLogger/RoxOutputStream.cpp`
- **Root Cause (PDF)**: All numeric stream overloads `sprintf` into a single file-scope `char buf[512]` without synchronization before invoking virtual `output(buf)`.
- **Impact / Trigger (PDF)**: Data race (UB) when logging from multiple threads or buffer corruption on reentrant `output()`.
- **Recommended Fix & Edge Cases**:
  - Remove the file-scope `char buf[512]` and use a stack-local `char buf[512]` (or appropriately sized stack buffer) with `snprintf(buf, sizeof(buf), ...)` in each overload.
  - **Guard**: Do NOT add `virtual ~RoxOutputStreamBase()` (excluded M-09).

#### H-25 — `RoxBitmap` OOB reads on 1px resize, YUV420 overflow on odd dimensions, and signed-shift/aliasing UB
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.18–19)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `bitmapResize`, `colorToYuv420`, `bitmapRgbToBgr`
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxBitmap.cpp` (lines 81, 117–118, 361, 384, 386, 486–487, 503–504, 518–534)
- **Root Cause (PDF)**:
  - (a) `bitmapResize` reads `cdata[channels]`, `cdata[stride]`, `cdata[stride_1]` unconditionally -> heap over-read when `width == 1` or `height == 1`; div-by-zero when `new_width == 0 || new_height == 0`; signed shift UB `(width - 1) << 16` when `width == 0` or `>= 32768`.
  - (b) `colorToYuv420` (`:518-534`) overflows `dst_u`/`dst_v` and over-reads `data` when `width` or `height` is odd.
  - (c) `bitmapRgbToBgr` (`:361, 386`) shifts `(data[3] << 24)` in signed `int` (UB whenever alpha `>= 128`), and lines `81, 117-118, 361, 384, 386, 486-487, 503-504` perform unaligned/strict-aliasing `uint32_t*` casts on `uint8_t*`.
- **Impact / Trigger (PDF)**: Heap over-read/overflow on 1px resize or odd YUV420 frames; signed shift UB on every opaque RGBA pixel in `bitmapRgbToBgr`.
- **Recommended Fix & Edge Cases**:
  - **Nuance vs `ORIGINAL_REQUEST.md`**: The PDF explicitly lists **all** unaligned/strict-aliasing `uint32_t*` cast lines in `RoxBitmap.cpp`: lines `81, 117-118, 361, 384, 386, 486-487, 503-504` — fix ALL of them using unsigned arithmetic and `std::memcpy`, not just `bitmapRgbToBgr`!
  - In `bitmapResize`: guard `width == 0 || height == 0 || new_width == 0 || new_height == 0 || !data || !dst`; compute fixed-point step in `uint64_t` (avoiding signed `<< 16` UB for `width >= 32768`); clamp `x1 = std::min(x0 + 1, width - 1)` and `y1 = std::min(y0 + 1, height - 1)` so 1px edges never read OOB.
  - In `colorToYuv420`: handle odd `width`/`height` safely (clamp chroma sampling to `x + 1 < width`, `y + 1 < height` and ensure U/V loop bounds match `(width / 2) * (height / 2)` or floor/ceil contract without overflowing `dst_u`/`dst_v`).

#### H-27 — `SharedMesh` raw `AdditionalData*` double-free/leak + `RoxMesh` `modifyMaterial`/`setMaterial` OOB
- **Severity / PDF Domain**: High `[C++ Safety]` (PDF p.19)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `SharedMesh`, `RoxMesh::modifyMaterial`, `setMaterial`, `getMatIdx`
  - Repo Files: `Engine/RoxGraphics/RoxScene/RoxMesh.h`, `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` (lines 449, 601, 623) — **SHARED WITH TRACK B (H-38, M-19, M-20, M-24)!**
- **Root Cause (PDF)**: (a) `SharedMesh` owns raw `AdditionalData* add_data` deleted only in `release()` with no destructor or copy/move ops; `RoxSceneShared::create()` copies `SharedMesh` by value (`RoxSharedResources.h:65`) -> double-free or leak. (b) `modifyMaterial` (`:601`) stores unchecked `g.material_idx`, causing `mat(mat_idx)` (`:449`) to read `m_replaced_materials` OOB if `material_idx >= materials.size()`. (c) `setMaterial` (`:623`) validates group index `idx` against `getMaterialsCount()` instead of `getGroupsCount()`.
- **Impact / Trigger (PDF)**: Double-free/leak of `AdditionalData`; heap OOB read on invalid group `material_idx`; out-of-range group mutation corrupting `invalidObject<RoxMaterial>()`.
- **Recommended Fix & Edge Cases**:
  - Give `SharedMesh` proper Rule-of-5 (destructor, deep-copy copy ctor/assign, move ctor/assign — or `std::shared_ptr`/`std::unique_ptr` with deep copy, ensuring `release()` resets cleanly to `nullptr` without double-free) while keeping `add_data` usage compatible.
  - In `RoxMesh::modifyMaterial()` (`:601`) and `getMatIdx()` / `mat()`, bounds-check `g.material_idx` against `materials.size()` (`>= 0 && < (int)materials.size()`).
  - In `RoxMesh::setMaterial()` (`:623`), validate `idx >= 0 && idx < getGroupsCount()` (not `getMaterialsCount()`).

#### M-11 — `RoxTileMap` unchecked negative dimensions, signed `int` overflow, and missing `<cstring>`
- **Severity / PDF Domain**: Medium `[C++ Safety]` (PDF p.29)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxTileMap::set`, `resize`
  - Repo File: `Engine/RoxCore/RoxMemory/RoxTileMap.h`
- **Root Cause (PDF)**: No validation for `w < 0 || h < 0`; `w * h` computed in signed `int` (overflow UB / negative-to-`size_t` wraparound); uses `memcpy` without `#include <cstring>`.
- **Impact / Trigger (PDF)**: OOM / signed overflow UB on invalid map dimensions; header portability failure.
- **Recommended Fix & Edge Cases**:
  - Add `#include <cstring>` (and `<limits>` if needed).
  - Validate `w >= 0 && h >= 0` in `set()` and `resize()`, and compute `static_cast<size_t>(w) * static_cast<size_t>(h)` with overflow check (`w > 0 && static_cast<size_t>(h) > SIZE_MAX / static_cast<size_t>(w)`).

#### M-13 — Uninitialized enum members in 4 format/texture constructors
- **Severity / PDF Domain**: Medium `[C++ Safety]` (PDF p.30)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `DirectDrawSurface::type`/`pixel_format`, `KhronosTexture::pf`, `TGA::channels`, `RoxTexture::m_format`
  - Repo Files (ALL 4 verified):
    1. `Engine/RoxCore/RoxFormats/RoxDirectDrawSurface.h:48` — **SHARED WITH EXCLUDED C-13, M-12**
    2. `Engine/RoxCore/RoxFormats/RoxKhronosTexture.h:52` — **SHARED WITH EXCLUDED M-12**
    3. `Engine/RoxCore/RoxFormats/RoxTruevisionGraphicsAdapter.h:62` — **SHARED WITH EXCLUDED C-12, M-12**
    4. `Engine/RoxGraphics/RoxRender/RoxTexture.h:140` — **SHARED WITH TRACK C (C-03, H-09 in `.cpp`)**
- **Root Cause (PDF)**: Enum fields are left uninitialized by default constructors.
- **Impact / Trigger (PDF)**: Reading enum members prior to a successful load/build triggers UB (e.g., via H-09 on `RoxTexture::updateRegion`).
- **Recommended Fix & Edge Cases**:
  - Initialize ONLY the enum member fields in the 4 default constructors to valid default enum enumerators.
  - **Guard**: Do NOT touch any parsing/decoding logic in `RoxDirectDrawSurface`, `RoxKhronosTexture`, or `RoxTruevisionGraphicsAdapter` (excluded C-12, C-13, M-12).

#### M-14 — `RoxLogger::log()` and `RoxPlainFileLog::open()` missing null/negative-return checks
- **Severity / PDF Domain**: Medium `[C++ Safety]` (PDF p.30)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxLogger::log`, `RoxPlainFileLog::open`
  - Repo Files: `Engine/RoxCore/RoxLogger/RoxLogger.cpp`, `Engine/RoxCore/RoxLogger/RoxPlainFileLog.cpp`
- **Root Cause (PDF)**: `log(const char* fmt, ...)` omits null check on `fmt` and does not guard against negative `vsnprintf`/`_vscprintf` return values (which wrap to huge `size_t`); `open` passes unchecked `file_name` to `fopen`.
- **Impact / Trigger (PDF)**: Crash/OOM on null logger inputs or formatting errors.
- **Recommended Fix & Edge Cases**:
  - In `RoxLogger::log()`: return early if `!fmt`; check `vsnprintf`/`_vscprintf` return `< 0` before casting to `size_t` / allocating.
  - In `RoxPlainFileLog::open()`: return `false` if `!file_name || !file_name[0]` (or `!file_name`) before calling `fopen`.

#### M-15 (Non-Math Portion — 4 Files) — Signed `char` passed directly to `<cctype>` (`tolower`/`isalpha`/`isdigit`/`isalnum`) across 5 files
- **Severity / PDF Domain**: Medium `[C++ Safety]` (PDF p.30)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `Multiple parsers and resource name normalizers`
  - Track A Repo Files (4 of the 5 files, exact lines verified via grep):
    1. `Engine/RoxCore/RoxResources/RoxSharedResources.h` (lines 155, 250) — **SHARED WITH EXCLUDED H-03!** Touch ONLY the `tolower` lambdas!
    2. `Engine/RoxCore/RoxResources/RoxCompositeResourcesProvider.cpp` (lines 117, 164, 274)
    3. `Engine/RoxCore/RoxFormats/RoxStringConvert.cpp` (line 27) — **Guard**: Do NOT touch `#include` in `RoxStringConvert.h:17` (excluded H-44).
    4. `Engine/RoxGraphics/RoxRender/RoxShaderCodeParser.cpp` (lines 51, 1114; note line 1035 already casts `(unsigned char)`)
  - *(5th file `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` is assigned exclusively to Track B.)*
- **Root Cause (PDF)**: Passes signed `char` directly to `<cctype>` functions without casting to `unsigned char`.
- **Impact / Trigger (PDF)**: Undefined behavior (out-of-bounds lookup in libc ctype tables / assertion failure on MSVC Debug CRT) on any non-ASCII byte (`>= 0x80`).
- **Recommended Fix & Edge Cases**:
  - Replace bare `::tolower` / `std::tolower(c)` / `isalnum(c)` / `isalpha(s[i])` with `[](unsigned char c) { return static_cast<char>(std::tolower(c)); }` / `std::isalnum(static_cast<unsigned char>(c))` / `std::isalpha(static_cast<unsigned char>(s[i]))`.

#### L-02 — `RoxLru` UB on `count == 0` and uncompilable `clear()` typo
- **Severity / PDF Domain**: Low `[C++ Safety]` (PDF p.36)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxLru`
  - Repo File: `Engine/RoxCore/RoxMemory/RoxLru.h` (lines 35–36, 70) — **SHARED WITH EXCLUDED M-09**
- **Root Cause (PDF)**: When `count == 0`, lines 35–36 decrement `m_list.end()` on an empty list (UB); `clear()` (`:70`) calls misspelled `on_free(...)` instead of `onFree(...)` (fails to compile if instantiated).
- **Recommended Fix & Edge Cases**:
  - Guard `if (count == 0)` / `!m_list.empty()` before decrementing `m_list.end()`.
  - Rename `on_free(...)` to `onFree(...)` at line 70.
  - **Guard**: Do NOT add `virtual ~RoxLru()` (excluded M-09).

#### L-03 — `RoxMemoryReader::test()` passes `nullptr` to `memcmp`
- **Severity / PDF Domain**: Low `[C++ Safety]` (PDF p.36)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMemoryReader::test`
  - Repo File: `Engine/RoxCore/RoxMemory/RoxMemoryReader.h`
- **Root Cause (PDF)**: No `data != nullptr` guard; `test(nullptr, 0)` invokes `memcmp(..., nullptr, 0)` (UB in C/C++).
- **Recommended Fix & Edge Cases**:
  - Guard `if (size == 0) return true;` (or check `if (!data) return size == 0;` — verify exact desired semantics for `test(nullptr, 0)` vs `test(nullptr, N)` so `memcmp` is never called with null pointer).

#### L-04 — `RoxTags` truncates tag offsets at 65,535 bytes
- **Severity / PDF Domain**: Low `[C++ Safety]` (PDF p.36)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxTags`
  - Repo File: `Engine/RoxGraphics/RoxScene/RoxTags.h` (lines 55, 75, 91)
- **Root Cause (PDF)**: Offsets stored in `unsigned short`; total tag buffer `> 65,535` bytes silently truncates offsets, corrupting tag reads.
- **Recommended Fix & Edge Cases**:
  - Widen `m_inds` and local offset variables from `unsigned short` to `uint32_t` (or `size_t`) without changing public API signatures.

---

### MILESTONE 2 — TRACK B: Math, Camera, Raycast, Quadtree & Expression Parser (22 Unique + M-15 Math)

#### C-17 — `RoxMathExprParser` off-by-one enum dispatch for `length()`/`normalize()` causes OOB stack read/write
- **Severity / PDF Domain**: Critical `[C++ Safety / Math]` (PDF p.8)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMathExprParser::RoxStackValidator::validateOp`
  - Repo File: `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` (lines 780, 784)
- **Root Cause (PDF)**: `FuncType` places `FUNC_LEN2..4` at `FUNC_LEN + 1..3` (and `FUNC_NORM2..4` at `FUNC_NORM + 1..3`), but `validateOp()` computes `m_ops[idx] += type2;` (`:780, 784`) where `type2` is `1..4` instead of `type2 - 1` (and does not reject scalar `type2 == 1`).
- **Impact / Trigger (PDF)**: `length(vec2(3,4))` dispatches `FUNC_LEN3` (OOB stack read + `m_pos` underflow via `pop<2>()`); `length(vec3(...))` dispatches `FUNC_LEN4` (OOB read); `length(vec4(...))` overflows into `FUNC_NORM` (no-op); `normalize(vec2/vec3)` dispatches `FUNC_NORM3`/`FUNC_NORM4` (OOB stack write); `normalize(vec4(...))` overflows into `FUNC_VEC2` (no-op); scalar `length(x)`/`normalize(x)` read/write OOB as `vec2`.
- **Recommended Fix & Edge Cases**:
  - Reject `type2 < 2 || type2 > 4` (returning error / `false` for scalar `type2 == 1`) and use `m_ops[idx] += (type2 - 1);` at `:780` and `:784`.

#### C-18 — `RoxMathExprParser` constant expressions always evaluate to `0.0f`
- **Severity / PDF Domain**: Critical `[Math]` (PDF p.8)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMathExprParser::RoxStack::setConstant`, `RoxMathExprParser::parse`
  - Repo File: `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp`
- **Root Cause (PDF)**: `RoxStack()` initializes `m_buf` to size `1` (`{0.0f}`). `setConstant(value)` calls `m_buf.resize(1, value)`, which only fills newly added elements and is a no-op when `m_buf.size() >= 1`. `parse()` takes this fast path for constant expressions and clears `m_ops`.
- **Impact / Trigger (PDF)**: Every constant expression (e.g., `RoxMathExprParser("42").calculate()` or `parse("pi")`) returns `0.0f` instead of the constant, silently breaking shader params, particle scripts, and procedural postprocess expressions.
- **Recommended Fix & Edge Cases**:
  - In `setConstant(float value)`: `m_buf.resize(1); m_buf[0] = value;` (or `m_buf.assign(1, value);`). Verify multi-component constant expressions if any also work.

#### C-19 — Shunting-yard `infixToRpn()` pops only one operator instead of looping, corrupting precedence
- **Severity / PDF Domain**: Critical `[Math]` (PDF p.8–9)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `infixToRpn`
  - Repo File: `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` (lines 193–195)
- **Root Cause (PDF)**: Lines 193–195 pop only a single operator from `stc` instead of looping `while` the top operator has `>=` precedence.
- **Impact / Trigger (PDF)**: `1 - 2 * 3 + 4` only pops `*`, leaving `[-, +]` on the stack and producing RPN `1 2 3 * 4 + -` (`-9` instead of `-1`); `10 / 2 ^ 2 * 3` evaluates to `0.833` instead of `7.5`.
- **Recommended Fix & Edge Cases**:
  - Replace `if` with `while (!stc.empty() && ...)` popping all operators with higher precedence, or equal precedence when left-associative (check right-associativity for `^` / unary `-`!). Verify both PDF test cases: `1 - 2 * 3 + 4 == -1` and `10 / 2 ^ 2 * 3 == 7.5`.

#### C-20 — `Quaternion(from, to)` produces `NaN` for antiparallel vectors
- **Severity / PDF Domain**: Critical `[Math]` (PDF p.9)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMath::Quaternion::Quaternion(const Vector3&, const Vector3&)`
  - Repo File: `Engine/RoxCore/RoxMath/RoxQuaternion.cpp`
- **Root Cause (PDF)**: Computes `w = sqrtf(0.5f * (1.0f + from.dot(to) / len))` and `v = cross(from, to) / (len * 2.0f * w)` without clamping `dot / len` to `[-1, 1]` or handling the 180° (`w == 0`) case; `from.lengthSq() * to.lengthSq()` also overflows to `+Inf` for `|v| >= 1e10`.
- **Impact / Trigger (PDF)**: `Quaternion(Vector3(1,0,0), Vector3(-1,0,0))` produces `w = 0`, `v = (0,0,0)/0 = (NaN,NaN,NaN)`. Scaled antiparallel vectors like `(1,2,3)` and `(-1.1f,-2.2f,-3.3f)` yield `dot/len = -1.000000119f`, making `sqrtf(< 0)` return `NaN` for both `w` and `v`.
- **Recommended Fix & Edge Cases**:
  - Normalize `from` and `to` safely (using `length()` instead of `lengthSq() * lengthSq()`, or scaling to prevent overflow for `|v| >= 1e10`); return identity if either vector is zero/degenerate.
  - Clamp `dot` of unit vectors to `[-1.0f, 1.0f]`.
  - For antiparallel vectors (`dot <= -1.0f + eps`), pick a guaranteed orthogonal axis (e.g., cross with `(1,0,0)` or `(0,1,0)` whichever is less parallel), normalize it, and set `w = 0, v = axis`.
  - Normalize the final quaternion.

#### H-33 — `Vector4::operator-=` adds `w` instead of subtracting it
- **Severity / PDF Domain**: High `[Math]` (PDF p.21)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMath::Vector4::operator-=`
  - Repo File: `Engine/RoxCore/RoxMath/RoxVector.h` (line 413)
- **Root Cause (PDF)**: Line 413 literally writes `w += v.w;` instead of `w -= v.w;`.
- **Impact / Trigger (PDF)**: Every `Vector4::operator-=` call corrupts `w` (e.g., `RoxMathExprParser` `OP_SUB_VEC4` evaluates `vec4(1,2,3,4) - vec4(1,1,1,1)` to `(0,1,2,5)`).
- **Recommended Fix & Edge Cases**: Change `w += v.w;` to `w -= v.w;`.

#### H-34 — `Aabb::sqDist()` omits zero-clamping, returning non-zero squared distances for interior points
- **Severity / PDF Domain**: High `[Math]` (PDF p.21–22)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMath::Aabb::sqDist`
  - Repo File: `Engine/RoxCore/RoxMath/RoxAabb.h` (or `RoxAabb.cpp`)
- **Root Cause (PDF)**: Computes `(Vector3::abs(origin - p) - delta).lengthSq()` without clamping negative components to `0` (`Vector3::max(..., Vector3::zero())`).
- **Impact / Trigger (PDF)**: For box `origin=(0,0,0)`, `delta=(10,10,10)`, `sqDist((0,0,0))` returns `300.0f` instead of `0.0f`, and `sqDist((15,0,0))` returns `225.0f` instead of `25.0f`.
- **Recommended Fix & Edge Cases**: Clamp componentwise to `>= 0.0f` (`Vector3::max(Vector3::abs(origin - p) - delta, Vector3::zero()).lengthSq()`).

#### H-35 — All `Ray::testIntersect*()` methods return `true` (phantom hit) on `NaN` inputs
- **Severity / PDF Domain**: High `[Math / Picking]` (PDF p.22)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `Ray::testIntersect`, `testIntersectTriangle`, `testIntersectSphere`, `testIntersectPlane`
  - Repo File: `Engine/RoxCore/RoxMath/RoxRay.cpp` (and `RoxRay.h`)
- **Root Cause (PDF)**: Every miss check uses ordered floating-point comparisons (`<`, `>`) which evaluate to `false` on `NaN`, falling through to `return true;`.
- **Impact / Trigger (PDF)**: A `NaN` ray (e.g., from `RoxCamera::screenToRay()` with `NaN` mouse/viewport args) or `NaN` AABB/vertex reports a hit (`t_out = 0.0f` for AABB; `NaN` for triangle/sphere/plane), producing phantom hits in `RoxMesh::raycast` and `RoxLocation::raycast`.
- **Recommended Fix & Edge Cases**: Reject non-finite (`!std::isfinite(...)`) inputs and/or rewrite final acceptance checks using positive ordered comparisons (`!(x >= y)` instead of `x < y`) so any `NaN` immediately returns `false`. Check ALL `testIntersect*` overloads!

#### H-36 — `RoxMathExprParser::setFunction()` lacks `argsCount` bounds validation (heap OOB write) & drops `returnCount` on re-registration
- **Severity / PDF Domain**: High `[Math / C++ Safety]` (PDF p.22)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMathExprParser::setFunction`, `RoxStack::call`, `RoxStackValidator::call`
  - Repo File: `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` (lines 743–745, 751, 934–942)
- **Root Cause (PDF)**: `setFunction()` never checks `argsCount < 0` or `argsCount > 127` before narrowing to signed `char`. Negative (or `> 127` narrowed negative) `argsCount` bypasses `f.argsCount > m_buf.size()` (`:751`) and shifts `m_pos` past `m_buf` in `RoxStack::call` (`:743-745`), writing OOB on the heap. Re-registering an existing name (`:934-942`) omits updating `returnCount` and does not re-validate `m_stack`.
- **Impact / Trigger (PDF)**: Heap buffer overflow/underflow or wrong stack arity when registering invalid or updated custom functions.
- **Recommended Fix & Edge Cases**: Validate `argsCount >= 0 && argsCount <= 127` (and `returnCount >= 0 && returnCount <= 127` or valid range); on re-registration update `returnCount` too and re-validate `m_stack` (also guard `m_pos` in `RoxStack::call`).

#### H-37 — `RoxQuadtree` integer truncation and `int(delta) * 2` cause false misses in spatial queries
- **Severity / PDF Domain**: High `[Math / Picking]` (PDF p.22–23)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `Quadtree::quad::quad(const Aabb&)`, `getter_Aabb`, `GetterVector3`, `getter_quad::checkAabb`
  - Repo Files: `Engine/RoxCore/RoxMath/RoxQuadtree.h`, `Engine/RoxCore/RoxMath/RoxQuadtree.cpp` (lines 22–25, 260–264, 283, 302–303) — **SHARED WITH EXCLUDED M-23!**
- **Root Cause (PDF)**:
  - (a) `getter_Aabb` (`:302-303`) truncates `int(origin - delta)` toward zero and computes `int(delta) * 2` (truncating *before* doubling), so any query with `delta < 1.0f` gets `size = 0` and `[0.8, 4.6]` (`delta = 1.9`) searches only `[0, 2]`.
  - (b) `quad(Aabb)` (`:22-25`) uses `x = floorf(min)`, `size_x = ceilf(2 * delta)`, which can leave `x + size_x < max`.
  - (c) `GetterVector3` (`:283`) and `getter_quad::checkAabb` (`:260-264`) truncate via `(int)` instead of `floorf`, misrouting negative coordinates across split planes (e.g., `v.x = -1.5f` queries `-1` instead of `-2`, missing an object on `[-2.2, -1.4]`).
- **Impact / Trigger (PDF)**: `getObjects(Aabb)` and `getObjects(Vector3)` silently miss intersecting objects whenever fractional bounds or negative coordinates cross cell boundaries or `delta < 1`.
- **Recommended Fix & Edge Cases**:
  - Compute `min_i = (int)floorf(min_f)`, `max_i = (int)ceilf(max_f)`, `size_i = max_i - min_i` (ensuring `min_i + size_i >= max_f`, and handle degenerate zero-width boxes with `size >= 1` or proper inclusive overlap checks) in `quad(const Aabb&)` and `getter_Aabb`.
  - Use `(int)floorf(...)` in `GetterVector3` and `getter_quad::checkAabb`.
  - **Guard**: Do NOT touch `Quadtree::addObject()` subdivision/early-stop algorithm (excluded M-23)!

#### H-38 — Animated meshes with `aabb_bone_extends` never update group AABBs, breaking frustum culling
- **Severity / PDF Domain**: High `[Math / Culling]` (PDF p.23)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMeshInternal::updateAabbTransform`, `RoxMesh::drawGroup`
  - Repo File: `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` (lines 532–536, 749–765) — **SHARED WITH TRACK A (H-27)!**
- **Root Cause (PDF)**: When `aabb_bone_extends` is non-empty and animation/bone control is active (`:749-765`), `updateAabbTransform()` updates `m_aabb` only, skipping `m_groups[i].aabb`. `drawGroup()` (`:532-536`) then frustum-culls against the stale/default `(0,0,0)` group AABB whenever `has_aabb` is true. Additionally, `:752-763` scales `ext.radius` along world axes without rotating by `m_transform.getRot()`.
- **Impact / Trigger (PDF)**: Animated mesh groups vanish whenever the world origin (or stale static position) leaves the camera frustum.
- **Recommended Fix & Edge Cases**:
  - In `updateAabbTransform()`, when `aabb_bone_extends` is active, rotate the bone/radius extents by `m_transform.getRot()` (transforming local OBB/extents properly into world AABB) AND update each `m_groups[i].aabb` (e.g., from its bones or the updated `m_aabb`).

#### H-39 — `Vector2::angle()` and `Vector3::angle()` pass unclamped dot products to `acosf`, returning `NaN`
- **Severity / PDF Domain**: High `[Math]` (PDF p.23)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMath::Vector2::angle`, `RoxMath::Vector3::angle`
  - Repo File: `Engine/RoxCore/RoxMath/RoxVector.h`
- **Root Cause (PDF)**: `acos(dot(normalize(a), normalize(b)))` does not clamp the dot product to `[-1.0f, 1.0f]`.
- **Impact / Trigger (PDF)**: Float32 rounding yields `dot = 1.000000119f` for identical vectors such as `Vector3(3,4,5)` or `Vector2(2,3)`, returning `NaN` instead of `0.0f` (and likewise for antiparallel vectors).
- **Recommended Fix & Edge Cases**: Clamp `dot` to `[-1.0f, 1.0f]` before passing to `acosf`.

#### M-15 (Math File Only) — Signed `char` `<cctype>` and UTF-8 byte stripping (`*c <= ' '`) in `RoxMathExprParser.cpp`
- **Severity / PDF Domain**: Medium `[C++ Safety]` (PDF p.30)
- **Exact File(s) & Symbol(s)**:
  - Repo File: `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` (lines 215, 220, 227, 238, 266) — **Track B Exclusive Owner**
- **Root Cause (PDF)**: Passes signed `char` directly to `<cctype>` (`isdigit`, `isalpha`) without casting to `unsigned char`. Also `RoxMathExprParser.cpp:266` (`*c <= ' '`) silently strips UTF-8 bytes `>= 0x80` on signed-`char` platforms.
- **Impact / Trigger (PDF)**: UB / MSVC Debug CRT assertion on non-ASCII bytes; silent corruption/stripping of UTF-8 bytes `>= 0x80`.
- **Recommended Fix & Edge Cases**: Cast to `static_cast<unsigned char>(*name)` before `isdigit`/`isalpha`, and cast to `unsigned char` at `:266` (`static_cast<unsigned char>(*c) <= static_cast<unsigned char>(' ')` or `std::isspace(static_cast<unsigned char>(*c))`).

#### M-17 — `AngleRad::is_between()` and `AngleDeg::is_between()` have dead shortest-arc swap logic and fail on unnormalized inputs
- **Severity / PDF Domain**: Medium `[Math]` (PDF p.31)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `AngleRad::is_between`, `AngleDeg::is_between`
  - Repo File: `Engine/RoxCore/RoxMath/RoxAngle.h` (lines 83, 117)
- **Root Cause (PDF)**: `normalize()` maps to `[-π, π)` / `[-180, 180)`, making `if (diff >= Constants::pi)` (`:83`) / `if (diff >= 180.0f)` (`:117`) dead code. Inputs `angle`, `from`, and `to` are also never normalized prior to comparison.
- **Impact / Trigger (PDF)**: Shortest-arc swap never runs; wrap-around queries return false positives (e.g., `AngleDeg::is_between(-100, 350, 10)` evaluates `-100 <= 10` -> `true` for `-100° = 260°`).
- **Recommended Fix & Edge Cases**: Normalize `angle`, `from`, `to` first and rewrite shortest-arc/angular-interval logic cleanly so `AngleDeg::is_between(-100, 350, 10)` returns `false` and `AngleDeg::is_between(0, 350, 10)` returns `true`.

#### M-18 — `RoxBezier::get()` extrapolates discontinuously for `x` in `(-1/16, 0)` and triggers float-to-int UB on large/`NaN` `x`
- **Severity / PDF Domain**: Medium `[Math]` (PDF p.31)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMath::RoxBezier::get`
  - Repo File: `Engine/RoxCore/RoxMath/RoxBezier.cpp` (lines 48–49, etc.)
- **Root Cause (PDF)**: `const int idx = (int)(x * 16.0f);` truncates `-1 < x * 16 < 0` to `idx = 0`, bypassing `idx < 0` and extrapolating negatively (`x = -0.03f` gives `-0.48 * m_y[1]`), then jumps back to `0.0f` at `x = -1/16`. Large/`±Inf`/`NaN` `x` causes C++ UB on `(int)` cast (on x86-64, `+Inf` becomes `INT_MIN` -> returns `0.0f` instead of `1.0f`). Linear curves (`:48-49`) also skip `[0, 1]` clamping.
- **Impact / Trigger (PDF)**: Discontinuous/wrong easing outputs for slight negative `x`, `±Inf`, or linear vs non-linear curves outside `[0, 1]`.
- **Recommended Fix & Edge Cases**: At the top of `RoxBezier::get(float x)`, guard `std::isnan(x)` (return `0.0f` or `m_y[0]`), clamp `x <= 0.0f` -> return `0.0f` (endpoint) and `x >= 1.0f` -> return `1.0f` (endpoint) BEFORE both the linear branch (`:48-49`) and the `(int)(x * 16.0f)` cast!

#### M-19 — `Quaternion::applyWeight()` lacks antipodal `w < 0` flip and leaves output unnormalized (propagated into `RoxMesh`)
- **Severity / PDF Domain**: Medium `[Math]` (PDF p.31–32)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMath::Quaternion::applyWeight`, `RoxMeshInternal::updateSkeleton`
  - Repo Files: `Engine/RoxCore/RoxMath/RoxQuaternion.cpp`, `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` (line 944) — **`RoxMesh.cpp` SHARED WITH TRACK A (H-27)!**
- **Root Cause (PDF)**: Linearly blends toward `(0,0,0,+1)` without flipping `q` when `w < 0` and without normalizing; `updateSkeleton()` (`:944`) never normalizes afterward.
- **Impact / Trigger (PDF)**: `Quaternion(0,0,0,-1).applyWeight(0.5f)` collapses to `(0,0,0,0)`; `w < 0` bone rotations blend the long way (180°) and non-unit bone quaternions scale skinned meshes.
- **Recommended Fix & Edge Cases**: In `applyWeight()`, negate the quaternion (`-x, -y, -z, -w`) if `w < 0` before blending toward identity, then normalize the output. Also ensure `updateSkeleton()` (`:944`) normalizes blended quaternions.

#### M-20 — `RoxMeshInternal::animSetTime()` can infinite-loop for large `t` or `±Inf` on looping animations
- **Severity / PDF Domain**: Medium `[Math / Animation]` (PDF p.32)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMeshInternal::animSetTime`
  - Repo File: `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` (line 668+) — **SHARED WITH TRACK A (H-27)!**
- **Root Cause (PDF)**: Uses `while (a.time > anim_len_f) a.time -= anim_len_f;` (and symmetric `< 0.0f` loop) instead of `fmodf`.
- **Impact / Trigger (PDF)**: Whenever `|a.time| >= 2^24 * anim_len_f` (large `dt`, high playback speed, or `±Inf`), subtracting `anim_len_f` rounds back to `a.time` in float32, hanging the main thread indefinitely.
- **Recommended Fix & Edge Cases**: Guard `!std::isfinite(t)` and `anim_len_f <= 0.0f`; use `fmodf(t, anim_len_f)` and if `< 0.0f` add `anim_len_f` (checking `a.time >= anim_len_f` edge case when `t` is tiny negative epsilon).

#### M-21 — `RoxMathExprParser` accepts unclosed `(`, misapplies unary `-`/`/` to vectors, and lacks div/mod/sqrt guards
- **Severity / PDF Domain**: Medium `[Math]` (PDF p.32)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `infixToRpn`, `RoxMathExprParser::calculate`
  - Repo File: `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` (lines 198–202, 574–578, 604–606)
- **Root Cause (PDF)**: `infixToRpn` (`:198-202`) flushes unclosed `BRACE_LEFT` (`200`) into `m_ops` instead of returning `false`, and `calculate()` has no `default:` error handler, so `"(1 + 2"` and `"sin(1"` parse as valid. `OP_NEG` (`:604-606`) and `OP_DIV` (`:574-578`) modify only the top float without vector validation (`-vec3(1,2,3)` -> `(1,2,-3)`; `vec3(1,2,3)/2` -> `(1,2,1.5)`). `OP_DIV`, `FUNC_MOD`, and `FUNC_SQRT` omit zero/negative guards.
- **Impact / Trigger (PDF)**: Silent mis-evaluation of malformed or vector expressions and `Inf`/`NaN` injection into shader/particle math.
- **Recommended Fix & Edge Cases**:
  - In `infixToRpn()` (`:198-202`): if remaining stack contains `BRACE_LEFT`, return `false`.
  - In `calculate()`: add `default:` error/failure path.
  - Fix unary `-` (`OP_NEG`) and `/` (`OP_DIV`) for vectors (either support vector negation/division properly via validator/opcodes or validate/dispatch properly so `-vec3(1,2,3)` -> `(-1,-2,-3)` and `vec3(1,2,3)/2` -> `(0.5,1,1.5)`).
  - Guard `OP_DIV` divisor `== 0.0f`, `FUNC_MOD` divisor `== 0.0f`, and `FUNC_SQRT` argument `< 0.0f` (return `0.0f` / safe fallback without `NaN`/`Inf`).

#### M-22 — `Matrix4::get_rot()` and `Quaternion(const Matrix4&)` corrupt rotations on scaled matrices
- **Severity / PDF Domain**: Medium `[Math]` (PDF p.32)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMath::Matrix4::get_rot`, `Quaternion::Quaternion(const Matrix4&)`
  - Repo Files: `Engine/RoxCore/RoxMath/RoxMatrix.cpp` (**SHARED WITH EXCLUDED H-32!**), `Engine/RoxCore/RoxMath/RoxQuaternion.cpp`
- **Root Cause (PDF)**: Extracts quaternion directly from the upper 3x3 entries without factoring out scale or normalizing the resulting quaternion.
- **Impact / Trigger (PDF)**: Any non-unit scale produces a non-unit or corrupted quaternion (zero scale yields `(0, 0, 0.5, 0)` instead of identity), breaking unit-quaternion assumptions in `rotate()`/`invert()`.
- **Recommended Fix & Edge Cases**:
  - Extract upper 3x3 basis vector lengths (matching RoxMatrix's row/column storage convention!), return identity quaternion if any axis length is `<= eps` (zero scale), divide out scales, construct quaternion from the orthonormalized 3x3, and normalize the resulting quaternion.
  - **Guard**: Do NOT touch `Matrix4::invert()` in `RoxMatrix.cpp` (excluded H-32)!

#### M-24 — `RoxMesh` AABB presence checks accept inverted negative-delta AABBs
- **Severity / PDF Domain**: Medium `[Math / Picking]` (PDF p.33)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMeshInternal::initFromShared`, `RoxMesh::raycast`
  - Repo File: `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` (compare with `loadRmsMeshSection` at `:139, 171`) — **SHARED WITH TRACK A (H-27)!**
- **Root Cause (PDF)**: Checks `delta.lengthSq() > 1.0e-6f` without verifying `delta.x >= 0 && delta.y >= 0 && delta.z >= 0` (unlike `loadRmsMeshSection` at `:139, 171`).
- **Impact / Trigger (PDF)**: `RoxMesh::create()` with an inverted/empty AABB (`min > max`) sets `m_has_aabb = true`, causing permanent frustum culling and failed raycasts.
- **Recommended Fix & Edge Cases**: Add `delta.x >= 0.0f && delta.y >= 0.0f && delta.z >= 0.0f` alongside `delta.lengthSq() > 1.0e-6f` in `initFromShared()` and `raycast()`.

#### M-25 — `RoxCamera::getFrustum()` cache is not invalidated when `RoxRender::RoxTransform::setOrientationMatrix()` changes
- **Severity / PDF Domain**: Medium `[Math / Camera]` (PDF p.33)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxCamera::getFrustum`, `RoxRender::RoxTransform::setOrientationMatrix`
  - Repo Files: `Engine/RoxGraphics/RoxRender/RoxTransform.h`, `Engine/RoxGraphics/RoxRender/RoxTransform.cpp`, `Engine/RoxGraphics/RoxScene/RoxCamera.h`, `Engine/RoxGraphics/RoxScene/RoxCamera.cpp`
- **Root Cause (PDF)**: `m_frustum` incorporates the global orientation matrix, but changing that global orientation matrix never sets `m_recalc_frustum = true`.
- **Impact / Trigger (PDF)**: Frustum culling uses a stale orientation until the camera's own transform or projection changes.
- **Recommended Fix & Edge Cases**: Add a monotonic revision counter (e.g., `uint64_t` / `std::atomic<uint64_t>` incremented in `RoxRender::RoxTransform::setOrientationMatrix()`), expose a getter (internal/non-breaking), and compare against a cached revision in `RoxCamera::getFrustum()` to trigger recalculation when changed.
- **Guard**: Do NOT touch `RoxScene::RoxTransform` (`active_transform`, excluded H-26) or `RoxCamera::screenToRay()` / `Matrix4::invert()` (excluded H-32)!

#### L-06 — Strict-aliasing pointer casts in `RoxMathExprParser`
- **Severity / PDF Domain**: Low `[C++ Safety]` (PDF p.37)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxStack::getN<T>()`, `READ_CONST`
  - Repo File: `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp`
- **Root Cause (PDF)**: `RoxStack::getN<T>()` and `READ_CONST` reinterpret `float*`/`int*` across unrelated types instead of using `std::memcpy`.
- **Recommended Fix & Edge Cases**: Replace pointer-cast type punning with `std::memcpy` (and `static_assert` size checks where appropriate).

#### L-11 — `Matrix4::ortho()` rejects valid small frustum extents (`< 0.01f`) & `Quaternion(axis, angle)` / `normalize()` / `invert()` edge cases
- **Severity / PDF Domain**: Low `[Math]` (PDF p.38)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `Matrix4::ortho`, `Quaternion(axis, angle)`, `Quaternion::normalize`, `Quaternion::invert`
  - Repo Files: `Engine/RoxCore/RoxMath/RoxMatrix.cpp` (**SHARED WITH EXCLUDED H-32!**), `Engine/RoxCore/RoxMath/RoxQuaternion.cpp` / `RoxQuaternion.h`
- **Root Cause (PDF)**: `Matrix4::ortho()` uses `eps = 0.01f` and collapses zoomed-in ortho boxes (e.g., `[-0.004, 0.004]`) to identity. `Quaternion(axis, angle)` does not normalize `axis`; `normalize()` leaves near-zero quaternions (`len <= 1e-5`) degenerate instead of returning identity; `invert()` only conjugates (`v = -v`).
- **Recommended Fix & Edge Cases**:
  - Lower `Matrix4::ortho()` epsilon from `0.01f` to a reasonable float epsilon (e.g., `1e-6f` / `FLT_EPSILON`) so `[-0.004, 0.004]` works.
  - Normalize `axis` in `Quaternion(axis, angle)` (returning identity if axis is zero/degenerate).
  - Return identity `(0, 0, 0, 1)` on degenerate `normalize()` (`len <= 1e-5f`).
  - Handle non-unit `invert()` by dividing conjugate by `lengthSq()` (returning identity if `lengthSq <= eps`).
  - **Guard**: Do NOT touch `Matrix4::invert()` (excluded H-32)!

#### L-12 — `RoxFrustum::testIntersect(const Vector3&)` diverges on degenerate planes & `RoxCamera::setRot(zero)` snaps to `+X`
- **Severity / PDF Domain**: Low `[Math]` (PDF p.38)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxFrustum::testIntersect(const Vector3&)`, `RoxCamera::setRot(Vector3)`
  - Repo Files: `Engine/RoxCore/RoxMath/RoxFrustum.cpp` (or `.h`), `Engine/RoxGraphics/RoxScene/RoxCamera.cpp`
- **Root Cause (PDF)**: `RoxFrustum::testIntersect(Vector3)` evaluates `p.n.dot(p.n * p.d + v)` (`= |p.n|^2 * p.d + p.n·v`) instead of `p.n.dot(v) + p.d`, nullifying `p.d` when `|p.n| <= 1e-4`. `RoxCamera::setRot(Vector3)` calls `Vector3::normalize(dir)`, which fabricates `(1, 0, 0)` on zero direction instead of preserving orientation.
- **Recommended Fix & Edge Cases**:
  - Change `p.n.dot(p.n * p.d + v)` to `p.n.dot(v) + p.d` in `RoxFrustum::testIntersect(const Vector3&)`.
  - In `RoxCamera::setRot(const Vector3& dir)`, if `dir.lengthSq() <= eps`, return early preserving current orientation instead of calling `normalize(dir)`.

---

### MILESTONE 3 — TRACK C: OpenGL State & Windows Adapter (19 Findings)

#### C-03 — Heap buffer overflow on `COLOR_R32F` / `DEPTH16` / `DEPTH24` / cubemap / unaligned texture readback
- **Severity / PDF Domain**: Critical `[C++ Safety / OpenGL]` (PDF p.3)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxTexture::getData`, `RoxRenderOpengl::getTextureData`
  - Repo Files: `Engine/RoxGraphics/RoxRender/RoxTexture.cpp` (lines 269, 275, 279, 280), `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` (lines 991, 1011–1015, 1019, 1014, 1020) — **`RoxRenderOpengl.cpp` SHARED WITH EXCLUDED H-06, H-07, H-08, L-09!**
- **Root Cause (PDF)**: `RoxTexture::getData` evaluates `w * h` in 32-bit `unsigned int` (line 269), omits `size *= sizeof(float)` on `COLOR_R32F` (line 275), has stray `break;` statements making `size *= 2` (`DEPTH16`, line 279) and `size *= 3` (`DEPTH24`, line 280) unreachable, and never multiplies by `6` for cubemaps. In `RoxRenderOpengl::getTextureData`, cubemap face stride uses `(w - x) * (h - y)` instead of `w * h` (line 991, unsigned underflow/wrong offset when `x`/`y > 0`), all 6 faces are read into `data` (lines 1011–1015), depth textures are attached to `GL_COLOR_ATTACHMENT0` instead of `GL_DEPTH_ATTACHMENT` (line 1019), and `GL_PACK_ALIGNMENT` is never set to `1` for non-4-byte-aligned rows (`COLOR_RGB` / `GREYSCALE`) before `glReadPixels` (lines 1014, 1020).
- **Impact / Trigger (PDF)**: Calling `RoxTexture::getData()` on `COLOR_R32F`, `DEPTH16`, `DEPTH24`, cubemaps, or non-4-byte-aligned `RGB`/`GREYSCALE` textures writes 2x–6x past the heap buffer; depth readback fails with an incomplete FBO.
- **Recommended Fix & Edge Cases**:
  - Compute buffer size in `size_t` with overflow protection; handle `COLOR_R32F` (`sizeof(float)`), remove stray `break;` so `DEPTH16` (`*= 2`) and `DEPTH24` (`*= 3` or match GL readback format bytes-per-pixel!) execute, multiply by `6` for cubemaps.
  - In `RoxRenderOpengl::getTextureData`: fix cubemap face stride to `size_t(w) * size_t(h) * bpp` (matching the read rectangle `w * h`, not `(w - x) * (h - y)`), attach depth textures to `GL_DEPTH_ATTACHMENT` (and set `glReadBuffer(GL_NONE)` if required for depth-only FBO), set `glPixelStorei(GL_PACK_ALIGNMENT, 1)` when row byte width is not 4-byte aligned and restore `GL_PACK_ALIGNMENT` to `4` afterward.

#### C-04 — Uninitialized `ShaderObj::uniform::cache_idx` heap corruption & `GL_INVALID_OPERATION` on `float`/`vec2` uniforms
- **Severity / PDF Domain**: Critical `[C++ Safety / OpenGL]` (PDF p.3)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `ShaderObj::uniform`, `RoxRenderOpengl::createShader`, `setProgramBinaryShader`, `setUniform`, `RoxShader::setUniform*`, `RoxRenderObjects::get`
  - Repo Files:
    - `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` (lines 81, 251, 351–352, 390–393, 406, 408, 1548–1549)
    - `Engine/RoxGraphics/RoxRender/RoxShader.cpp` (line 111 & other `setUniform*` overloads)
    - `Engine/RoxGraphics/RoxRender/RoxRenderObjects.h` (`get`, `remove`)
- **Root Cause (PDF)**: `ShaderObj::uniform` leaves `handler` and `cache_idx` uninitialized (`RoxRenderOpengl.cpp:81, 251`), and `createShader` / `setProgramBinaryShader` skip setting `cache_idx` for sampler uniforms (`:351-352, 1548-1549`). Yet `setUniform` reads/writes `s.uniform_cache[s.uniforms[idx].cache_idx]` (`:390-393`) before checking `type`. Furthermore, `RoxShader::setUniform` always passes `count = 4` (`RoxShader.cpp:111`), causing `glUniform2fv(handler, 2, buf)` (`:406`) and `glUniform1fv(handler, 4, buf)` (`:408`) to pass `count > 1` for non-array `vec2`/`float` uniforms. Additionally, `RoxShader::setUniform*` passes `m_shdr` instead of `m_buf` (currently aliasing in `RoxRenderOpengl` where `createUniformBuffer` returns `shader`, but violating the `IRoxRenderAPI` contract), and `RoxRenderObjects::get`/`remove` perform no bounds checks.
- **Impact / Trigger (PDF)**: Calling `setUniform` on a sampler uniform index corrupts arbitrary heap memory; calling `RoxShader::setUniform` on any scalar `float` or `vec2` uniform fails with `GL_INVALID_OPERATION` and leaves the uniform unchanged.
- **Recommended Fix & Edge Cases**:
  - Default-initialize `ShaderObj::uniform::handler = -1` and `cache_idx = -1`.
  - In `RoxRenderOpengl::setUniform`: validate `shader` & `idx` bounds, reject sampler uniforms (or `cache_idx < 0` / `cache_idx + count > uniform_cache.size()`) BEFORE indexing `s.uniform_cache`.
  - In `RoxShader::setUniform*`: pass `m_buf` (not `m_shdr`), and pass accurate element counts (e.g., `1` for scalar `float`, `2` for `vec2` -> wait: check how `RoxRenderOpengl::setUniform` interprets `count`! Look closely at the PDF: `RoxShader.cpp:111` passes `count = 4`, causing `glUniform2fv(handler, 2, buf)` (`count / 2`) and `glUniform1fv(handler, 4, buf)` (`count / 1`)! So verify the `setUniform` float-count vs element-count convention carefully across all `setUniform` overloads (`setUniform(i, f0)`, `setUniform(i, f0, f1)`, `setUniform(i, v2)`, `setUniform(i, v3)`, `setUniform(i, v4)`, `setUniform(i, mat4)`, arrays) so `glUniform1fv` gets `1` and `glUniform2fv` gets `1`!).
  - Add bounds checks in `RoxRenderObjects::get()` and `remove()` (`idx < 0 || idx >= (int)m_objects.size()`).
  - **Guard**: Do NOT alter `RoxRenderObjects::add()` slot reuse semantics beyond bounds safety (excluded L-09).

#### C-05 — `RoxRenderOpengl::resolveTarget()` corrupts shadowed texture state with raw GL texture ID
- **Severity / PDF Domain**: Critical `[OpenGL]` (PDF p.4)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxRenderOpengl::resolveTarget`
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` (lines 774, 1036, 1245)
- **Root Cause (PDF)**: Line 1245 writes `applied_state.textures[0] = tex.tex_id` (raw OpenGL object handle) instead of `a.tex_idx` (pool index in `textures`).
- **Impact / Trigger (PDF)**: The next `set_texture(-1, 0)` executes `textures.get(prev_tex).gl_type` (line 774) using a raw GL handle, causing OOB `std::vector` access/crash whenever `tex_id >= textures.m_objects.size()`; also breaks cache comparisons in `applyState` and `removeTexture` (line 1036).
- **Recommended Fix & Edge Cases**: Change line 1245 from `tex.tex_id` to `a.tex_idx`.
- **Guard**: Do NOT change `multisample_depth` resolution in `resolveTarget()` (excluded H-07)!

#### C-21 — Windows `WM_CLOSE` calls `finish()` on wrong singleton, leaking WGL context and spinning on destroyed `HWND`
- **Severity / PDF Domain**: Critical `[OpenGL / C++ Safety]` (PDF p.9)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxWindowsAdapter::wnd_proc`, `createPlatformAdapter`
  - Repo File: `Engine/RoxCore/RoxApp/RoxWindowsAdapter.cpp` (lines 413, 492, 697) & `RoxPlatformFactory.cpp` — **SHARED WITH EXCLUDED H-02, H-44!**
- **Root Cause (PDF)**: `createPlatformAdapter()` allocates `new RoxWindowsAdapter()` instead of returning `getInstance()`. On `WM_CLOSE`, `wnd_proc` calls `getInstance().finish(*pThis->m_app)` where `getInstance().m_hWnd == nullptr`, so `finish()` returns immediately (`:492`) without invoking `onFree()`, calling `wglDeleteContext`, or clearing `pThis->m_hWnd`, and falls through to `DefWindowProc` (`:697`) with no `WM_DESTROY`/`PostQuitMessage`.
- **Impact / Trigger (PDF)**: Closing the window on Windows skips `onFree()`, leaks `m_hglrc`/`m_hdc`, and leaves `while (m_hWnd)` (`:413`) spinning forever on `onFrame()` and `SwapBuffers()` against a destroyed window.
- **Recommended Fix & Edge Cases**:
  - In `WM_CLOSE`, invoke `pThis->finish(*pThis->m_app)` on `pThis` (after checking `pThis && pThis->m_app`), handle `WM_DESTROY` with `PostQuitMessage(0)` and clear `pThis->m_hWnd = nullptr`, returning `0` cleanly instead of falling through to `DefWindowProc` after tearing down.
  - **Guard**: Do NOT touch `RoxApp`'s ownership of `platform_adapter` (excluded H-21), do NOT change post-context static destructor architecture (excluded H-02), and do NOT remove `RoxRender/...` include (excluded H-44).

#### H-01 — Shader/program GL leaks on compile/binary-load failure, unchecked GL 4.1 extension pointers, and broken binary shader wrapper
- **Severity / PDF Domain**: High `[OpenGL / C++ Safety]` (PDF p.10)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `compileShader`, `createShader`, `setProgramBinaryShader`, `getProgramBinaryShader`, `RoxShader::setProgramBinaryShader`
  - Repo Files: `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` (lines 176, 198, 1405, 1414, 1422, 1424–1439, 1438, 1456, 1417, 1565, 1571, 1581, 1589, 1601, 1606–1608, 1616), `Engine/RoxGraphics/RoxRender/RoxShader.cpp` (lines 199–206)
- **Root Cause (PDF)**:
  1. `compileShader` leaks the `glCreateShader` handle on compile error (`:176`).
  2. `setProgramBinaryShader` leaks the `shaders` pool slot at `:1405` and both the `glCreateProgram()` handle and pool slot at `:1414, 1438, 1456`, calls `glValidateProgram` before checking `GL_LINK_STATUS` and before samplers/VAO are configured (`:1424-1439`), and casts `char*` to `GLenum*` (`:1417, 1616`, strict aliasing UB).
  3. `RoxRender::RoxShader::setProgramBinaryShader` (`RoxShader.cpp:199-206`) never creates `m_buf` or populates `m_uniforms`, breaking `findUniform`/`getSamplerLayer`/`setUniform`.
  4. `glProgramParameteri` (`:198`), `glProgramBinary` (`:1422`), and `glGetProgramBinary` (`:1601`) are `GL_ARB_get_program_binary` extension pointers in the repo's GL 3.3 Core GLAD loader (`glad.c:5010-5014`), called without null checks.
  5. `getProgramBinaryShader` checks `idx >= shaders.getCount()` (active count instead of capacity, `:1565`), leaves `linked`/`binary_length` uninitialized (`:1581, 1589`), checks `!cmp_shdr.getData()` *after* passing it to `glGetProgramBinary` (`:1606-1608`), and leaves the shader bound via `setShader(idx)` (`:1571`).
- **Impact / Trigger (PDF)**: GL shader/program/pool leaks on errors; null-pointer crash on GL 3.3 drivers lacking `GL_ARB_get_program_binary`; empty uniform tables on binary-loaded shaders.
- **Recommended Fix & Edge Cases**: Fix all 5 bullets cleanly: `glDeleteShader` on compile error; free program + pool slot on all error exits in `setProgramBinaryShader`; check `GL_LINK_STATUS` before (or instead of premature) `glValidateProgram`; `std::memcpy` for `GLenum` format serialization; null-check `glProgramParameteri`, `glProgramBinary`, `glGetProgramBinary` before calling; populate `m_buf` and `m_uniforms` in `RoxShader::setProgramBinaryShader()`; check pool capacity/validity, initialize `linked = 0`/`binary_length = 0`, verify `cmp_shdr.getData()` BEFORE `glGetProgramBinary`, and avoid leaving stale shader bound in `getProgramBinaryShader()`.

#### H-04 — `setVertexLayout()` deletes bound VAO without clearing `applied_state.vertex_buffer`
- **Severity / PDF Domain**: High `[OpenGL]` (PDF p.11–12)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxRenderOpengl::setVertexLayout`, `draw_`
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` (line 1746)
- **Root Cause (PDF)**: `setVertexLayout` calls `glDeleteVertexArrays(1, &v.vertex_array_object); v.vertex_array_object = 0;` (causing GL to unbind the deleted VAO back to `0`) while leaving `applied_state.vertex_buffer == idx`.
- **Impact / Trigger (PDF)**: Changing the layout of the most recently drawn VBO causes the next `draw()` to skip VAO recreation/binding (`s.vertex_buffer != applied_state.vertex_buffer` is false at `:1746`) and draw with VAO `0` (`GL_INVALID_OPERATION` in GL 3.3 Core).
- **Recommended Fix & Edge Cases**: If `applied_state.vertex_buffer == idx`, set `applied_state.vertex_buffer = -1;` when deleting the VAO in `setVertexLayout()`.

#### H-05 — Windows WGL context creation: unchecked WGL proc pointers, MSAA downgrades to legacy context, handle leaks, uninitialized ctor members
- **Severity / PDF Domain**: High `[OpenGL / C++ Safety]` (PDF p.12)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxWindowsAdapter::RoxWindowsAdapter`, `startWindowed`
  - Repo Files: `Engine/RoxCore/RoxApp/RoxWindowsAdapter.h`, `Engine/RoxCore/RoxApp/RoxWindowsAdapter.cpp` (lines 180, 184, 192, 212, 222, 233, 240, 243, 323, 357, 362, 365, 367, 388)
- **Root Cause (PDF)**: Constructor leaves `m_hglrc`, `m_tempRC`, `m_instance`, and `m_app` uninitialized and the class has no destructor. `wglCreateContextAttribsARB` (`:212`), `_wglGetExtensionsStringEXT` and its return in `strstr` (`:233`), `wglSwapIntervalEXT` (`:240`), and `wglGetSwapIntervalEXT` (`:243`) are called without null checks; `m_hglrc` (`:212`) and recreated `m_hWnd` (`:323`) are unchecked; `gladLoadGL()` failure (`:222`) does not abort. When `antialiasing > 0`, the GL 3.3 Core context is destroyed and replaced with legacy `wglCreateContext(m_hdc)` (`:365`), losing Core Profile and VSync. Early error returns (`:180, 184, 192, 357, 362, 367, 388`) leak `m_hWnd`/`m_hdc`/`m_hglrc`/window class.
- **Impact / Trigger (PDF)**: Crash on missing WGL extensions; MSAA silently downgrades GL context and disables VSync; init failures leak OS/GL handles.
- **Recommended Fix & Edge Cases**:
  - Initialize all members in `RoxWindowsAdapter::RoxWindowsAdapter()` and add `~RoxWindowsAdapter()` releasing any remaining handles if not already released.
  - Null-check every WGL proc pointer, extension string return before `strstr`, `m_hglrc`, and recreated `m_hWnd`.
  - Abort (clean up and return failure) if `gladLoadGL()` returns 0.
  - When `antialiasing > 0`, create the MSAA context using `wglCreateContextAttribsARB` with the same GL 3.3 Core Profile attributes (falling back safely only if unavailable) and re-apply `wglSwapIntervalEXT` VSync!
  - Release `m_hglrc`, `m_hdc`, `m_hWnd`, and unregister window class on every early error path (`:180, 184, 192, 357, 362, 367, 388`).

#### H-09 — `RoxTexture::buildTexture()` fallback conversion bugs & `updateRegion()` broken `&&` guard / shift UB / ignored `mip`
- **Severity / PDF Domain**: High `[OpenGL / C++ Safety]` (PDF p.13–14)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxTexture::buildTexture`, `RoxTexture::updateRegion`
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxTexture.cpp` (lines 116, 123, 132, 158, 198, 201, 205, 211)
- **Root Cause (PDF)**:
  - (a) Fallback format conversion in `buildTexture` sums `width * height * 4` instead of `w * h * 4` per mip (`:116`) -> reads past end of source mipmap buffer when `mip_count > 1`; line 132 tests `format == COLOR_BGRA` inside `else if (format == COLOR_RGBA || format == COLOR_RGB)` (dead branch -> uploads uninitialized `tmp_buf` for `COLOR_RGBA`); line 123 mutates caller's `data_a[i]` to point into `tmp_buf` freed at `:158` (dangling pointers).
  - (b) `updateRegion` checks `if (m_tex < 0 && m_is_cubemap)` (`:198`, `&&` instead of `||`), allowing `m_tex == -1` on 2D textures (reads uninitialized `m_format` and indexes `textures.get(-1)` OOB when `w == h == 0`) and allowing cubemaps to hit `glTexSubImage2D(GL_TEXTURE_CUBE_MAP, ...)` (`GL_INVALID_ENUM`). Also `m_width >> mip` (`:201`) is shift UB for `mip >= 32`, `x + width > mip_width` (`:205`) can wrap, and line 211 hardcodes `-1` instead of forwarding `mip`.
- **Impact / Trigger (PDF)**: Heap OOB read/uninitialized upload/dangling pointers on fallback texture build; OOB handle crash or `GL_INVALID_ENUM` in `updateRegion`; inability to update a specific mip level.
- **Recommended Fix & Edge Cases**:
  - In `buildTexture`: accumulate per-mip dimensions `std::max(1u, width >> m) * std::max(1u, height >> m) * 4` (in `size_t`); fix the `COLOR_RGBA` / `COLOR_BGRA` / `COLOR_RGB` conversion branches; use a local pointer array `const void* upload_data[6]` instead of mutating caller's `data_a[i]`.
  - In `updateRegion`: change `&&` to `||` at `:198`; guard `mip < 0 || mip >= 32` (and `mip >= m_mip_count` if tracked); guard `x > mip_width || width > mip_width - x` (and symmetrically for `y`, `height`); pass `mip` instead of `-1` at `:211`.

#### H-10 — `RoxMaterial::missingTexture()` uploads stack pointers as 2D texture instead of cubemap + `RoxMaterial` OOB pass indexing
- **Severity / PDF Domain**: High `[OpenGL / C++ Safety]` (PDF p.14)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `missingTexture`, `RoxMaterial::getPassName`, `RoxMaterialInternal::removePass`, `Pass::updateMaps`
  - Repo Files: `Engine/RoxGraphics/RoxScene/RoxMaterial.h` (line 160), `Engine/RoxGraphics/RoxScene/RoxMaterial.cpp` (lines 113, 117, 289, 338, 454, 532–540) — **SHARED WITH EXCLUDED H-02!**
- **Root Cause (PDF)**: (a) `missingTexture` (`:113, 117`) calls `buildTexture(cube_red_data, 1, 1, ...)` / `buildTexture(cube_white_data, 1, 1, ...)` instead of `buildCubemap(...)`; `const void*[6]` decays to `const void*`, uploading stack pointer bytes as a 1x1 `GL_TEXTURE_2D` to a `samplerCube` slot. (b) `getPassName(int idx)` (`RoxMaterial.h:160`) indexes `m_passes[idx]` with no bounds check. (c) `removePass` (`:532-540`) does not reset/adjust `m_last_set_pass_idx`, so `unset()` (`:338`) indexes `m_passes[m_last_set_pass_idx]` OOB. (d) `Pass::updateMaps` (`:454`) initializes `m_uniforms_idxs_map` to `0` instead of `-1` (latent OOB read at `:289` if `updateMaps` runs without `updatePassesMaps` or after shader mutation without `m_shader_changed`).
- **Impact / Trigger (PDF)**: Stack pointer bytes leaked to GPU & broken cubemap fallback; heap OOB reads on invalid pass index or `removePass()` while bound.
- **Recommended Fix & Edge Cases**:
  - Call `buildCubemap(cube_red_data, ...)` / `buildCubemap(cube_white_data, ...)` in `missingTexture(true)`.
  - Bounds-check `idx >= 0 && idx < (int)m_internal.m_passes.size()` in `getPassName(int idx)` (return `""` if OOB).
  - In `removePass()`: if removed index `== m_last_set_pass_idx`, reset `m_last_set_pass_idx = -1`; if removed index `< m_last_set_pass_idx`, decrement `m_last_set_pass_idx`.
  - Initialize `m_uniforms_idxs_map` to `-1` at `:454` AND guard `param_idx >= 0 && param_idx < (int)m_params.size()` at `:289`!
  - **Guard**: Do NOT change the function-local `static RoxTexture` lifetime design in `missingTexture()` or `global_textures_replace` teardown (excluded H-02)!

#### M-01 — VAO caches stale IBO GL handle (`active_vao_ibuf`) across IBO deletion/reuse; `applied_state.index_buffer` is dead
- **Severity / PDF Domain**: Medium `[OpenGL]` (PDF p.26)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxRenderOpengl::removeIndexBuffer`, `draw_`
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` (line 1818, `removeIndexBuffer`)
- **Root Cause (PDF)**: `applied_state.index_buffer` is never assigned an active index (only ever reset to `-1`), so the unbind check in `removeIndexBuffer` never triggers. Deleting an IBO lets the GL driver reuse its `GLuint` name while `VertexBuffer::active_vao_ibuf` retains the old ID, causing `if (i.id != v.active_vao_ibuf)` (`:1818`) to skip `glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, i.id)`.
- **Impact / Trigger (PDF)**: Reusing a deleted IBO's GL name draws with EBO `0` (`GL_INVALID_OPERATION` / crash).
- **Recommended Fix & Edge Cases**: Track `applied_state.index_buffer` when binding IBOs, and in `removeIndexBuffer(idx)` iterate existing VBOs and reset any `v.active_vao_ibuf == deleted_gl_id` to `0` (and clear `applied_state.index_buffer = -1` if it matched `idx`).

#### M-02 — `GL_UNPACK_ALIGNMENT` missing in `updateTexture()` and incomplete for multi-mip uploads in `create_texture_()`
- **Severity / PDF Domain**: Medium `[OpenGL]` (PDF p.26)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxRenderOpengl::create_texture_`, `updateTexture`
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` (lines 795, 918)
- **Root Cause (PDF)**: `create_texture_` checks 4-byte alignment only on base `width` (`:795`), leaving `GL_UNPACK_ALIGNMENT = 4` for smaller mips (e.g., 2x2 / 1x1 `RGB` or `GREYSCALE` mips under a 64x64 base). `updateTexture` never sets `GL_UNPACK_ALIGNMENT = 1` before `glTexSubImage2D` (`:918`).
- **Impact / Trigger (PDF)**: Corrupted pixels and out-of-bounds buffer reads on multi-mip `RGB`/`GREYSCALE` textures or unaligned `updateRegion` uploads.
- **Recommended Fix & Edge Cases**: Check row stride `(mip_w * bpp) % 4 != 0` per mip level in `create_texture_()` and on `width * bpp` in `updateTexture()`, setting `GL_UNPACK_ALIGNMENT = 1` when unaligned and restoring `4` afterward.

#### M-03 — Shadowed GL state desync in `apply_viewport_state`, `clear`, `rglBindTexture`, and `getTextureData`
- **Severity / PDF Domain**: Medium `[OpenGL]` (PDF p.26–27)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `apply_viewport_state`, `clear`, `rglBindTexture`, `getTextureData`
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` (lines 1023, 1322, 1356, 1366, 1902–1907)
- **Root Cause (PDF)**: `apply_viewport_state` omits `|| ignore_cache_vp` on `glScissor` (`:1322`); `clear()` omits `|| ignore_cache` on `glColorMask`/`glDepthMask` (`:1356, 1366`); `rglBindTexture` sets `applied_state.textures[layer] = -1` before binding the external GL texture so subsequent `applyState` with `-1` never unbinds it (`:1902-1907`); `getTextureData` binds `default_fbo_idx` (`-1`) if called before first `createTarget`/`apply_viewport_state` (`:1023`).
- **Impact / Trigger (PDF)**: Stale scissor rects, skipped clears, leaked external texture bindings, or `GL_INVALID_OPERATION` on early `getTextureData()`.
- **Recommended Fix & Edge Cases**:
  - Add `|| ignore_cache_vp` at `:1322` (`glScissor`).
  - Add `|| ignore_cache` at `:1356` (`glColorMask`) and `:1366` (`glDepthMask`).
  - In `rglBindTexture`, use a distinct sentinel (e.g., `-2`) for external texture bindings so `applyState` with `-1` knows to unbind it (while guarding `textures.get()` against `< 0`).
  - Ensure `default_fbo_idx` is queried/initialized (if `< 0`) before rebinding it at the end of `getTextureData()` (`:1023`).
  - **Guard**: Do NOT touch `was_fbo_without_color` in `apply_viewport_state` (excluded H-06)!

#### M-04 — Inverted mipmap minification filter logic and unchecked anisotropic filtering extension
- **Severity / PDF Domain**: Medium `[OpenGL]` (PDF p.27)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `gl_setup_filtration`, `setTextureFilter`
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp`
- **Root Cause (PDF)**: `gl_setup_filtration` maps `FILTER_LINEAR` to `GL_NEAREST_MIPMAP_*` and `FILTER_NEAREST` to `GL_LINEAR_MIPMAP_*` (swapped). `setTextureFilter` queries/sets `GL_TEXTURE_MAX_ANISOTROPY_EXT` without checking extension availability.
- **Impact / Trigger (PDF)**: Inverted minification filtering on all mipmapped textures; `GL_INVALID_ENUM` on drivers without `GL_EXT_texture_filter_anisotropic`.
- **Recommended Fix & Edge Cases**: Swap `FILTER_LINEAR` -> `GL_LINEAR_MIPMAP_*` and `FILTER_NEAREST` -> `GL_NEAREST_MIPMAP_*`; check `GLAD_GL_EXT_texture_filter_anisotropic` (or GL extension query) before calling `glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, ...)` / `glTexParameterf(..., GL_TEXTURE_MAX_ANISOTROPY_EXT, ...)`.

#### M-05 — `RoxMaterialInternal::unset()` leaks render states and fallback/replaced texture bindings
- **Severity / PDF Domain**: Medium `[OpenGL]` (PDF p.27)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxMaterialInternal::set`, `unset`
  - Repo File: `Engine/RoxGraphics/RoxScene/RoxMaterial.cpp`
- **Root Cause (PDF)**: `set()` applies full `RoxRender::State`, but `unset()` resets only `blend`, `zwrite`, and `color_write` — never restoring `depth_test`, `depth_comparison`, `cull_face`, or `cull_order`. It also fails to unbind slots bound to `missingTexture` (invalid proxy / `m_shared` returns early in `RoxTextureInternal::unset`) or `global_textures_replace`.
- **Impact / Trigger (PDF)**: Materials disabling `depth_test` or enabling `cull_face` corrupt subsequent non-material draws (`RoxDebugDraw`, `RoxScreenQuad`, raw `RoxVBO`); fallback/replaced textures remain bound.
- **Recommended Fix & Edge Cases**: In `unset()`, restore `depth_test`, `depth_comparison`, `cull_face`, `cull_order` to default render state, and explicitly unbind (`setTexture(-1, slot)`) any slots that were bound to `missingTexture` or `global_textures_replace`.

#### M-07 — Transform feedback bugs & `RoxVBO` count/overflow defects
- **Severity / PDF Domain**: Medium `[OpenGL / C++ Safety]` (PDF p.28)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxRenderOpengl::transformFeedback`, `removeVertexBuffer`, `RoxVBO::draw`, `transformFeedback`, `getVertexData`, `getIndexData`
  - Repo Files: `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` (lines 420, 567–569, 1875+), `Engine/RoxGraphics/RoxRender/RoxVBO.h` (lines 147–150), `Engine/RoxGraphics/RoxRender/RoxVBO.cpp` (lines 57, 98–101, 218, 236)
- **Root Cause (PDF)**: `active_transform_feedback` defaults to `0` (valid first VBO index) instead of `-1`, so `removeVertexBuffer(0)` unbinds TF buffer `0`; `transformFeedback` never unbinds `GL_TRANSFORM_FEEDBACK_BUFFER`, leaves `GL_RASTERIZER_DISCARD` commented out, and passes strip primitives to `glBeginTransformFeedback` (`GL_INVALID_ENUM`). In `RoxVBO.cpp`, `transformFeedback` (`:98-101`) checks `s.index_buffer < 0` on default-constructed `s` before copying `getAPIState()`, `draw()` (`:57`) has 32-bit `offset + count` wraparound, and `getVertexData`/`getIndexData` (`:218, 236`) multiply signed `int`s (`RoxVBO.h:147-150`).
- **Impact / Trigger (PDF)**: Transform feedback rasterizes into the active FBO, leaks TF bindings, errors on strips, and misvalidates indexed counts; signed/unsigned overflows in `RoxVBO`.
- **Recommended Fix & Edge Cases**:
  - Change `active_transform_feedback` default & reset value from `0` to `-1`.
  - In `RoxRenderOpengl::transformFeedback`: reject strip primitives (only `GL_POINTS`, `GL_LINES`, `GL_TRIANGLES` are valid for `glBeginTransformFeedback`), enable/disable `GL_RASTERIZER_DISCARD`, and unbind `GL_TRANSFORM_FEEDBACK_BUFFER` (`glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0)`) afterward.
  - In `RoxVBO.cpp`: copy `getAPIState()` BEFORE checking `s.index_buffer < 0` in `transformFeedback()`; fix `offset + count` wraparound in `draw()` (`offset > total || count > total - offset`); widen `getVertexData`/`getIndexData` byte-size math to `size_t` with negative/overflow checks (preserving public signatures).

#### L-01 — Signed left shift into sign bit `(1 << 31)` in `RoxWindowsAdapter::wnd_proc`
- **Severity / PDF Domain**: Low `[C++ Safety]` (PDF p.36)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxWindowsAdapter::wnd_proc`
  - Repo File: `Engine/RoxCore/RoxApp/RoxWindowsAdapter.cpp`
- **Root Cause (PDF)**: Evaluates `(1 << 31)` in signed `int` (UB in C++17).
- **Recommended Fix & Edge Cases**: Change `(1 << 31)` to `(1U << 31)`.

#### L-07 — `RoxVBO::setVertexData()` ignores `usage` hint; `RoxDebugDraw` lacks destructor and churns VBO/VAO per frame
- **Severity / PDF Domain**: Low `[OpenGL]` (PDF p.37)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxVBO::setVertexData`, `RoxDebugDraw`
  - Repo Files: `Engine/RoxGraphics/RoxRender/RoxVBO.cpp`, `Engine/RoxGraphics/RoxRender/RoxDebugDraw.h`, `Engine/RoxGraphics/RoxRender/RoxDebugDraw.cpp`
- **Root Cause (PDF)**: `setVertexData` omits `usage` when calling `createVertexBuffer` (always `STATIC_DRAW`). `RoxDebugDraw` has no destructor (leaks VBO/VAO/shader if `release()` is skipped) and shares one `m_vbo` across points/lines/triangles, reallocating VBO+VAO every frame whenever primitive counts differ.
- **Recommended Fix & Edge Cases**:
  - Forward `usage` to `createVertexBuffer(...)` in `RoxVBO::setVertexData()`.
  - Add `~RoxDebugDraw()` calling `release()` (or freeing resources safely if still allocated — note keep in mind GL context validity if `release()` was already called).
  - Track VBO capacity in `RoxDebugDraw` and update via `updateVertexData` when new count fits within capacity instead of reallocating VBO+VAO every frame (or use separate/capacity-growing VBOs).

#### L-08 — NPOT DXT compressed texture size undercalculation
- **Severity / PDF Domain**: Low `[OpenGL]` (PDF p.37)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `glCompressedTexImage2D` compressed size calculation
  - Repo File: `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp:878`
  - **NUANCE / SHARED-FILE NOTE**: The exact same truncating expression `(w > 4 ? w : 4) / 4 * (h > 4 ? h : 4) / 4` also appears in:
    - `Engine/RoxGraphics/RoxRender/RoxRenderBuffered.cpp:212` (which is otherwise owned by excluded **C-06** / **C-07** — L-08's PDF `Location: ,` had 2 locations, almost certainly `RoxRenderOpengl.cpp:878` and `RoxRenderBuffered.cpp:212`!).
    - `Engine/RoxCore/RoxFormats/RoxDirectDrawSurface.cpp:499` (which is explicitly part of excluded **C-13** — DO NOT TOUCH `RoxDirectDrawSurface.cpp`!).
    - **Guidance for Track C**: Definitely fix `RoxRenderOpengl.cpp:878`. For `RoxRenderBuffered.cpp:212`, check with the orchestrator or leave untouched if strict zero-touch on `RoxRenderBuffered.cpp` (excluded C-06/C-07) is enforced; never touch `RoxDirectDrawSurface.cpp:499` (excluded C-13).
- **Root Cause (PDF)**: Computes `(w > 4 ? w : 4) / 4 * (h > 4 ? h : 4) / 4` (truncating) instead of `((w + 3) / 4) * ((h + 3) / 4)` -> `GL_INVALID_VALUE` in `glCompressedTexImage2D` for non-multiple-of-4 DXT dimensions (e.g., 6x6).
- **Recommended Fix & Edge Cases**: Use `((w + 3) / 4) * ((h + 3) / 4)` (in `size_t` or avoiding `w + 3` overflow for huge `w`).

#### L-10 — Minor context/resource lifecycle edge cases (`RoxLinuxAdapter`, `RoxScene::RoxTexture::crop`, `RoxScene::RoxShader::build`)
- **Severity / PDF Domain**: Low `[OpenGL]` (PDF p.37–38)
- **Exact File(s) & Symbol(s)**:
  - PDF Symbols: `RoxLinuxAdapter::createWindow`, `RoxScene::RoxTexture::crop`, `RoxScene::RoxShader::build`
  - Repo Files (ALL 3 SHARED WITH EXCLUDED FINDINGS!):
    1. `Engine/RoxCore/RoxApp/RoxLinuxAdapter.cpp` — **SHARED WITH EXCLUDED H-02, H-44**
    2. `Engine/RoxGraphics/RoxScene/RoxTexture.cpp` (`crop()`, line 450+) — **SHARED WITH EXCLUDED H-30**
    3. `Engine/RoxGraphics/RoxScene/RoxShader.cpp` (`build()`, line 453+) — **SHARED WITH EXCLUDED H-30, M-06, M-16**
- **Root Cause (PDF)**: `RoxLinuxAdapter::createWindow` nulls `m_context` without `glXDestroyContext` if an X error occurs despite non-null return; `RoxTexture::crop` passes unchecked `buf.getData()` (may be `nullptr`) to `bitmapCrop()`; `RoxShader::build` calls `create(s)` even when `loadRoxShader` fails, clobbering the previous valid shader.
- **Recommended Fix & Edge Cases**:
  - In `RoxLinuxAdapter::createWindow`: if X error occurred and `m_context != nullptr`, call `glXDestroyContext(m_display, m_context)` before setting `m_context = nullptr`. (Do NOT touch `destroyWindow` / `onFree` -> excluded H-02!)
  - In `RoxScene::RoxTexture::crop`: check `if (!buf.getData()) return false;` before calling `bitmapCrop()`. (Do NOT touch `loadKtx` / `loadDds` -> excluded H-30!)
  - In `RoxScene::RoxShader::build`: check `if (!result) return false;` before calling `create(s)`. (Do NOT touch `loadRoxShader` cyclic `@include`, `setUniform`, `unload()`, `SkeletonBlitClass`, or `SharedShader` -> excluded H-30, M-06, M-16!)

---

## Edge Cases Table (Key Verifiable Cases Extracted Directly From PDF)

| # | Feature | Input | Observed Buggy Behavior (PDF) -> Required Fixed Behavior |
|---|---|---|---|
| 1 | C-01 | `RoxTagList::get(missing_tag, 0)` (`idx == -1`) or `remove(0)` then lookup tag at old idx 1 | OOB vector read/write -> Return `invalidObject<T>()`; decrement all tag indices `> idx` |
| 2 | C-02 | `readChunk(out, out_size=4, offset=2)` on 16-byte resource; or `out_size=SIZE_MAX, offset=1` | Copies 16 bytes (heap overflow) + wraparound passes check -> Copy 4 bytes; reject wraparound |
| 3 | C-03 | `RoxTexture::getData()` on `COLOR_R32F`, `DEPTH16`, `DEPTH24`, cubemap (with `x>0` or `y>0`), or 3x3 `COLOR_RGB` | 2x–6x heap buffer overflow; incomplete FBO on depth -> Exact `size_t` allocation, `w*h` face stride, `GL_DEPTH_ATTACHMENT`, `GL_PACK_ALIGNMENT=1` |
| 4 | C-04 | `setUniform` on sampler index; `RoxShader::setUniform(i, 1.0f)` on scalar `float` or `vec2` | Heap corruption via uninit `cache_idx`; `GL_INVALID_OPERATION` from `count=4` -> Safe no-op/reject on sampler; valid `count=1` |
| 5 | C-05 | `resolveTarget()` then `set_texture(-1, 0)` when `tex_id >= textures.size()` | OOB vector crash in `textures.get(prev_tex)` -> Stores pool index `a.tex_idx` |
| 6 | C-08 | Concurrent `allocate_new()` from N threads; `copyTo`/`copyFrom` with `offset = SIZE_MAX, size = 1` | Race/double-free/UAF; `size + offset` wraparound heap overflow -> Synchronized under `m_mutex`; safe overflow check |
| 7 | C-09 | >64 files read concurrently across distinct `RoxFileResource` instances | LRU eviction calls `fclose(f)` while another thread runs `fseek`/`fread` -> Shared static mutex across all LRU + `FILE*` I/O |
| 8 | C-10 | `addIk(..., allow_invalid=true)` / `addBound(..., allow_invalid=true)` with OOB bone index | Writes `m_bones[idx]` OOB -> Bounds-checked even when `allow_invalid == true` |
| 9 | C-17 | `length(vec2(3,4))`, `length(vec4(1,2,3,4))`, `normalize(vec2(3,4))`, `length(5)` | OOB stack read/write / wrong opcode / no-op -> `length(vec2(3,4)) == 5.0f`, scalar rejected |
| 10 | C-18 | `RoxMathExprParser("42").calculate()`, `parse("pi")` | Returns `0.0f` -> Returns `42.0f`, `3.14159265f` |
| 11 | C-19 | `1 - 2 * 3 + 4` and `10 / 2 ^ 2 * 3` | Evaluates to `-9` and `0.833` -> Evaluates to `-1` and `7.5` |
| 12 | C-20 | `Quaternion(Vector3(1,0,0), Vector3(-1,0,0))`, `(1,2,3)` vs `(-1.1,-2.2,-3.3)`, `|v| >= 1e10` | `NaN` quaternion / `+Inf` overflow -> Valid unit 180° rotation quaternion, finite |
| 13 | H-11 | `RTextParser` input `"=value\n"`, non-NUL buffer, calling `loadFromData()` twice | `text[SIZE_MAX]` underflow / 1-byte OOB read / stale state -> Safe parse, zero OOB, clean reset |
| 14 | H-12 | `uniform` at EOF; `convertToMetal` at `pos == 0` / `arg_start == 0`; unclosed `/*` at offset 1 | OOB read / `m_code[SIZE_MAX]` / infinite loop `erase(1, 0)` -> Clean termination without OOB or hang |
| 15 | H-15 | `map = map;` then `map.getByIdx(0)` | Clears `m_indices` while keeping `m_objects`, OOB read -> Self-assignment is no-op |
| 16 | H-16 | Size-counting mode (`m_data==nullptr`), `seek(10)` then `write(buf, 4)`; `writeString("")`; 70000-byte string | `size_t` underflow skips `m_size` update; `writeString("")` returns `false`; silent truncation -> Proper size update, empty string succeeds, >65535 rejected |
| 17 | H-18 | Calling `addProvider(p)` twice with same `p` | Guaranteed self-deadlock on non-recursive `m_mutex` -> Returns cleanly without deadlock |
| 18 | H-25 | `bitmapResize` with `width==1` or `height==1` or `new_width==0` or `width>=32768`; odd-dim `colorToYuv420`; `bitmapRgbToBgr` with alpha `0xFF` | OOB reads, div-by-0, signed shift UB, strict-aliasing UB -> Clean bounded resize/convert, zero UBSan/ASan errors |
| 19 | H-33 | `vec4(1,2,3,4) - vec4(1,1,1,1)` | Returns `(0,1,2,5)` -> Returns `(0,1,2,3)` |
| 20 | H-34 | `Aabb((0,0,0), (10,10,10)).sqDist((0,0,0))` and `.sqDist((15,0,0))` | Returns `300.0f` and `225.0f` -> Returns `0.0f` and `25.0f` |
| 21 | H-35 | `Ray` with `NaN` origin/dir against AABB/triangle/sphere/plane | Returns `true` (phantom hit) -> Returns `false` |
| 22 | H-36 | `setFunction("f", fn, -1, 1)` or `argsCount = 200`; re-registering with different `returnCount` | Heap OOB write / stale `returnCount` -> Rejected (`<0` or `>127`); updated & re-validated |
| 23 | H-37 | `Quadtree` query with `delta < 1.0f`, `[0.8, 4.6]`, or `v.x = -1.5f` against `[-2.2, -1.4]` | Misses intersecting objects -> Finds all intersecting objects |
| 24 | H-39 | `Vector3(3,4,5).angle(Vector3(3,4,5))`, `Vector2(2,3).angle(Vector2(2,3))` | Returns `NaN` -> Returns `0.0f` |
| 25 | M-15 | Non-ASCII byte `0xC3` (`>= 0x80`) in parser/normalizer or `RoxMathExprParser` | Signed-char `<cctype>` UB; UTF-8 byte stripped by `*c <= ' '` -> Safe `unsigned char` handling |
| 26 | M-17 | `AngleDeg::is_between(-100, 350, 10)` | Returns `true` -> Returns `false` |
| 27 | M-18 | `RoxBezier::get(-0.03f)`, `get(-1/16)`, `get(+Inf)`, `get(NaN)` | Extrapolates negatively, jumps, float-to-int UB -> Clamped to `[0, 1]` on both linear & curved paths |
| 28 | M-19 | `Quaternion(0,0,0,-1).applyWeight(0.5f)` | Collapses to `(0,0,0,0)` -> Flips `w<0` and returns unit identity `(0,0,0,1)` |
| 29 | M-20 | `animSetTime` with `t = 1e9f` or `+Inf` on looping anim (`anim_len_f = 1.0f`) | Infinite loop hang -> Completes in O(1) via `fmodf` |
| 30 | M-21 | `"(1 + 2"`, `"sin(1"`, `"-vec3(1,2,3)"`, `"vec3(1,2,3)/2"`, `"1/0"`, `"mod(1,0)"`, `"sqrt(-1)"` | Unclosed `(` accepted; wrong vector op; `Inf`/`NaN` -> Parse error on unclosed `(`; proper vector math; safe div/mod/sqrt |
| 31 | M-22 | `Matrix4::scale(0,0,0).get_rot()` or `Matrix4::scale(2,2,2) * rot` | Returns `(0,0,0.5,0)` or non-unit quat -> Returns identity for zero scale, exact unit rot for scaled matrix |
| 32 | L-08 | 6x6 DXT1/DXT5 texture upload | Size `1*1*bpp` (`GL_INVALID_VALUE`) -> `((6+3)/4)*((6+3)/4) = 4` blocks |
| 33 | L-11 | `Matrix4::ortho(-0.004f, 0.004f, -0.004f, 0.004f, -1, 1)` | Collapses to identity -> Valid orthographic projection matrix |
| 34 | L-12 | `RoxFrustum::testIntersect(Vector3)` with `\|p.n\| <= 1e-4`; `RoxCamera::setRot(Vector3(0,0,0))` | Nullifies `p.d`; snaps to `+X` -> Evaluates `p.n.dot(v) + p.d`; preserves orientation |
