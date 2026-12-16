# Rox Engine — 64-Finding Source & File Ownership Map

> **Summary**: Mapped all 64 mechanical code findings (Milestone 2 Track A: 23, Milestone 2 Track B: 22 unique + M-15 math slice, Milestone 3 Track C: 19) to exact source/header files and line numbers. **Critical finding**: Track A (`H-27`) and Track B (`H-38`, `M-19`, `M-20`, `M-24`) **directly overlap** on `Engine/RoxGraphics/RoxScene/RoxMesh.h` and `Engine/RoxGraphics/RoxScene/RoxMesh.cpp`. Reassigning `H-27` to Track B achieves **100% disjoint file ownership** between parallel Tracks A and B.

## Note on Finding Counts
- **Milestone 1** (CMake/CI — excluded from this 64-finding code map): 7 findings (`H-42`, `H-43`, `M-26`, `M-27`, `M-30`, `L-13`, `L-14`).
- **Milestone 2** (Tracks A & B): **45 unique code findings**:
  - Track A lists 23 IDs (including `M-15` non-math slice).
  - Track B lists 23 bullet items = 22 unique IDs + `M-15` (`RoxMathExprParser.cpp` slice).
  - `23 + 22 = 45` unique findings in Milestone 2.
- **Milestone 3** (Track C): **19 unique code findings**.
- **Total**: `7 (M1) + 45 (M2) + 19 (M3) = 71` remediations (`64` code findings across M2 + M3).

---

## 1. Exhaustive M-15 `<cctype>` / Signed-Char Audit

Command executed across the entire repository (excluding `.git`, `.agents`, `Dependencies`):
```bash
grep -rnE '\b(std::)?(isalnum|isalpha|isblank|iscntrl|isdigit|isgraph|islower|isprint|ispunct|isspace|isupper|isxdigit|tolower|toupper)\b|#include\s*<(cctype|ctype\.h)>' . --exclude-dir=.git --exclude-dir=.agents --exclude-dir=Dependencies
```

### Disjoint M-15 Ownership Split

| Track | File Path | Line(s) | Exact Call / Defect | Include Status |
|---|---|---|---|---|
| **Track A** (non-math) | `Engine/RoxCore/RoxResources/RoxSharedResources.h` | `155`, `250` | L155: `[](char c) { return std::tolower(c); }` (signed `char` UB); L250: `::tolower` passed directly to `std::transform` | Add `#include <cctype>` if not transitively guaranteed |
| **Track A** (non-math) | `Engine/RoxCore/RoxResources/RoxCompositeResourcesProvider.cpp` | `117`, `164`, `274` | All 3 lines pass `::tolower` directly to `std::transform` over `std::string` (`char`) | Add `#include <cctype>` |
| **Track A** (non-math) | `Engine/RoxCore/RoxFormats/RoxStringConvert.cpp` | `27` | `std::transform(ss.begin(), ss.end(), ss.begin(), ::tolower);` (signed `char` UB; note also `blendModeFromString` L63-72 compares against uppercase literals after lowercasing — do not touch unless inside M-15 scope, keep fix strictly to `(unsigned char)` cast!) | Add `#include <cctype>` |
| **Track A** (non-math) | `Engine/RoxGraphics/RoxRender/RoxShaderCodeParser.cpp` | `51`, `1114` *(L1035 already cast)* | L51: `isalnum(c)` (`char c`); L1114: `isalpha(s[i])`. (L1035 already has `isdigit((unsigned char)m_code[digits_end])`.) | Already has `#include <cctype>` at L20 |
| **Track B** (math only) | `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` | `215`, `220`, `227`, `238`, `266` | L215: `isdigit(*name)`; L220: `isdigit(*name)`; L227: `isalpha(*name)`; L238: `isalpha(*name)` & `isdigit(*name)`; L266: `if (*c <= ' ')` strips negative UTF-8 bytes (`static_cast<unsigned char>(*c) <= ' '` or `std::isspace(static_cast<unsigned char>(*c))`) | Add `#include <cctype>` |

**Verification**:
- Zero `<cctype>`/`ctype.h` calls exist in `tools/` or any other file in `Engine/`.
- Additional `<= ' '` signed-char whitespace checks exist ONLY in `Engine/RoxCore/RoxFormats/RoxTextParser.cpp` (`483`, `500`, `510` — owned by Track A under `H-11`) and `Engine/RoxGraphics/RoxRender/RoxShaderCodeParser.cpp` (`594`, `858`, `867`, `1081`, `1263` — owned by Track A under `H-12`/`M-15`). Neither overlaps with Track B.

---

## 2. Complete 64-Finding → File & Line Map

### 2.1 Milestone 2 — Track A (23 Findings Initially Assigned; 22 After H-27 Reassignment)

| ID | Target File(s) | Exact Lines & Symbols | Summary of Defect |
|---|---|---|---|
| **C-01** | `Engine/RoxCore/RoxMemory/RoxTagList.h` | `68-82` (`get(int)` const & non-const), `84-99` (`remove(int)`) | Missing `return` before `invalidObject<t>()` at L71 & L79; `remove()` erases `idx` from `m_tags` but does not decrement stored indices `> idx` (L89-96). |
| **C-02** | `Engine/RoxCore/RoxResources/RoxMemoryResourcesProvider.cpp` | `44-54` (`Resource::readChunk`) | L49 `out_size + offset > size` can wrap `size_t`; L52 copies `size` instead of `out_size` (heap buffer overflow). |
| **C-08** | `Engine/RoxCore/RoxMemory/RoxTmpBuffers.h`<br>`Engine/RoxCore/RoxMemory/RoxTmpBuffers.cpp` | `.h:15-41, 58` (`RoxTmpBufferRef`, `RoxTmpBufferScoped`)<br>`.cpp:14-36, 44-50, 68-84, 86-133, 170-171, 221-247` | `allocate_new()` unlocks `m_mutex` before `allocate(size)` and accesses `m_buffers.back()` unlocked (L111-129); `copyTo`/`copyFrom` wraparound + missing null check (L68-84); `RoxTmpBuffers` has no destructor freeing `m_data` (L170); `RoxTmpBufferRef` shallow copy double-free/UAF. *(See architectural note on callers returning `RoxTmpBufferRef` by value.)* |
| **C-09** | `Engine/RoxCore/RoxResources/RoxFileResourcesProvider.cpp` | `37-88` (`RoxFileReference`), `340-434` (`RoxFileResource::readAll`/`readChunk`/`open`/`release`) | `RoxFileReference::m_mutex` (L87) is per-instance instead of a shared static mutex guarding the process-wide static `RoxLru<FILE*, 64>` (L79-83) across all LRU accesses, eviction, and `fseek`/`fread` sequences. |
| **C-10** | `Engine/RoxGraphics/RoxRender/RoxSkeleton.cpp` | `73-93` (`baseUpdateBone`), `95-125` (`updateBone`), `203-223` (`addIk`), `267-287` (`addBound`), `313-389` (`updateIk`) | `addIk()` L220 & `addBound()` L278 index `m_bones[idx]` unconditionally even when `allow_invalid == true`; `updateBone()` L97/100/105 & `updateIk()` L315/316/323/326 lack bounds checks on `idx`, `b.bound_idx`, `bnd.src`, `k.target`, `k.eff`, `lnk_idx`. |
| **H-11** | `Engine/RoxCore/RoxFormats/RoxTextParser.cpp` | `127, 151` (`getSubsectionsCount`), `282-290` (`loadFromData`), `426-437` (`getRealTextSize`), `506-515` (`skipWhitespacesBack`) | L151 passes `eq - 1` when `eq == 0` (`size_t` underflow); L430 `*t && t < text + supposedSize` dereferences before bounds check; L282 `loadFromData()` does not call `clear()` at entry. |
| **H-12** | `Engine/RoxGraphics/RoxRender/RoxShaderCodeParser.cpp` | `552, 579-601` (`convertToMetal`), `837-849` (`removeComments`), `852-887` (`parseVars`) | `parseVars()` indexes `code[type_from]`, `code[name_from]`, `code[last]` without checking `< code.length()` first (L857-886); `convertToMetal()` L552 indexes `m_code[pos - 1]` without `pos > 0` and L592 `name_end - 1` when `arg_start == 0`; `removeComments()` L842/847 do not check `find(...) == npos`. |
| **H-15** | `Engine/RoxCore/RoxMemory/RoxIndexedMap.h` | `16`, `73, 85, 93, 102, 111`, `160-173` (`operator=`) | L16 includes nonexistent `"invalid_object.h"` (should be `"RoxInvalidObject.h"`) and calls `invalid_object<T>()` instead of `invalidObject<T>()`; `operator=` (L160-173) lacks `if (this == &m) return *this;` self-assignment guard. |
| **H-16** | `Engine/RoxCore/RoxMemory/RoxMemoryWriter.h` | `23-28` (`writeString`), `30-48` (`write`) | L35 `size > m_size - m_offset` underflows `size_t` in size-counting mode when `seek()` moved `m_offset > m_size`; L32 rejects `size == 0` breaking `writeString("")`; L26 truncates `s.length() > 65535` into `unsigned short`. |
| **H-18** | `Engine/RoxCore/RoxResources/RoxCompositeResourcesProvider.h`<br>`Engine/RoxCore/RoxResources/RoxCompositeResourcesProvider.cpp` | `.h:50-53` (add unlocked helper decl)<br>`.cpp:48-72` (`addProvider`), `188-199` (`rebuildCache`) | `addProvider()` acquires write lock at L56 and calls `rebuildCache()` at L64, which re-acquires non-recursive write lock at L190 (deadlock). Extract unlocked `rebuildCacheUnlocked()`. |
| **H-19** | `Engine/RoxCore/RoxResources/RoxMemoryResourcesProvider.h`<br>`Engine/RoxCore/RoxResources/RoxMemoryResourcesProvider.cpp` | `.h:23-46` (add destructor)<br>`.cpp:104-127` (`add`), `129-146` (`remove`) | L115-116 `alignAlloc` return not null-checked and `memcpy(new_data, data, size)` called when `data == nullptr && size == 0`; L141 `remove()` erases entry without calling `alignFree`; class lacks destructor freeing all `m_entries[i].data`. |
| **H-20** | `Engine/RoxCore/RoxResources/RoxFileResourcesProvider.cpp` | `66-70`, `166-171`, `246-248`, `422-426` | L69 & L170 use `delete wname;` on `new WCHAR[len]` (`_WIN32`); L248 checks `if (!hdl)` instead of `hdl == -1` for `_findfirst` (`_WIN32`); L425 assigns `ftell(file)` directly to `size_t m_size` without checking `< 0`. |
| **H-22** | `Engine/RoxCore/RoxSystem/RoxSystem.cpp` | `73-119` (`getAppPath`), `121-174` (`getUserPath`) | L134-137 (`_WIN32`) uses unbounded `strcpy`/`strcat` of `APPDATA` into `char path[4096]`; both `getAppPath()` and `getUserPath()` use unsynchronized `static char path[4096]` + `static bool has_path` (data race under concurrent calls; fix with C++11 thread-safe function-local static init). |
| **H-23** | `Engine/RoxCore/RoxLogger/RoxOutputStream.cpp` | `20-35` (`operator<<` overloads) | Shared unsynchronized file-scope `char buf[512]` (L20) with `sprintf` across all numeric `operator<<` overloads (data race + buffer overflow risk). Replace with stack-local buffer + `snprintf`. |
| **H-25** | `Engine/RoxGraphics/RoxRender/RoxBitmap.cpp` | `321-350` (`bitmapResize`), `353-400` (`bitmapRgbToBgr`), `514-535` (`colorToYuv420`) | `bitmapResize`: zero-dim div-by-zero (L326-327), signed shift UB `(width-1)<<16` / `yr<<16` (L326-327, 332, 337), 1px OOB read at bottom/right edge (`cdata[channels]`, `cdata[stride]`, `cdata[stride_1]`, L342-344). `colorToYuv420`: odd width/height overflow (L519, 527-534). `bitmapRgbToBgr`: signed `(data[3] << 24)` UB & strict-aliasing `uint32_t*` casts (L361, 384-386). |
| **H-27** ⚠️ | `Engine/RoxGraphics/RoxScene/RoxMesh.h`<br>`Engine/RoxGraphics/RoxScene/RoxMesh.cpp` | `.h:41-107` (`SharedMesh`, `AdditionalData*`)<br>`.cpp:587-628` (`modifyMaterial`, `setMaterial`) | **OVERLAPS TRACK B!** `SharedMesh` lacks destructor/copy-move handling for `add_data`; `modifyMaterial()` L601/614 lacks bounds check on `g.material_idx` (e.g. negative/OOB); `setMaterial()` L623 checks `idx >= getMaterialsCount()` instead of `getGroupsCount()`. **RECOMMEND MOVING TO TRACK B.** |
| **M-11** | `Engine/RoxCore/RoxMemory/RoxTileMap.h` | `5-6` (includes), `45-52` (`set`), `54-86` (`resize`) | Missing `#include <cstring>` for `memcpy` (L51); `set()` & `resize()` don't validate `w >= 0 && h >= 0` or check `w * h` / `w * h * sizeof(index)` overflow in `size_t`. |
| **M-13** | `Engine/RoxCore/RoxFormats/RoxDirectDrawSurface.h`<br>`Engine/RoxCore/RoxFormats/RoxKhronosTexture.h`<br>`Engine/RoxCore/RoxFormats/RoxTruevisionGraphicsAdapter.h`<br>`Engine/RoxGraphics/RoxRender/RoxTexture.h` | `RoxDirectDrawSurface.h:48-49` (`type`, `pixel_format`)<br>`RoxKhronosTexture.h:52` (`pf`)<br>`RoxTruevisionGraphicsAdapter.h:62-64` (`channels`)<br>`RoxRender/RoxTexture.h:140-143` (`m_format`) | Enum members left uninitialized in default constructors. *(Note: `RoxRender/RoxTexture.h` is sequential M2→M3 pair with Track C's `RoxRender/RoxTexture.cpp`.)* |
| **M-14** | `Engine/RoxCore/RoxLogger/RoxLogger.cpp`<br>`Engine/RoxCore/RoxLogger/RoxPlainFileLog.cpp` | `RoxLogger.cpp:42-70` (`log(const char*, ...)`)<br>`RoxPlainFileLog.cpp:29-40` (`open`) | `RoxLogger::log()` doesn't null-check `fmt` and doesn't guard negative return from `_vscprintf`/`vsnprintf` before `std::string buf(len, '\0')`; `RoxPlainFileLog::open()` doesn't null-check `file_name` before `fopen`. |
| **M-15** (non-math) | `Engine/RoxCore/RoxResources/RoxSharedResources.h`<br>`Engine/RoxCore/RoxResources/RoxCompositeResourcesProvider.cpp`<br>`Engine/RoxCore/RoxFormats/RoxStringConvert.cpp`<br>`Engine/RoxGraphics/RoxRender/RoxShaderCodeParser.cpp` | `RoxSharedResources.h:155, 250`<br>`RoxCompositeResourcesProvider.cpp:117, 164, 274`<br>`RoxStringConvert.cpp:27`<br>`RoxShaderCodeParser.cpp:51, 1114` | Cast `char` to `unsigned char` before all `<cctype>` calls (`tolower`, `isalpha`, `isalnum`). See Section 1 for exhaustive table. |
| **L-02** | `Engine/RoxCore/RoxMemory/RoxLru.h` | `33-40` (`access`), `67-73` (`clear`) | L33-36 decrements `m_list.end()` when `count == 0` (`m_list` empty); L70 typo `on_free(...)` should be `onFree(...)`. |
| **L-03** | `Engine/RoxCore/RoxMemory/RoxMemoryReader.h` | `42-58` (`test`) | L50 calls `memcmp(m_data + m_offset, data, size)` without checking `data == nullptr` (or `size == 0` with null pointers). |
| **L-04** | `Engine/RoxGraphics/RoxScene/RoxTags.h` | `55, 75, 91` (`add`, ctor, `m_inds`) | `m_inds` stores `unsigned short` offsets (L55, L75, L91), truncating buffers > 65,535 bytes. Widen to `uint32_t` or `size_t`. |

---

### 2.2 Milestone 2 — Track B (22 Unique Findings + M-15 Math Slice; 23 Unique + M-15 After Absorbing H-27)

| ID | Target File(s) | Exact Lines & Symbols | Summary of Defect |
|---|---|---|---|
| **C-17** | `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` | `762-786` (`RoxStackValidator::validateOp`) | L780 & L784 add `type2` instead of `type2 - 1` (`FUNC_LEN + 2` hits `FUNC_LEN3` instead of `FUNC_LEN2`, `FUNC_LEN + 4` overflows into `FUNC_NORM`!); also fails to reject scalar `type2 < 2` (or `type2 > 4`). |
| **C-18** | `Engine/RoxCore/RoxFormats/RoxMathExprParser.h` | `123` (`RoxStack::setConstant`) | `m_buf.resize(1, value)` is a no-op on `m_buf[0]` whenever `m_buf.size() >= 1`! Must assign `m_buf.resize(1); m_buf[0] = value; m_pos = 0;`. |
| **C-19** | `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` | `145-205` (`infixToRpn`, specifically `181-196`) | Replaces a single `if` pop at L193-195 with a `while` loop popping operators with `>=` precedence (while preserving right-associativity for `OP_POW` / precedence 4 and stopping at `BRACE_LEFT`). |
| **C-20** | `Engine/RoxCore/RoxMath/RoxQuaternion.cpp` | `184-195` (`Quaternion(const Vector3&, const Vector3&)`) | `from.lengthSq() * to.lengthSq()` overflows for `|v| >= 1e10`; `from.dot(to)/len` can exceed `[-1, 1]` causing `sqrtf(negative)`; antiparallel 180° vectors give `w == 0` -> div-by-zero `NaN`. |
| **H-33** | `Engine/RoxCore/RoxMath/RoxVector.h` | `408-415` (`Vector4::operator-=`, line `413`) | Typo `w += v.w;` instead of `w -= v.w;`. |
| **H-34** | `Engine/RoxCore/RoxMath/RoxAabb.h` | `29` (`Aabb::sqDist`) | `(Vector3::abs(origin - p) - delta).lengthSq()` squares negative components for points inside the AABB instead of clamping each component to `>= 0.0f` first. |
| **H-35** | `Engine/RoxCore/RoxMath/RoxRay.cpp` | `14-59` (`testIntersect`), `61-114` (`testIntersectTriangle`), `116-147` (`testIntersectSphere`), `149-165` (`testIntersectPlane`) | All 4 intersection methods use `<`/`>` rejection checks that evaluate `false` on `NaN`, allowing `NaN` inputs to fall through and return `true`. |
| **H-36** | `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp`<br>*(inspect `RoxMathExprParser.h:54-55`)* | `.cpp:929-945` (`setFunction`) | Missing validation `0 <= argsCount <= 127`; on re-registration (L936-941) fails to update `returnCount` and does not re-validate / invalidate existing parsed stack/ops. |
| **H-37** | `Engine/RoxCore/RoxMath/RoxQuadtree.cpp` | `20-26` (`quad(const Aabb&)`), `260-264` (`getter_quad::checkAabb`), `280-286` (`GetterVector3`), `298-311` (`getter_Aabb`) | `(int)` truncation instead of `floorf`/`ceilf` and `int(b.delta.x)*2` instead of `ceilf(max) - floorf(min)` cause missed negative-coordinate/fractional objects. (Note `quad(const Aabb&)` L24-25 also computes `ceilf(2*delta)` instead of `ceilf(max) - floorf(min)`.) |
| **H-38** | `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` | `730-768` (`RoxMeshInternal::updateAabbTransform`) | When `aabb_bone_extends` is active (L750-765), `m_groups[i].aabb` is never updated, and bone-extend radii are scaled without rotating extents by `m_transform.getRot()`. |
| **H-39** | `Engine/RoxCore/RoxMath/RoxVector.h` | `124` (`Vector2::angle`), `302` (`Vector3::angle`) | `acos(dot(normalize(a), normalize(b)))` does not clamp dot product to `[-1.0f, 1.0f]` before `acosf`, yielding `NaN` on unit-vector rounding overshoot. |
| **M-15** (math only) | `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` | `215, 220, 227, 238, 266` | Cast `char` to `unsigned char` in `isdigit`/`isalpha` and fix `*c <= ' '` UTF-8 stripping at L266. |
| **M-17** | `Engine/RoxCore/RoxMath/RoxAngle.h` | `80-90` (`AngleRad::is_between`), `114-124` (`AngleDeg::is_between`) | `normalize()` returns `[-pi, pi)` / `[-180, 180)`, so `diff >= pi` / `diff >= 180` is dead code; inputs `angle`, `from`, `to` are not normalized before comparison. |
| **M-18** | `Engine/RoxCore/RoxMath/RoxBezier.cpp` | `46-64` (`RoxBezier::get`) | Does not clamp `x` to `[0, 1]` or reject `NaN`/`Inf` before `(int)x` cast on curved path (UB on out-of-range float-to-int cast) and unclamped return on linear path (L48-49). |
| **M-19** | `Engine/RoxCore/RoxMath/RoxQuaternion.cpp`<br>`Engine/RoxGraphics/RoxScene/RoxMesh.cpp` | `RoxQuaternion.cpp:210-217` (`Quaternion::applyWeight`)<br>`RoxScene/RoxMesh.cpp:943-950` (`RoxMeshInternal::updateSkeleton`) | `applyWeight()` does not flip quaternion hemisphere when `w < 0` and does not normalize result; `updateSkeleton()` L944/949 accumulates weighted rotations without normalizing. |
| **M-20** | `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` | `668-702` (`RoxMeshInternal::animSetTime`) | L697-701 `while` subtraction/addition loops hang on huge/Inf/NaN `t`; replace with `fmodf` and guard `!std::isfinite(t)` / `anim_len_f <= 0`. |
| **M-21** | `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` | `198-203` (`infixToRpn`), `574-578` (`OP_DIV`), `604-606` (`OP_NEG`), `628-630` (`FUNC_SQRT`), `653-657` (`FUNC_MOD`), `729-735` (`calculate` switch), `762-825` (`validateOp`) | Reject unclosed `(` left on stack in `infixToRpn()` (L198-202); add `default:` error path in `calculate()`; support/validate unary `-` and `/` on vectors; guard div-by-zero, mod-by-zero, negative `sqrt`. |
| **M-22** | `Engine/RoxCore/RoxMath/RoxMatrix.cpp`<br>`Engine/RoxCore/RoxMath/RoxQuaternion.cpp` | `RoxMatrix.cpp:211-250` (`Matrix4::get_rot`)<br>`RoxQuaternion.cpp:133-174` (`Quaternion(const Matrix4&)`) | Neither factors out non-unit scale from the upper-left 3x3 (nor handles zero-scale columns cleanly) and neither normalizes the resulting quaternion. |
| **M-24** | `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` | `393, 397` (`initFromShared`), `1096` (`raycast`) | Checks only `delta.lengthSq() > 1.0e-6f`, accepting inverted AABBs with negative `delta` components; must require `delta.x >= 0 && delta.y >= 0 && delta.z >= 0`. |
| **M-25** | `Engine/RoxGraphics/RoxRender/RoxTransform.h` ⚠️non-UTF8<br>`Engine/RoxGraphics/RoxRender/RoxTransform.cpp` ⚠️non-UTF8<br>`Engine/RoxGraphics/RoxScene/RoxCamera.h`<br>`Engine/RoxGraphics/RoxScene/RoxCamera.cpp` | `RoxRender/RoxTransform.h:22-57`<br>`RoxRender/RoxTransform.cpp:20-25`<br>`RoxScene/RoxCamera.h:54-73`<br>`RoxScene/RoxCamera.cpp:100-113` (`getFrustum`) | `RoxCamera::getFrustum()` caches `m_frustum` via `m_recalc_frustum`, never noticing when `RoxRender::RoxTransform::setOrientationMatrix()` changes. Add monotonic orientation revision counter in `RoxRender::RoxTransform` and track last seen revision in `RoxCamera`. |
| **L-06** | `Engine/RoxCore/RoxFormats/RoxMathExprParser.h`<br>`Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` | `.h:111-113, 138-139` (`RoxStack::getN<T>()`)<br>`.cpp:456, 505` (`READ_CONST` reinterpret_cast) | Replace strict-aliasing `reinterpret_cast<T*>` / `reinterpret_cast<const float*>` pointer casts with `std::memcpy`. |
| **L-11** | `Engine/RoxCore/RoxMath/RoxMatrix.cpp`<br>`Engine/RoxCore/RoxMath/RoxQuaternion.h`<br>`Engine/RoxCore/RoxMath/RoxQuaternion.cpp` | `RoxMatrix.cpp:138-159` (`ortho`, L144)<br>`RoxQuaternion.h:56` (`invert`)<br>`RoxQuaternion.cpp:176-182` (axis-angle ctor), `197-208` (`normalize`) | `Matrix4::ortho()` uses overly large `eps = 0.01f`; `Quaternion(axis, angle)` does not normalize `axis`; `normalize()` leaves degenerate zero quaternion unnormalized instead of returning identity; `invert()` assumes unit length instead of dividing by `normSq` (or guarding zero). |
| **L-12** | `Engine/RoxCore/RoxMath/RoxFrustum.cpp`<br>`Engine/RoxGraphics/RoxScene/RoxCamera.cpp` | `RoxFrustum.cpp:32-43` (`testIntersect(const Vector3&)`, L38)<br>`RoxScene/RoxCamera.cpp:76-85` (`setRot(const Vector3&)`) | `RoxFrustum` L38 computes `p.n.dot(p.n*p.d + v)` (wrong if `|n| != 1` / redundant mul) instead of `p.n.dot(v) + p.d`; `RoxCamera::setRot(Vector3)` normalizes zero vector to `(1,0,0)` instead of preserving current orientation when `dir.lengthSq() <= eps*eps`. |

---

### 2.3 Milestone 3 — Track C (19 Findings: OpenGL State, Scene Graphics & Platform Adapters)

| ID | Target File(s) | Exact Lines & Symbols | Summary of Defect |
|---|---|---|---|
| **C-03** | `Engine/RoxGraphics/RoxRender/RoxTexture.cpp`<br>`Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | `RoxTexture.cpp:264-292` (`getData`)<br>`RoxRenderOpengl.cpp:970-1030` (`getTextureData`) | `RoxTexture::getData`: 32-bit `w * h` overflow before `size_t` (L269); `COLOR_R32F` missing `*= sizeof(float)` (L275); stray `break;` before `size *= 2` / `size *= 3` for `DEPTH16`/`DEPTH24` (L279-280); missing `* 6` for cubemap (`m_is_cubemap`). `RoxRenderOpengl::getTextureData`: cubemap stride uses `(w - x) * (h - y)` instead of `w * h` (L991); attaches depth textures to `GL_COLOR_ATTACHMENT0` instead of `GL_DEPTH_ATTACHMENT` (L1019); fails to set/restore `GL_PACK_ALIGNMENT` to `1` for unaligned rows. |
| **C-04** | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp`<br>`Engine/RoxGraphics/RoxRender/RoxShader.cpp`<br>`Engine/RoxGraphics/RoxRender/RoxRenderObjects.h` | `RoxRenderOpengl.cpp:79-82` (`ShaderObj::uniform`), `386-412` (`setUniform`)<br>`RoxShader.cpp:105-171` (`setUniform*`)<br>`RoxRenderObjects.h:26-36` (`get`, `remove`) | `ShaderObj::uniform` leaves `handler`/`cache_idx` uninitialized (L81); `setUniform()` indexes `uniform_cache[cache_idx]` even for sampler uniforms (L390); `RoxShader::setUniform()` always passes count `4` (even for `UNIFORM_FLOAT` / `UNIFORM_VEC2`) and passes `m_shdr` instead of `m_buf` (L111, 126, 143, 151, 170); `RoxRenderObjects::get`/`remove` lack bounds checks on `idx`. |
| **C-05** | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | `1229-1249` (`resolveTarget`, line `1245`) | L1245 writes raw GL handle `tex.tex_id` instead of pool index `a.tex_idx` into `applied_state.textures[0]`. |
| **C-21** | `Engine/RoxCore/RoxApp/RoxWindowsAdapter.h` ⚠️non-UTF8<br>`Engine/RoxCore/RoxApp/RoxWindowsAdapter.cpp`<br>*(verify `RoxPlatformFactory.cpp:30`)* | `RoxWindowsAdapter.cpp:413-443` (loop), `490-510` (`finish`), `599-601` (`WM_CLOSE`) | `RoxPlatformFactory::createPlatformAdapter()` allocates `new RoxWindowsAdapter()`, but `WM_CLOSE` (L599-600) calls `getInstance().finish(*pThis->m_app)` on a different singleton instance! Must call `pThis->finish(*pThis->m_app)`, handle `WM_DESTROY` / `PostQuitMessage`, and clear `m_hWnd` cleanly so the loop exits without spinning or leaking WGL context. |
| **H-01** | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp`<br>`Engine/RoxGraphics/RoxRender/RoxShader.cpp` | `RoxRenderOpengl.cpp:138-180` (`compileShader`), `184-364` (`createShader`), `1396-1561` (`setProgramBinaryShader`), `1563-1619` (`getProgramBinaryShader`)<br>`RoxShader.cpp:199-212` (`setProgramBinaryShader`, `getProgramBinaryShader`) | `compileShader` leaks GL shader handle on compile failure (L176); `setProgramBinaryShader` leaks program + pool slot on early `-1` returns (L1405, 1414, 1438, 1456), runs `glValidateProgram` before `GL_LINK_STATUS` check (L1424 vs 1442), uses strict-aliasing `GLenum*` cast (L1417, 1616), lacks GLAD null checks for `glProgramParameteri`/`glProgramBinary`/`glGetProgramBinary`; `getProgramBinaryShader` checks `idx >= shaders.getCount()` (wrong when free slots exist), leaves `linked`/`binary_length`/`binary_format` uninitialized, checks `!cmp_shdr.getData()` AFTER writing into it (L1608), and leaves shader bound (`setShader(idx)` without restoring); `RoxShader::setProgramBinaryShader()` (L199-206) never populates `m_buf` or `m_uniforms`. |
| **H-04** | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | `522-532` (`setVertexLayout`) | Deletes `v.vertex_array_object` without clearing `applied_state.vertex_buffer` (and unbinding VAO) when `applied_state.vertex_buffer == idx`. |
| **H-05** | `Engine/RoxCore/RoxApp/RoxWindowsAdapter.h` ⚠️non-UTF8<br>`Engine/RoxCore/RoxApp/RoxWindowsAdapter.cpp` | `.h:28-56` (ctor, add dtor, members)<br>`.cpp:78-85, 188-253, 260-375, 490-510` | Uninitialized members (`m_instance`, `m_app`, `m_tempRC`, `m_hglrc`), no destructor; unchecked WGL function/extension pointers (`wglCreateContextAttribsARB`, `_wglGetExtensionsStringEXT`, `wglSwapIntervalEXT`, `wglGetSwapIntervalEXT`); continues if `gladLoadGL()` fails (L222-225); AA recreation path (L313-371) creates legacy context via `wglCreateContext` dropping GL 3.3 Core Profile & VSync and omits null checks on `CreateWindowA`/`GetDC`; early error returns leak OS/GL handles. |
| **H-09** | `Engine/RoxGraphics/RoxRender/RoxTexture.cpp`<br>`Engine/RoxGraphics/RoxScene/RoxTexture.cpp` | `RoxRender/RoxTexture.cpp:114-144` (`buildTexture`), `196-213` (`updateRegion`)<br>`RoxScene/RoxTexture.cpp:587-598` (`updateRegion`, L596) | `buildTexture`: L116 adds `width * height * 4` instead of `w * h * 4`; L132 checks `else if (format == COLOR_BGRA)` inside `format == COLOR_RGBA \|\| COLOR_RGB` (dead branch — should be `COLOR_RGBA`); L123 overwrites caller's `data_a[i]` with dangling `tmp_buf` pointers freed at L158. `RoxRender/RoxTexture::updateRegion`: L198 `m_tex < 0 && m_is_cubemap` should be `\|\|`; L201 `m_width >> mip` UB when `mip >= 32`; L205 `x + width` wraparound; L211 passes `-1` instead of `mip`. `RoxScene/RoxTexture::updateRegion` L596 also omits `mip` when calling `ref->tex.updateRegion(...)`! |
| **H-10** | `Engine/RoxGraphics/RoxScene/RoxMaterial.h`<br>`Engine/RoxGraphics/RoxScene/RoxMaterial.cpp` | `.h:160` (`getPassName`)<br>`.cpp:113, 117` (`missingTexture`), `288-290` (`set`), `453-454` (`updateMaps`), `532-540` (`removePass`) | `missingTexture()` calls `buildTexture(cube_red_data, ...)` instead of `buildCubemap(...)` (L113, 117); `getPassName(int idx)` has no bounds check (`.h:160`); `removePass()` leaves stale/OOB `m_last_set_pass_idx` (L538); `updateMaps()` fills `m_uniforms_idxs_map` with `0` instead of `-1` (L454) and `set()` indexes `m_params[...]` without skipping `< 0` (L289). |
| **M-01** | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | `628-636` (`removeIndexBuffer`), `1814-1823` (`draw_`) | `applied_state.index_buffer` is never assigned on bind (`draw_` tracks `v.active_vao_ibuf` instead), and `removeIndexBuffer()` never invalidates `VertexBuffer::active_vao_ibuf` across live VBOs so reused GL IBO IDs skip rebinding. |
| **M-02** | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | `791-798, 856-888` (`create_texture_`), `910-925` (`updateTexture`) | `create_texture_()` computes `bad_alignment` only for mip 0 (`width`), missing smaller mips whose row stride is not 4-byte aligned; `updateTexture()` never sets/restores `GL_UNPACK_ALIGNMENT` at all. |
| **M-03** | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | `970-1030` (`getTextureData`), `1322` (`apply_viewport_state`), `1356, 1366` (`clear`), `1902-1907` (`rglBindTexture`) | L1322 `glScissor` missing `\|\| ignore_cache_vp`; L1356/1366 `clear()` `glColorMask`/`glDepthMask` missing `\|\| ignore_cache`; `rglBindTexture()` doesn't track external texture bind cleanly against cache; `getTextureData()` L1023 uses `default_fbo_idx` which may still be `-1` if `createTarget`/`apply_viewport_state` was never called. |
| **M-04** | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` | `646-676` (`gl_setup_filtration`), `948-968` (`setTextureFilter`) | L655-668 swaps `FILTER_LINEAR` and `FILTER_NEAREST` (`FILTER_LINEAR` selects `GL_NEAREST_MIPMAP_*`!); L955/966 queries/sets `GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT` / `GL_TEXTURE_MAX_ANISOTROPY_EXT` without checking `GLAD_GL_EXT_texture_filter_anisotropic` (or `GLAD_GL_ARB_texture_filter_anisotropic`). |
| **M-05** | `Engine/RoxGraphics/RoxScene/RoxMaterial.cpp` | `333-358` (`RoxMaterialInternal::unset`) | Restores only `blend`, `zwrite`, `color_write`, omitting `depth_test`, `depth_comparison`, `cull_face`, `cull_order`; fails to unbind fallback `missingTexture` slots or `global_textures_replace` slots. |
| **M-07** | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp`<br>`Engine/RoxGraphics/RoxRender/RoxVBO.cpp` | `RoxRenderOpengl.cpp:420, 569, 1830-1854, 1863-1886`<br>`RoxVBO.cpp:57, 94-109, 218, 236` | `active_transform_feedback` defaults to `0` (valid pool index!) instead of `-1`; `transformFeedback()` never unbinds `GL_TRANSFORM_FEEDBACK_BUFFER` or toggles/restores `GL_RASTERIZER_DISCARD`, and passes strip primitives (`TRIANGLE_STRIP`/`LINE_STRIP`) directly to `glBeginTransformFeedback` (invalid in GL); `RoxVBO::transformFeedback` (L98) reads uninitialized `s.index_buffer` BEFORE copying `getAPIState()` at L101; `RoxVBO::draw` (L57) `offset + count` wraparound & `count - 2` underflow (L74); `getVertexData`/`getIndexData` `m_stride * m_vert_count` / `m_ind_count * m_ind_size` 32-bit int overflow (L218, 236). |
| **L-01** | `Engine/RoxCore/RoxApp/RoxWindowsAdapter.cpp` | `672` (`wnd_proc`, `WM_CHAR`) | `(1 << 31)` is signed integer left-shift UB; change to `(1U << 31)`. |
| **L-07** | `Engine/RoxGraphics/RoxRender/RoxVBO.cpp`<br>`Engine/RoxGraphics/RoxRender/RoxDebugDraw.h`<br>`Engine/RoxGraphics/RoxRender/RoxDebugDraw.cpp` | `RoxVBO.cpp:129` (`setVertexData`)<br>`RoxDebugDraw.h:56-57, 59-70`<br>`RoxDebugDraw.cpp:116-145` (`draw`) | `RoxVBO::setVertexData` ignores `usage` parameter when calling `api.createVertexBuffer(...)` (L129); `RoxDebugDraw` lacks destructor calling `release()` and reallocates VBO/VAO whenever vertex count changes even if current VBO capacity suffices. |
| **L-08** | `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp`<br>*(secondary check: `Engine/RoxCore/RoxFormats/RoxDirectDrawSurface.cpp`)* | `RoxRenderOpengl.cpp:878` (`create_texture_`)<br>*(secondary: `RoxDirectDrawSurface.cpp:171-172, 183-184, 499, 567-568`)* | NPOT DXT compressed block size computes `(w > 4 ? w : 4) / 4 * (h > 4 ? h : 4) / 4` (truncates e.g. 6x6 to 1x1 blocks instead of 2x2); must be `((w + 3) / 4) * ((h + 3) / 4)`. *(Recommend fixing both `RoxRenderOpengl.cpp:878` and the identical formula in `RoxDirectDrawSurface.cpp` during Milestone 3.)* |
| **L-10** | `Engine/RoxCore/RoxApp/RoxLinuxAdapter.cpp`<br>`Engine/RoxGraphics/RoxScene/RoxTexture.cpp`<br>`Engine/RoxGraphics/RoxScene/RoxShader.cpp` | `RoxLinuxAdapter.cpp:433-458` (`createWindow`)<br>`RoxScene/RoxTexture.cpp:485-487` (`crop`)<br>`RoxScene/RoxShader.cpp:453-465` (`build`) | `RoxLinuxAdapter::createWindow`: when `s_xErrorOccurred && m_context != nullptr`, nulls `m_context` without calling `s_glx.glxDestroyContext(m_display, m_context)` (L439, L456); `RoxTexture::crop`: doesn't null-check `buf.getData()` before `bitmapCrop` (L486); `RoxShader::build`: calls `create(s)` unconditionally even when `loadRoxShader` returns `false` (L463), clobbering existing valid shader. |

---

## 3. Strict File Ownership Matrix & Overlap Analysis

### 3.1 CRITICAL Overlap Between Parallel Track A and Track B (Milestone 2)

| File | Track A Findings | Track B Findings | Severity | Resolution |
|---|---|---|---|---|
| `Engine/RoxGraphics/RoxScene/RoxMesh.h` | `H-27` (`SharedMesh::AdditionalData*` lifecycle) | *(indirectly related to `H-38`, `M-19`, `M-20`, `M-24`)* | **BLOCKER** for parallel execution | **Reassign `H-27` to Track B** |
| `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` | `H-27` (`modifyMaterial`, `setMaterial`) | `H-38`, `M-19`, `M-20`, `M-24` (4 findings) | **BLOCKER** for parallel execution | **Reassign `H-27` to Track B** |
| `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` | *(M-15 explicitly split away from Track A)* | `C-17`, `C-19`, `H-36`, `M-15` (math), `M-21`, `L-06` | Already resolved by prompt | **Track B exclusively owns** `RoxMathExprParser.{h,cpp}` |

**Verified Zero Other Overlaps Between Track A and Track B**:
- `RoxTexture`: Track A touches ONLY `Engine/RoxGraphics/RoxRender/RoxTexture.h` (`M-13`). Track B does NOT touch any `RoxTexture` file.
- `RoxTransform`: Track B touches ONLY `Engine/RoxGraphics/RoxRender/RoxTransform.{h,cpp}` (`M-25`). Track A does NOT touch any `RoxTransform` file.
- `RoxSkeleton`: Track A touches `Engine/RoxGraphics/RoxRender/RoxSkeleton.cpp` (`C-10`). Track B's `M-19` only requires `RoxQuaternion.cpp` + `RoxScene/RoxMesh.cpp` (`RoxSkeleton.cpp:114` already normalizes after `applyWeight`).
- `RoxFormats`: Track A owns `RoxTextParser.cpp`, `RoxStringConvert.cpp`, `RoxDirectDrawSurface.h`, `RoxKhronosTexture.h`, `RoxTruevisionGraphicsAdapter.h`. Track B owns ONLY `RoxMathExprParser.{h,cpp}`. Zero overlap.

### 3.2 Complete Disjoint File Ownership Table (Post-Resolution)

#### Milestone 2 — Track A Exclusive Files (28 files, 22 findings)
1. `Engine/RoxCore/RoxMemory/RoxTagList.h` (`C-01`)
2. `Engine/RoxCore/RoxMemory/RoxTmpBuffers.h` (`C-08`)
3. `Engine/RoxCore/RoxMemory/RoxTmpBuffers.cpp` (`C-08`)
4. `Engine/RoxCore/RoxMemory/RoxIndexedMap.h` (`H-15`)
5. `Engine/RoxCore/RoxMemory/RoxMemoryWriter.h` (`H-16`)
6. `Engine/RoxCore/RoxMemory/RoxMemoryReader.h` (`L-03`)
7. `Engine/RoxCore/RoxMemory/RoxLru.h` (`L-02`)
8. `Engine/RoxCore/RoxMemory/RoxTileMap.h` (`M-11`)
9. `Engine/RoxCore/RoxResources/RoxMemoryResourcesProvider.h` (`H-19`)
10. `Engine/RoxCore/RoxResources/RoxMemoryResourcesProvider.cpp` (`C-02`, `H-19`)
11. `Engine/RoxCore/RoxResources/RoxFileResourcesProvider.cpp` (`C-09`, `H-20`)
12. `Engine/RoxCore/RoxResources/RoxCompositeResourcesProvider.h` (`H-18`)
13. `Engine/RoxCore/RoxResources/RoxCompositeResourcesProvider.cpp` (`H-18`, `M-15`)
14. `Engine/RoxCore/RoxResources/RoxSharedResources.h` (`M-15`)
15. `Engine/RoxCore/RoxFormats/RoxTextParser.cpp` (`H-11`)
16. `Engine/RoxCore/RoxFormats/RoxStringConvert.cpp` (`M-15`)
17. `Engine/RoxCore/RoxFormats/RoxDirectDrawSurface.h` (`M-13`)
18. `Engine/RoxCore/RoxFormats/RoxKhronosTexture.h` (`M-13`)
19. `Engine/RoxCore/RoxFormats/RoxTruevisionGraphicsAdapter.h` (`M-13`)
20. `Engine/RoxCore/RoxSystem/RoxSystem.cpp` (`H-22`)
21. `Engine/RoxCore/RoxLogger/RoxOutputStream.cpp` (`H-23`)
22. `Engine/RoxCore/RoxLogger/RoxLogger.cpp` (`M-14`)
23. `Engine/RoxCore/RoxLogger/RoxPlainFileLog.cpp` (`M-14`)
24. `Engine/RoxGraphics/RoxRender/RoxSkeleton.cpp` (`C-10`)
25. `Engine/RoxGraphics/RoxRender/RoxShaderCodeParser.cpp` (`H-12`, `M-15`)
26. `Engine/RoxGraphics/RoxRender/RoxBitmap.cpp` (`H-25`)
27. `Engine/RoxGraphics/RoxRender/RoxTexture.h` (`M-13`)
28. `Engine/RoxGraphics/RoxScene/RoxTags.h` (`L-04`)

#### Milestone 2 — Track B Exclusive Files (18 files, 23 unique findings + M-15 math, incl. reassigned H-27)
1. `Engine/RoxCore/RoxFormats/RoxMathExprParser.h` (`C-18`, `H-36`, `L-06`)
2. `Engine/RoxCore/RoxFormats/RoxMathExprParser.cpp` (`C-17`, `C-19`, `H-36`, `M-15` [math], `M-21`, `L-06`)
3. `Engine/RoxCore/RoxMath/RoxQuaternion.h` (`L-11`)
4. `Engine/RoxCore/RoxMath/RoxQuaternion.cpp` (`C-20`, `M-19`, `M-22`, `L-11`)
5. `Engine/RoxCore/RoxMath/RoxVector.h` (`H-33`, `H-39`)
6. `Engine/RoxCore/RoxMath/RoxAabb.h` (`H-34`)
7. `Engine/RoxCore/RoxMath/RoxRay.cpp` (`H-35`)
8. `Engine/RoxCore/RoxMath/RoxQuadtree.cpp` (`H-37`)
9. `Engine/RoxCore/RoxMath/RoxAngle.h` (`M-17`)
10. `Engine/RoxCore/RoxMath/RoxBezier.cpp` (`M-18`)
11. `Engine/RoxCore/RoxMath/RoxMatrix.cpp` (`M-22`, `L-11`)
12. `Engine/RoxCore/RoxMath/RoxFrustum.cpp` (`L-12`)
13. `Engine/RoxGraphics/RoxRender/RoxTransform.h` (`M-25`) ⚠️ *non-UTF-8 byte in license header*
14. `Engine/RoxGraphics/RoxRender/RoxTransform.cpp` (`M-25`) ⚠️ *non-UTF-8 byte in license header*
15. `Engine/RoxGraphics/RoxScene/RoxCamera.h` (`M-25`)
16. `Engine/RoxGraphics/RoxScene/RoxCamera.cpp` (`M-25`, `L-12`)
17. `Engine/RoxGraphics/RoxScene/RoxMesh.h` (`H-27` — reassigned from Track A)
18. `Engine/RoxGraphics/RoxScene/RoxMesh.cpp` (`H-27` [reassigned], `H-38`, `M-19`, `M-20`, `M-24`)

#### Milestone 3 — Track C Exclusive Files (14 primary + 1 secondary = 15 files, 19 findings)
1. `Engine/RoxGraphics/RoxRender/RoxRenderOpengl.cpp` (`C-03`, `C-04`, `C-05`, `H-01`, `H-04`, `M-01`, `M-02`, `M-03`, `M-04`, `M-07`, `L-08`)
2. `Engine/RoxGraphics/RoxRender/RoxRenderObjects.h` (`C-04`)
3. `Engine/RoxGraphics/RoxRender/RoxTexture.cpp` (`C-03`, `H-09`)
4. `Engine/RoxGraphics/RoxRender/RoxShader.cpp` (`C-04`, `H-01`)
5. `Engine/RoxGraphics/RoxRender/RoxVBO.cpp` (`M-07`, `L-07`)
6. `Engine/RoxGraphics/RoxRender/RoxDebugDraw.h` (`L-07`)
7. `Engine/RoxGraphics/RoxRender/RoxDebugDraw.cpp` (`L-07`)
8. `Engine/RoxGraphics/RoxScene/RoxTexture.cpp` (`H-09`, `L-10`)
9. `Engine/RoxGraphics/RoxScene/RoxShader.cpp` (`L-10`)
10. `Engine/RoxGraphics/RoxScene/RoxMaterial.h` (`H-10`)
11. `Engine/RoxGraphics/RoxScene/RoxMaterial.cpp` (`H-10`, `M-05`)
12. `Engine/RoxCore/RoxApp/RoxWindowsAdapter.h` (`C-21`, `H-05`) ⚠️ *non-UTF-8 byte in license header*
13. `Engine/RoxCore/RoxApp/RoxWindowsAdapter.cpp` (`C-21`, `H-05`, `L-01`)
14. `Engine/RoxCore/RoxApp/RoxLinuxAdapter.cpp` (`L-10`)
15. *(Secondary L-08)* `Engine/RoxCore/RoxFormats/RoxDirectDrawSurface.cpp` (`L-08` identical NPOT DXT block formula at L171-172, 183-184, 499, 567-568; read-only check `RoxPlatformFactory.cpp:30` for `C-21`).

### 3.3 Milestone 2 → Milestone 3 Cross-Milestone Dependencies & Pair Overlaps

No single file is edited by both M2 and M3 **unless** M3 adds a helper declaration to `RoxRender/RoxTexture.h`. However, there are **2 header/source class pairs** and **2 critical behavioral dependencies** that confirm why sequential M2 → M3 gating is mandatory:

| Resource / Class | Milestone 2 Owner | Milestone 3 Owner | Why Sequential M2 → M3 Gating Is Required |
|---|---|---|---|
| `RoxRender/RoxTexture.{h,cpp}` | Track A edits `.h` (`M-13`) | Track C edits `.cpp` (`C-03`, `H-09`) | Same class; M2 initializes `m_format` so M3 tests on default-constructed `RoxTexture` have defined behavior. |
| `RoxFormats/RoxDirectDrawSurface.{h,cpp}` | Track A edits `.h` (`M-13`) | Track C (secondary `L-08`) edits `.cpp` | Same class; M2 initializes `type`/`pixel_format` before M3 DDS sizing tests. |
| `RoxCore/RoxMemory/RoxTmpBuffers.{h,cpp}` | Track A (`C-08`) | Consumed by Track C (`C-03`, `H-09`, `M-07`, `L-10`) | `RoxTexture::getData`, `buildTexture`, `crop`, `RoxVBO::getVertexData`, and `RoxScene::RoxShader::build` all use `RoxTmpBufferRef`/`RoxTmpBufferScoped`. Fixing `C-08` ownership/locking first prevents flaky ASan/TSan failures in M3. |
| `RoxRender/RoxShaderCodeParser.cpp` | Track A (`H-12`, `M-15`) | Consumed by Track C (`H-01`) | `RoxRenderOpengl::createShader`/`setProgramBinaryShader` invoke `RoxShaderCodeParser`. |

---

## 4. Headless Linux CPU-Testability Matrix

**Key Architectural Enabler**: `Engine/RoxGraphics/RoxRender/IRoxRenderAPI.h:223` and `Engine/RoxGraphics/RoxRender/RoxRender.cpp:190-197` expose `RoxRender::setRenderAPI(IRoxRenderAPI* api)`. In CTest binaries on headless Linux (no GPU, no X display), a lightweight recording `IRoxRenderAPI` subclass can be registered to execute the **real production code** of `RoxTexture`, `RoxShader`, `RoxVBO`, `RoxDebugDraw`, `RoxMaterial`, `RoxScene::RoxTexture`, and `RoxScene::RoxShader` under ASan+UBSan without an OpenGL context!

### 4.1 Milestone 2 Track A (22 Findings post-reassignment)

| Category | Findings | Headless Linux Test Method |
|---|---|---|
| **100% Directly CPU Unit-Testable (ASan+UBSan)** | `C-01`, `C-02`, `C-10`, `H-11`, `H-12`, `H-15`, `H-16`, `H-18`, `H-19`, `H-25`, `M-11`, `M-13`, `M-14`, `M-15` (all 4 non-math files), `L-02`, `L-03`, `L-04` | Direct CTest assertions (pure C++ / filesystem / memory; zero GL/X11). |
| **Directly CPU Concurrency-Testable (TSan + ASan)** | `C-08`, `C-09`, `H-22` (Linux path), `H-23` | Multi-threaded `std::thread` stress tests under TSan and ASan+UBSan (note `C-09` exercises `RoxFileResourcesProvider` against >64 temporary files to trigger LRU eviction under contention!). |
| **Partial Linux + Windows-Only `#ifdef _WIN32` Branch** | `H-20` (`ftell<0` testable on Linux; `delete[] wname` & `_findfirst == -1` are `#ifdef _WIN32`), `H-22` (`APPDATA` `strcpy`/`strcat` is `#ifdef ROX_PLATFORM_WINDOWS`) | Test Linux branches in CTest; verify `#ifdef _WIN32` branches via static inspection + Windows CI build. |

### 4.2 Milestone 2 Track B (23 Unique Findings + M-15 Math, incl. H-27)

| Category | Findings | Headless Linux Test Method |
|---|---|---|
| **100% Directly CPU Unit-Testable (ASan+UBSan)** | **ALL 24 items**: `C-17`, `C-18`, `C-19`, `C-20`, `H-27`, `H-33`, `H-34`, `H-35`, `H-36`, `H-37`, `H-38`, `H-39`, `M-15` (math), `M-17`, `M-18`, `M-19`, `M-20`, `M-21`, `M-22`, `M-24`, `M-25`, `L-06`, `L-11`, `L-12` | Pure CPU CTest! Note for `H-27`/`H-38`/`M-19`/`M-20`/`M-24`/`M-25`: `RoxMesh::create(SharedMesh)` and `RoxCamera` do not invoke GL if `SharedMesh::vbo` is empty and a no-op `IRoxRenderAPI` is registered (in case `RoxCamera::setProj` calls `RoxRender::setProjectionMatrix` on active camera). |

### 4.3 Milestone 3 Track C (19 Findings)

| Category | Findings | Headless Linux Test Method |
|---|---|---|
| **Directly CPU Unit-Testable via `setRenderAPI(IRoxRenderAPI*)` Recording Backend** | `C-03` (`RoxTexture::getData` sizing/cubemap/overflow), `C-04` (`RoxShader::setUniform*` element counts + `RoxRenderObjects` bounds), `H-01` (`RoxShader::setProgramBinaryShader` populating `m_buf`/`m_uniforms`), `H-09` (`RoxRender/RoxTexture` & `RoxScene/RoxTexture`), `H-10` (`RoxMaterial`), `M-05` (`RoxMaterialInternal::unset`), `M-07` (`RoxVBO` draw/tf/readback), `L-07` (`RoxVBO::setVertexData` usage + `RoxDebugDraw`), `L-08` (if `DirectDrawSurface` or pure helper tested), `L-10` (`RoxScene::RoxTexture::crop` & `RoxScene::RoxShader::build`) | Register a real recording `IRoxRenderAPI` subclass via `RoxRender::setRenderAPI(&stub)` in CTest; inspect recorded arguments, buffer sizes, state transitions, and bounds rejections under ASan+UBSan. |
| **OpenGL Driver Calls (`RoxRenderOpengl.cpp`) — Pure Helper Extraction + Static Inspection** | `C-03` (`getTextureData` GL FBO/ReadPixels/PackAlignment), `C-04` (`ShaderObj::uniform` init + `setUniform` sampler guard), `C-05` (`resolveTarget`), `H-01` (`createShader`/`setProgramBinaryShader`/`getProgramBinaryShader` GL paths), `H-04` (`setVertexLayout`), `M-01` (`removeIndexBuffer`/`active_vao_ibuf`), `M-02` (`GL_UNPACK_ALIGNMENT`), `M-03` (shadowed GL state flags & `rglBindTexture`), `M-04` (`gl_setup_filtration` + `GLAD_GL_EXT_texture_filter_anisotropic`), `M-07` (`RoxRenderOpengl::transformFeedback`), `L-08` (`create_texture_` NPOT DXT calculation) | Extract small pure-CPU calculation helpers where appropriate (e.g., DXT compressed mip size for `L-08`, mipmap GL filter enum selector for `M-04`, row alignment check for `M-02`, cubemap face stride for `C-03`) to unit-test deterministically in CTest; verify GL call sequences and state-cache invariants by strict code review and Linux clean compile with `-Wall -Wextra`. |
| **OS Windowing / Platform-Only Paths (Static Inspection + CI)** | `C-21`, `H-05`, `L-01` (`RoxWindowsAdapter.{h,cpp}` — `#ifdef _WIN32`); `L-10` (`RoxLinuxAdapter::createWindow` X-error path — requires live X11/GLX server) | `RoxLinuxAdapter.cpp` compiles under Linux CI (`-Wall -Wextra`); `RoxWindowsAdapter.{h,cpp}` verified via static inspection + Windows CI build. |

---

## 5. Recommended Sub-Milestone Groupings (All <= 10 Files, 100% File-Disjoint)

### Milestone 2 — Track A (4 Sub-Milestones, 28 Files Total, 22 Findings)

| Sub-Milestone | Findings | Owned Files (Count) | Parallelizable Within Track A? |
|---|---|---|---|
| **M2-A1: RoxMemory Core** | `C-01`, `C-08`, `H-15`, `H-16`, `M-11`, `L-02`, `L-03` (7) | `RoxTagList.h`, `RoxTmpBuffers.h`, `RoxTmpBuffers.cpp`, `RoxIndexedMap.h`, `RoxMemoryWriter.h`, `RoxMemoryReader.h`, `RoxLru.h`, `RoxTileMap.h` (**8 files**) | Yes (disjoint from A2–A4) |
| **M2-A2: RoxResources & Providers** | `C-02`, `C-09`, `H-18`, `H-19`, `H-20`, `M-15` [resources] (6) | `RoxMemoryResourcesProvider.h`, `RoxMemoryResourcesProvider.cpp`, `RoxFileResourcesProvider.cpp`, `RoxCompositeResourcesProvider.h`, `RoxCompositeResourcesProvider.cpp`, `RoxSharedResources.h` (**6 files**) | Yes (disjoint from A1, A3, A4) |
| **M2-A3: System, Logger & Formats (Non-Math)** | `H-11`, `H-22`, `H-23`, `M-13` [formats], `M-14`, `M-15` [formats] (6) | `RoxSystem.cpp`, `RoxOutputStream.cpp`, `RoxLogger.cpp`, `RoxPlainFileLog.cpp`, `RoxTextParser.cpp`, `RoxStringConvert.cpp`, `RoxDirectDrawSurface.h`, `RoxKhronosTexture.h`, `RoxTruevisionGraphicsAdapter.h` (**9 files**) | Yes (disjoint from A1, A2, A4) |
| **M2-A4: Render CPU Helpers & Scene Tags** | `C-10`, `H-12`, `H-25`, `M-13` [texture.h], `M-15` [shader parser], `L-04` (6 items / 5 unique + M-13/M-15 slices) | `RoxSkeleton.cpp`, `RoxShaderCodeParser.cpp`, `RoxBitmap.cpp`, `RoxRender/RoxTexture.h`, `RoxScene/RoxTags.h` (**5 files**) | Yes (disjoint from A1–A3) |

### Milestone 2 — Track B (3 Sub-Milestones, 18 Files Total, 23 Unique Findings + M-15 Math, incl. Reassigned H-27)

| Sub-Milestone | Findings | Owned Files (Count) | Parallelizable Within Track B? |
|---|---|---|---|
| **M2-B1: RoxMathExprParser** | `C-17`, `C-18`, `C-19`, `H-36`, `M-15` [math], `M-21`, `L-06` (7) | `RoxMathExprParser.h`, `RoxMathExprParser.cpp` (**2 files**) | Yes (disjoint from B2, B3) |
| **M2-B2: Core RoxMath** | `C-20`, `H-33`, `H-34`, `H-35`, `H-37`, `H-39`, `M-17`, `M-18`, `M-19` [quat], `M-22`, `L-11`, `L-12` [frustum] (12 items) | `RoxQuaternion.h`, `RoxQuaternion.cpp`, `RoxVector.h`, `RoxAabb.h`, `RoxRay.cpp`, `RoxQuadtree.cpp`, `RoxAngle.h`, `RoxBezier.cpp`, `RoxMatrix.cpp`, `RoxFrustum.cpp` (**10 files**) *(optional split into B2a Algebra [5 files] + B2b Spatial/Curves [5 files])* | Yes (disjoint from B1, B3) |
| **M2-B3: Scene Camera, Transform & Mesh (incl. H-27)** | `H-27` *(reassigned)*, `H-38`, `M-19` [mesh], `M-20`, `M-24`, `M-25`, `L-12` [camera] (7 items) | `RoxRender/RoxTransform.h`, `RoxRender/RoxTransform.cpp`, `RoxScene/RoxCamera.h`, `RoxScene/RoxCamera.cpp`, `RoxScene/RoxMesh.h`, `RoxScene/RoxMesh.cpp` (**6 files**) | Yes (disjoint from B1, B2) |

### Milestone 3 — Track C (3 Sub-Milestones, 15 Files Total, 19 Findings)

| Sub-Milestone | Findings | Owned Files (Count) | Parallelizable Within Track C? |
|---|---|---|---|
| **M3-C1: OpenGL Backend Core** | `C-03` [GL], `C-04` [GL+pool], `C-05`, `H-01` [GL], `H-04`, `M-01`, `M-02`, `M-03`, `M-04`, `M-07` [GL], `L-08` (11 items) | `RoxRenderOpengl.cpp`, `RoxRenderObjects.h`, *(optional secondary)* `RoxDirectDrawSurface.cpp` (**2–3 files**) | Yes (disjoint from C2, C3; align `C-04` uniform count/handle contract with C2!) |
| **M3-C2: Render Wrappers & Scene Graphics** | `C-03` [Tex], `C-04` [Shader], `H-01` [Shader], `H-09`, `H-10`, `M-05`, `M-07` [VBO], `L-07`, `L-10` [Tex+Shader] (9 items) | `RoxRender/RoxTexture.cpp`, `RoxRender/RoxShader.cpp`, `RoxRender/RoxVBO.cpp`, `RoxRender/RoxDebugDraw.h`, `RoxRender/RoxDebugDraw.cpp`, `RoxScene/RoxTexture.cpp`, `RoxScene/RoxShader.cpp`, `RoxScene/RoxMaterial.h`, `RoxScene/RoxMaterial.cpp` (**9 files**) | Yes (disjoint from C1, C3) |
| **M3-C3: Platform Adapters (Win/Linux)** | `C-21`, `H-05`, `L-01`, `L-10` [LinuxAdapter] (4 items) | `RoxWindowsAdapter.h`, `RoxWindowsAdapter.cpp`, `RoxLinuxAdapter.cpp` (**3 files**; read-only inspect `RoxPlatformFactory.cpp`) | Yes (disjoint from C1, C2) |

---

## 6. Key Implementation Traps & Architectural Notes for Workers

1. **C-08 (`RoxTmpBufferRef`) Caller Compatibility**: Callers return `RoxTmpBufferRef` by value (`RoxResources.cpp:71`, `RoxScene/RoxTexture.cpp:407, 415`) and pass temporaries to `RoxTmpBufferScoped(const RoxTmpBufferRef&)` (`RoxScene/RoxTexture.cpp:485, 614, 660`). Fixing shallow-copy ownership MUST support move semantics (and/or reference counting or `RoxTmpBufferScoped(RoxTmpBufferRef&&)`) without breaking those call sites or changing public signatures.
2. **H-27 (`SharedMesh`) Copy Semantics**: `RoxSceneShared<SharedMesh>::create(const SharedMesh&)` (`Engine/RoxGraphics/RoxScene/RoxSharedResources.h:65`) assigns `*ref.get() = res;`. Therefore `SharedMesh` MUST remain copy-constructible and copy-assignable while preventing double-free/leaks on `AdditionalData* add_data` (e.g., deep-copy via virtual `clone()` if applicable or nulling/detaching `add_data` on copy + transferring on move + freeing in `~SharedMesh()` without altering the public `AdditionalData* add_data` member type).
3. **Non-UTF-8 License Headers (3 Editable Files)**: `Engine/RoxGraphics/RoxRender/RoxTransform.h`, `Engine/RoxGraphics/RoxRender/RoxTransform.cpp`, and `Engine/RoxCore/RoxApp/RoxWindowsAdapter.h` contain a Latin-1 `0xA9` (`©`) byte on lines 2–3, causing UTF-8-strict viewers to treat them as binary. Workers should inspect/edit them cleanly without corrupting unrelated lines.
4. **C-04 Contract Between C1 (`RoxRenderOpengl.cpp`) and C2 (`RoxRender/RoxShader.cpp`)**: `RoxShader::setUniform(int i, f0, f1, f2, f3)` must pass `m_buf` (not `m_shdr`) and the exact float element count matching `m_uniforms[i].type` (`1` for `UNIFORM_FLOAT`, `2` for `UNIFORM_VEC2`, `3` for `UNIFORM_VEC3`, `4` for `UNIFORM_VEC4`) so `RoxRenderOpengl::setUniform()`'s `memcmp`/`memcpy` and `glUniform*fv(handler, count / N, buf)` calls match cleanly.
5. **Dual-Named Files Watchout**: Be explicit with full relative paths in worker dispatches! The repository has paired filenames in `RoxRender` vs `RoxScene` (and `RoxFormats`):
   - `RoxFormats/RoxMesh.{h,cpp}` vs **`RoxScene/RoxMesh.{h,cpp}`** (only `RoxScene` is touched!)
   - **`RoxRender/RoxTexture.{h,cpp}`** vs **`RoxScene/RoxTexture.{h,cpp}`** (BOTH are touched!)
   - **`RoxRender/RoxShader.{h,cpp}`** vs **`RoxScene/RoxShader.{h,cpp}`** (BOTH are touched!)
   - **`RoxRender/RoxTransform.{h,cpp}`** vs `RoxScene/RoxTransform.{h,cpp}` (only `RoxRender` is touched!)
   - **`RoxCore/RoxResources/RoxSharedResources.h`** vs `RoxScene/RoxSharedResources.h` (only `RoxCore` is touched!)
6. **Hard Negative Constraints Guardrail**: Ensure workers do NOT touch any of the 42 excluded finding IDs, do NOT alter `rox_engine` `SHARED`/`STATIC`, do NOT refactor `RoxCore <-> RoxGraphics` includes, and do NOT modify Android/Apple/Emscripten build paths.
