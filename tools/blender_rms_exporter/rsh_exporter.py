# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

from dataclasses import dataclass, field
import os
import shutil

import bpy

from .rox_utils import (
    clean_texture_filename,
    find_armature_for_mesh,
    join_resource_path,
    sanitize_filename,
    write_tga_from_rgba_floats,
)

DEFAULT_TEXTURE_SEMANTICS = {
    "diffuse": "diffuse",
    "bump": "bump",
    "specular": "specular",
    "roughness": "roughness",
    "metallic": "metallic",
    "emissive": "emissive",
    "alpha": "alpha",
}

OBJ_TEXTURE_SEMANTICS = {
    "diffuse": "map_Kd",
    "bump": "map_Bump",
    "specular": "map_Ks",
    "roughness": "map_Ns",
    "metallic": "map_Pm",
    "emissive": "map_Ke",
    "alpha": "map_d",
}

NATIVE_ROX_TEX_EXTS = frozenset({".tga", ".dds", ".ktx"})

_SAMPLER_ORDER = (
    ("diffuse", "base_map"),
    ("bump", "normal_map"),
    ("roughness", "roughness_map"),
    ("metallic", "metallic_map"),
    ("specular", "specular_map"),
    ("emissive", "emissive_map"),
    ("alpha", "alpha_map"),
)


@dataclass
class MaterialTextureSlot:
    slot_key: str
    semantic: str
    filename: str
    image: object


@dataclass
class MaterialShaderSpec:
    name: str
    base_color: tuple = (0.8, 0.8, 0.8, 1.0)
    metallic: float = 0.0
    roughness: float = 0.5
    specular: float = 0.5
    shininess: float = 32.0
    emission_color: tuple = (0.0, 0.0, 0.0)
    emission_strength: float = 0.0
    alpha: float = 1.0
    alpha_cutoff: float = 0.0
    unlit: bool = False
    backface_cull: bool = False
    textures: dict = field(default_factory=dict)


@dataclass
class RshExportResult:
    filepath: str
    material_name: str = ""
    texture_count: int = 0
    material_txt_path: str = ""
    warnings: list = field(default_factory=list)


def resolve_texture_semantics(texture_semantics, material_file):
    mode = (texture_semantics or "AUTO").upper()
    if mode == "OBJ":
        return OBJ_TEXTURE_SEMANTICS
    if mode == "DIFFUSE":
        return DEFAULT_TEXTURE_SEMANTICS
    mat_base = os.path.basename(material_file or "").lower()
    if mat_base in ("obj.txt", "cube.txt"):
        return OBJ_TEXTURE_SEMANTICS
    return DEFAULT_TEXTURE_SEMANTICS


def _find_image_node_upstream(socket, visited=None):
    """Walk upstream through shader nodes (Normal Map, Bump, Mix, etc.) to find a TEX_IMAGE node."""
    if visited is None:
        visited = set()
    if socket is None or not getattr(socket, "is_linked", False):
        return None

    for link in socket.links:
        node = link.from_node
        if node in visited:
            continue
        visited.add(node)
        if node.type == "TEX_IMAGE" and getattr(node, "image", None) is not None:
            return node
        for inp in node.inputs:
            found = _find_image_node_upstream(inp, visited)
            if found is not None:
                return found
    return None


def _image_to_filename(image, texture_path_prefix=""):
    raw = getattr(image, "filepath", "") or ""
    if not raw:
        raw = getattr(image, "name", "") or ""
    return clean_texture_filename(raw, prefix=texture_path_prefix)


def _read_socket_float(node, names, default=0.0):
    for name in names:
        sock = node.inputs.get(name)
        if sock is not None and hasattr(sock, "default_value"):
            val = sock.default_value
            try:
                return float(val)
            except (TypeError, ValueError):
                try:
                    return float(val[0])
                except (TypeError, IndexError, ValueError):
                    pass
    return default


def _read_socket_color(node, names, default=(1.0, 1.0, 1.0, 1.0)):
    for name in names:
        sock = node.inputs.get(name)
        if sock is not None and hasattr(sock, "default_value"):
            val = sock.default_value
            try:
                items = [float(x) for x in val]
                if len(items) >= 4:
                    return tuple(items[:4])
                if len(items) == 3:
                    return (items[0], items[1], items[2], 1.0)
            except (TypeError, ValueError):
                pass
    return default


def _compute_shininess(roughness):
    clamped = max(0.0, min(1.0, float(roughness)))
    return max(1.0, ((1.0 - clamped) ** 2) * 128.0)


def _find_surface_shader_nodes(node_tree):
    """Find shader nodes wired to the active Material Output Surface, falling back to all nodes."""
    output_node = None
    for node in node_tree.nodes:
        if getattr(node, "type", "") == "OUTPUT_MATERIAL":
            if getattr(node, "is_active_output", False):
                output_node = node
                break
            if output_node is None:
                output_node = node

    bsdf = None
    emission_node = None
    diffuse_node = None
    glossy_node = None

    def record_node(node):
        nonlocal bsdf, emission_node, diffuse_node, glossy_node
        ntype = getattr(node, "type", "")
        if ntype == "BSDF_PRINCIPLED" and bsdf is None:
            bsdf = node
        elif ntype == "EMISSION" and emission_node is None:
            emission_node = node
        elif ntype == "BSDF_DIFFUSE" and diffuse_node is None:
            diffuse_node = node
        elif ntype == "BSDF_GLOSSY" and glossy_node is None:
            glossy_node = node

    if output_node is not None:
        visited = set()
        surface_sock = output_node.inputs.get("Surface") if hasattr(output_node, "inputs") else None

        def walk_surface(sock):
            if sock is None or not getattr(sock, "is_linked", False):
                return
            for link in sock.links:
                node = link.from_node
                if node in visited:
                    continue
                visited.add(node)
                ntype = getattr(node, "type", "")
                if ntype in ("BSDF_PRINCIPLED", "EMISSION", "BSDF_DIFFUSE", "BSDF_GLOSSY"):
                    record_node(node)
                elif ntype in ("MIX_SHADER", "ADD_SHADER"):
                    for inp in getattr(node, "inputs", ()):
                        walk_surface(inp)

        walk_surface(surface_sock)

    if bsdf is None and emission_node is None and diffuse_node is None and glossy_node is None:
        for node in node_tree.nodes:
            record_node(node)

    return bsdf, emission_node, diffuse_node, glossy_node


def extract_material_shader_spec(
    blender_mat,
    semantic_map,
    texture_path_prefix="",
    lighting_mode="LIT",
    mat_name="default",
):
    """Extract shader properties and linked texture slots from a Blender material."""
    resolved_name = blender_mat.name if blender_mat is not None else mat_name
    spec = MaterialShaderSpec(name=resolved_name)
    if (lighting_mode or "LIT").upper() == "UNLIT":
        spec.unlit = True

    if blender_mat is None:
        return spec

    spec.backface_cull = bool(getattr(blender_mat, "use_backface_culling", False))
    if getattr(blender_mat, "blend_method", "OPAQUE") == "CLIP":
        spec.alpha_cutoff = float(getattr(blender_mat, "alpha_threshold", 0.5))

    if not getattr(blender_mat, "use_nodes", True):
        return spec
    node_tree = getattr(blender_mat, "node_tree", None)
    if node_tree is None:
        return spec

    def add_slot(slot_key, image):
        if slot_key in spec.textures or image is None:
            return
        filename = _image_to_filename(image, texture_path_prefix=texture_path_prefix)
        if filename:
            spec.textures[slot_key] = MaterialTextureSlot(
                slot_key=slot_key,
                semantic=semantic_map[slot_key],
                filename=filename,
                image=image,
            )

    bsdf, emission_node, diffuse_node, glossy_node = _find_surface_shader_nodes(node_tree)

    if bsdf is not None:
        spec.base_color = _read_socket_color(bsdf, ("Base Color",), (0.8, 0.8, 0.8, 1.0))
        spec.metallic = max(0.0, min(1.0, _read_socket_float(bsdf, ("Metallic",), 0.0)))
        spec.roughness = max(0.0, min(1.0, _read_socket_float(bsdf, ("Roughness",), 0.5)))
        spec.specular = max(0.0, _read_socket_float(bsdf, ("Specular IOR Level", "Specular"), 0.5))
        spec.shininess = _compute_shininess(spec.roughness)
        em_col = _read_socket_color(bsdf, ("Emission Color", "Emission"), (0.0, 0.0, 0.0, 1.0))
        spec.emission_color = (em_col[0], em_col[1], em_col[2])
        spec.emission_strength = max(0.0, _read_socket_float(bsdf, ("Emission Strength",), 0.0))
        spec.alpha = max(0.0, min(1.0, _read_socket_float(bsdf, ("Alpha",), 1.0)))

        bsdf_socket_map = (
            ("Base Color", "diffuse"),
            ("Normal", "bump"),
            ("Specular IOR Level", "specular"),
            ("Specular", "specular"),
            ("Roughness", "roughness"),
            ("Metallic", "metallic"),
            ("Emission Color", "emissive"),
            ("Emission", "emissive"),
            ("Alpha", "alpha"),
        )
        for socket_name, slot_key in bsdf_socket_map:
            sock = bsdf.inputs.get(socket_name)
            if sock is None:
                continue
            img_node = _find_image_node_upstream(sock)
            if img_node is not None:
                add_slot(slot_key, img_node.image)
    elif emission_node is not None:
        col = _read_socket_color(emission_node, ("Color",), (1.0, 1.0, 1.0, 1.0))
        strength = max(0.0, _read_socket_float(emission_node, ("Strength",), 1.0))
        spec.unlit = True
        # Store scaled emission directly in base_color and zero emissive to avoid doubling
        spec.base_color = (col[0] * strength, col[1] * strength, col[2] * strength, 1.0)
        spec.emission_color = (0.0, 0.0, 0.0)
        spec.emission_strength = 0.0
        img_node = _find_image_node_upstream(emission_node.inputs.get("Color"))
        if img_node is not None:
            add_slot("diffuse", img_node.image)
    elif diffuse_node is not None:
        spec.base_color = _read_socket_color(diffuse_node, ("Color",), (0.8, 0.8, 0.8, 1.0))
        spec.roughness = 1.0
        spec.specular = 0.0
        spec.shininess = _compute_shininess(spec.roughness)
        img_node = _find_image_node_upstream(diffuse_node.inputs.get("Color"))
        if img_node is not None:
            add_slot("diffuse", img_node.image)
    elif glossy_node is not None:
        spec.base_color = _read_socket_color(glossy_node, ("Color",), (0.8, 0.8, 0.8, 1.0))
        spec.roughness = max(0.0, min(1.0, _read_socket_float(glossy_node, ("Roughness",), 0.2)))
        spec.metallic = 1.0
        spec.shininess = _compute_shininess(spec.roughness)
        img_node = _find_image_node_upstream(glossy_node.inputs.get("Color"))
        if img_node is not None:
            add_slot("diffuse", img_node.image)
        rough_node = _find_image_node_upstream(glossy_node.inputs.get("Roughness"))
        if rough_node is not None:
            add_slot("roughness", rough_node.image)

    if not spec.textures:
        for node in node_tree.nodes:
            if getattr(node, "type", "") == "TEX_IMAGE" and getattr(node, "image", None) is not None:
                add_slot("diffuse", node.image)
                break

    return spec


def _resolve_blender_image_path(image):
    raw_path = getattr(image, "filepath", "") or ""
    if not raw_path or getattr(image, "packed_file", None) is not None:
        return ""
    try:
        resolved = bpy.path.abspath(raw_path)
    except Exception:
        resolved = raw_path
    return resolved if resolved and os.path.isfile(resolved) else ""


def export_material_textures(
    slots,
    base_export_dir,
    texture_path_prefix="",
    convert_to_tga=True,
    exported_cache=None,
    warnings=None,
):
    """Copy native Rox textures (.tga/.dds/.ktx) or convert Blender images to .tga.

    Updates each slot.filename to the final relative resource path if conversion occurs.
    Returns the number of newly exported/copied texture files.
    """
    if exported_cache is None:
        exported_cache = {}
    if warnings is None:
        warnings = []

    written = 0
    for slot in slots:
        image = slot.image
        if image is None or not slot.filename:
            continue

        base_name = os.path.basename(slot.filename.replace("\\", "/"))
        stem, ext = os.path.splitext(base_name)
        ext_lower = ext.lower()
        src_path = _resolve_blender_image_path(image)

        can_copy_directly = bool(src_path) and (ext_lower in NATIVE_ROX_TEX_EXTS or not convert_to_tga)
        if can_copy_directly:
            target_rel = join_resource_path(texture_path_prefix, base_name)
            cache_key = (id(image), target_rel)
            slot.filename = target_rel
            if cache_key in exported_cache:
                continue

            dst_path = os.path.join(base_export_dir, *target_rel.split("/"))
            dst_dir = os.path.dirname(os.path.abspath(dst_path))
            if dst_dir and not os.path.isdir(dst_dir):
                os.makedirs(dst_dir, exist_ok=True)
            if os.path.abspath(src_path) != os.path.abspath(dst_path):
                shutil.copy2(src_path, dst_path)
            exported_cache[cache_key] = target_rel
            written += 1
            continue

        target_name = f"{sanitize_filename(stem, fallback='texture')}.tga"
        target_rel = join_resource_path(texture_path_prefix, target_name)
        cache_key = (id(image), target_rel)
        if cache_key in exported_cache:
            slot.filename = exported_cache[cache_key]
            continue

        size = getattr(image, "size", (0, 0))
        width = int(size[0]) if len(size) >= 1 else 0
        height = int(size[1]) if len(size) >= 2 else 0
        pixels = getattr(image, "pixels", None)
        if width <= 0 or height <= 0:
            # Touch pixels to trigger lazy loading in Blender, then reload from disk if still empty
            if pixels is not None:
                try:
                    _ = len(pixels)
                except Exception:
                    pass
                size = getattr(image, "size", (0, 0))
                width = int(size[0]) if len(size) >= 1 else 0
                height = int(size[1]) if len(size) >= 2 else 0
            if (width <= 0 or height <= 0) and src_path and hasattr(image, "reload"):
                try:
                    image.reload()
                except Exception:
                    pass
                size = getattr(image, "size", (0, 0))
                width = int(size[0]) if len(size) >= 1 else 0
                height = int(size[1]) if len(size) >= 2 else 0
                pixels = getattr(image, "pixels", None)
        if width > 0 and height > 0 and pixels is not None and len(pixels) >= width * height * 4:
            dst_path = os.path.join(base_export_dir, *target_rel.split("/"))
            write_tga_from_rgba_floats(dst_path, width, height, pixels)
            slot.filename = target_rel
            exported_cache[cache_key] = target_rel
            written += 1
        elif src_path:
            # Pixel buffer unavailable: fall back to copying the original image file
            fallback_rel = join_resource_path(texture_path_prefix, base_name)
            dst_path = os.path.join(base_export_dir, *fallback_rel.split("/"))
            dst_dir = os.path.dirname(os.path.abspath(dst_path))
            if dst_dir and not os.path.isdir(dst_dir):
                os.makedirs(dst_dir, exist_ok=True)
            if os.path.abspath(src_path) != os.path.abspath(dst_path):
                shutil.copy2(src_path, dst_path)
            slot.filename = fallback_rel
            exported_cache[(id(image), fallback_rel)] = fallback_rel
            written += 1
            warnings.append(
                f"Could not read pixels for '{base_name}' to convert to .tga; copied original file instead."
            )
        else:
            warnings.append(
                f"Image '{getattr(image, 'name', base_name)}' has no readable pixel data or file on disk; "
                f"leaving reference '{slot.filename}'."
            )

    return written


def _fmt_vec4(x, y, z, w):
    return f"{float(x):.6g},{float(y):.6g},{float(z):.6g},{float(w):.6g}"


def generate_rsh_source(
    spec,
    has_uvs=True,
    has_normals=True,
    has_vertex_colors=False,
    bone_count=0,
    force_diffuse_sampler=None,
):
    """Generate a Rox-Engine .rsh shader compatible with RTextParser and convertToGlsl3."""
    bone_count = max(0, int(bone_count))
    active_samplers = []
    active_keys = set()

    if has_uvs:
        allowed_unlit = ("diffuse", "emissive", "alpha")
        for slot_key, sampler_name in _SAMPLER_ORDER:
            if spec.unlit and slot_key not in allowed_unlit:
                continue
            if slot_key in spec.textures:
                active_samplers.append((slot_key, sampler_name, spec.textures[slot_key].semantic))
                active_keys.add(slot_key)
            elif slot_key == "diffuse" and force_diffuse_sampler:
                active_samplers.append(("diffuse", "base_map", force_diffuse_sampler))
                active_keys.add("diffuse")

    has_any_sampler = bool(active_samplers)
    has_base_map = "diffuse" in active_keys
    has_normal_map = "bump" in active_keys
    has_roughness_map = "roughness" in active_keys
    has_metallic_map = "metallic" in active_keys
    has_specular_map = "specular" in active_keys
    has_emissive_map = "emissive" in active_keys
    has_alpha_map = "alpha" in active_keys

    use_normal_varying = bool(has_normals and not spec.unlit)
    use_skinning = bone_count > 0

    lines = []

    # ---- Declarations (@sampler / @uniform / @predefined) ----
    for _slot_key, sampler_name, semantic in active_samplers:
        lines.append(f'@sampler {sampler_name} "{semantic}"')

    lines.append(f'@uniform u_kd "Kd" ={_fmt_vec4(*spec.base_color)}')
    if not spec.unlit:
        if not has_specular_map:
            lines.append(f'@uniform u_ks "Ks" ={_fmt_vec4(spec.specular, spec.specular, spec.specular, 1.0)}')
        if not has_roughness_map:
            lines.append(f'@uniform u_ns "Ns" ={_fmt_vec4(spec.shininess, 0.0, 0.0, 0.0)}')
    lines.append(f'@uniform u_ke "Ke" ={_fmt_vec4(*spec.emission_color, spec.emission_strength)}')
    lines.append(f'@uniform u_pbr "Pbr" ={_fmt_vec4(spec.metallic, spec.roughness, spec.alpha, spec.alpha_cutoff)}')
    if has_base_map:
        default_use_tex = 1.0 if "diffuse" in spec.textures else 0.0
        lines.append(f'@uniform u_use_tex "use_tex" ={_fmt_vec4(default_use_tex, 0.0, 0.0, 0.0)}')
    lines.append('@uniform u_highlight "highlight" =0,0,0,0')

    if use_skinning:
        lines.append('@predefined bones_pos "rox bones pos transform"')
        lines.append('@predefined bones_rot "rox bones rot transform"')

    lines.append("")
    lines.append("@all")
    lines.append("varying vec3 v_view_pos;")
    if use_normal_varying:
        lines.append("varying vec3 v_normal;")
    if has_any_sampler:
        lines.append("varying vec2 v_tc;")
    if has_vertex_colors:
        lines.append("varying vec4 v_color;")

    # ---- Vertex stage ----
    lines.append("")
    lines.append("@vertex")
    if use_skinning:
        lines.append(f"uniform vec3 bones_pos[{bone_count}];")
        lines.append(f"uniform vec4 bones_rot[{bone_count}];")
        lines.append("")
        lines.append("vec3 roxQuatRotate(vec4 q, vec3 v)")
        lines.append("{")
        lines.append("    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);")
        lines.append("}")
        lines.append("")

    lines.append("void main()")
    lines.append("{")
    lines.append("    vec3 local_pos = rox_Vertex.xyz;")
    if use_normal_varying:
        lines.append("    vec3 local_nrm = rox_Normal;")

    if use_skinning:
        max_bone_f = f"{bone_count - 1}.0"
        lines.append("    vec4 b_indices = rox_MultiTexCoord2;")
        lines.append("    vec4 b_weights = rox_MultiTexCoord3;")
        lines.append("    float w_sum = b_weights.x + b_weights.y + b_weights.z + b_weights.w;")
        lines.append("    if (w_sum > 0.001)")
        lines.append("    {")
        lines.append("        vec3 sk_pos = vec3(0.0, 0.0, 0.0);")
        if use_normal_varying:
            lines.append("        vec3 sk_nrm = vec3(0.0, 0.0, 0.0);")
        for k, comp in enumerate(("x", "y", "z", "w")):
            lines.append(f"        if (b_weights.{comp} > 0.0001)")
            lines.append("        {")
            lines.append(f"            int bi_{k} = int(clamp(floor(b_indices.{comp} + 0.5), 0.0, {max_bone_f}));")
            lines.append(
                f"            sk_pos += (bones_pos[bi_{k}] + roxQuatRotate(bones_rot[bi_{k}], local_pos)) * b_weights.{comp};"
            )
            if use_normal_varying:
                lines.append(
                    f"            sk_nrm += roxQuatRotate(bones_rot[bi_{k}], local_nrm) * b_weights.{comp};"
                )
            lines.append("        }")
        lines.append("        local_pos = sk_pos / w_sum;")
        if use_normal_varying:
            lines.append("        local_nrm = sk_nrm;")
        lines.append("    }")

    lines.append("    vec4 view_pos = rox_ModelViewMatrix * vec4(local_pos, 1.0);")
    lines.append("    v_view_pos = view_pos.xyz;")
    if use_normal_varying:
        lines.append("    mat3 normal_mat = transpose(inverse(mat3(rox_ModelViewMatrix)));")
        lines.append("    v_normal = normal_mat * local_nrm;")
    if has_any_sampler:
        lines.append("    v_tc = rox_MultiTexCoord0.xy;")
    if has_vertex_colors:
        lines.append("    v_color = rox_Color;")
    lines.append("    gl_Position = rox_ProjectionMatrix * view_pos;")
    lines.append("}")

    # ---- Fragment stage ----
    lines.append("")
    lines.append("@fragment")
    for _slot_key, sampler_name, _semantic in active_samplers:
        lines.append(f"uniform sampler2D {sampler_name};")
    lines.append("uniform vec4 u_kd;")
    if not spec.unlit:
        if not has_specular_map:
            lines.append("uniform vec4 u_ks;")
        if not has_roughness_map:
            lines.append("uniform vec4 u_ns;")
    lines.append("uniform vec4 u_ke;")
    lines.append("uniform vec4 u_pbr;")
    if has_base_map:
        lines.append("uniform vec4 u_use_tex;")
    lines.append("uniform vec4 u_highlight;")

    if not spec.unlit and has_normal_map:
        lines.append("")
        lines.append("vec3 perturbNormal(vec3 n, vec3 view_pos, vec2 uv, vec3 map_sample)")
        lines.append("{")
        lines.append("    vec3 map_n = map_sample * 2.0 - 1.0;")
        lines.append("    vec3 dp1 = dFdx(view_pos);")
        lines.append("    vec3 dp2 = dFdy(view_pos);")
        lines.append("    vec2 duv1 = dFdx(uv);")
        lines.append("    vec2 duv2 = dFdy(uv);")
        lines.append("    vec3 dp2perp = cross(dp2, n);")
        lines.append("    vec3 dp1perp = cross(n, dp1);")
        lines.append("    vec3 t = dp2perp * duv1.x + dp1perp * duv2.x;")
        lines.append("    vec3 b = dp2perp * duv1.y + dp1perp * duv2.y;")
        lines.append("    float inv_max = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-8));")
        lines.append("    mat3 tbn = mat3(t * inv_max, b * inv_max, n);")
        lines.append("    vec3 res = tbn * map_n;")
        lines.append("    float rlen = dot(res, res);")
        lines.append("    return (rlen > 1e-6) ? (res * inversesqrt(rlen)) : n;")
        lines.append("}")

    lines.append("")
    lines.append("void main()")
    lines.append("{")
    if has_base_map:
        lines.append("    vec4 base_sample = texture2D(base_map, v_tc);")
        lines.append("    vec3 base_color = mix(u_kd.rgb, base_sample.rgb, u_use_tex.x);")
        lines.append("    float alpha = u_pbr.z * mix(1.0, base_sample.a, u_use_tex.x);")
    else:
        lines.append("    vec3 base_color = u_kd.rgb;")
        lines.append("    float alpha = u_pbr.z;")

    if has_alpha_map:
        lines.append("    alpha *= texture2D(alpha_map, v_tc).r;")
    if has_vertex_colors:
        lines.append("    base_color *= v_color.rgb;")
        lines.append("    alpha *= v_color.a;")

    if spec.alpha_cutoff > 0.0 or has_alpha_map:
        lines.append("    if (u_pbr.w > 0.001 && alpha < u_pbr.w)")
        lines.append("        discard;")

    if has_emissive_map:
        lines.append("    vec3 emissive = texture2D(emissive_map, v_tc).rgb * u_ke.w;")
    else:
        lines.append("    vec3 emissive = u_ke.rgb * u_ke.w;")

    lines.append("    vec3 view_dir = normalize(-v_view_pos);")
    if spec.unlit:
        lines.append("    vec3 out_color = base_color + emissive;")
    else:
        if use_normal_varying:
            lines.append("    vec3 N = v_normal;")
            lines.append("    float n_len_sq = dot(N, N);")
            lines.append("    if (n_len_sq > 1e-6)")
            lines.append("    {")
            lines.append("        N = N * inversesqrt(n_len_sq);")
            lines.append("    }")
            lines.append("    else")
            lines.append("    {")
            lines.append("        vec3 face_n = cross(dFdx(v_view_pos), dFdy(v_view_pos));")
            lines.append("        float f_len_sq = dot(face_n, face_n);")
            lines.append("        N = (f_len_sq > 1e-12) ? (face_n * inversesqrt(f_len_sq)) : vec3(0.0, 0.0, 1.0);")
            lines.append("    }")
        else:
            lines.append("    vec3 face_n = cross(dFdx(v_view_pos), dFdy(v_view_pos));")
            lines.append("    float f_len_sq = dot(face_n, face_n);")
            lines.append("    vec3 N = (f_len_sq > 1e-12) ? (face_n * inversesqrt(f_len_sq)) : vec3(0.0, 0.0, 1.0);")

        lines.append("    if (!gl_FrontFacing)")
        lines.append("        N = -N;")

        if has_normal_map:
            lines.append("    N = perturbNormal(N, v_view_pos, v_tc, texture2D(normal_map, v_tc).xyz);")

        if has_metallic_map:
            lines.append("    float metallic = clamp(texture2D(metallic_map, v_tc).r, 0.0, 1.0);")
        else:
            lines.append("    float metallic = clamp(u_pbr.x, 0.0, 1.0);")

        if has_roughness_map:
            lines.append("    float roughness = clamp(texture2D(roughness_map, v_tc).r, 0.0, 1.0);")
            lines.append("    float shininess = max(4.0, (1.0 - roughness) * (1.0 - roughness) * 128.0);")
        else:
            lines.append("    float roughness = clamp(u_pbr.y, 0.0, 1.0);")
            lines.append("    float shininess = clamp(u_ns.x, 4.0, 128.0);")

        if has_specular_map:
            lines.append("    vec3 spec_base = texture2D(specular_map, v_tc).rgb;")
        else:
            lines.append("    vec3 spec_base = max(u_ks.rgb, vec3(0.08));")

        lines.append("    vec3 diffuse_color = base_color * (1.0 - metallic * 0.75);")
        lines.append("    vec3 spec_color = mix(spec_base, base_color, metallic);")
        lines.append("    vec3 key_dir = normalize(vec3(0.6, 0.8, 1.0));")
        lines.append("    vec3 fill_dir = normalize(vec3(-0.7, -0.3, 0.4));")
        lines.append("    float key_diff = max(dot(N, key_dir), 0.0);")
        lines.append("    float fill_diff = max(dot(N, fill_dir), 0.0);")
        lines.append("    vec3 half_vec = normalize(key_dir + view_dir);")
        lines.append("    float spec = (key_diff > 0.0) ? pow(max(dot(N, half_vec), 0.0), shininess) : 0.0;")
        lines.append("    float spec_strength = mix(0.45, 0.10, roughness);")
        lines.append("    vec3 ambient = diffuse_color * 0.25;")
        lines.append("    vec3 diffuse = diffuse_color * (key_diff * 0.75 + fill_diff * 0.20);")
        lines.append("    vec3 specular = spec_color * spec * spec_strength;")
        lines.append("    vec3 out_color = ambient + diffuse + specular + emissive;")

    lines.append("    if (u_highlight.w > 0.001)")
    lines.append("    {")
    if spec.unlit:
        lines.append("        float hl_blend = clamp(u_highlight.w * 0.65, 0.0, 0.85);")
    else:
        lines.append("        float rim = pow(1.0 - max(dot(N, view_dir), 0.0), 2.0);")
        lines.append("        float hl_blend = clamp(u_highlight.w * (0.45 + 0.55 * rim), 0.0, 0.85);")
    lines.append("        out_color = mix(out_color, u_highlight.rgb, hl_blend);")
    lines.append("    }")
    lines.append("    rox_FragColor = vec4(out_color, alpha);")
    lines.append("}")
    lines.append("")
    return "\n".join(lines)


def generate_material_txt(shader_resource_path, backface_cull=False):
    """Generate a companion Rox-Engine material definition (.txt) referencing a .rsh shader.

    Omits blend= intentionally because RoxStringConvert::blendModeFromString lowercases input
    before comparing against uppercase mode names, which turns blend strings into additive ONE:ONE.
    """
    lines = [
        '@pass "default"',
        f'shader="{shader_resource_path}"',
        "zwrite=true",
        "depth_test=true",
    ]
    if backface_cull:
        lines.append('cull="ccw"')
    lines.append("")
    return "\n".join(lines)


def _resolve_active_material_and_mesh(context):
    active = getattr(context, "active_object", None)
    mesh_obj = None
    bmat = None

    if active is not None and getattr(active, "type", None) == "MESH":
        mesh_obj = active
        bmat = getattr(active, "active_material", None)
        if bmat is None:
            for m in getattr(active.data, "materials", ()) or ():
                if m is not None:
                    bmat = m
                    break

    if bmat is None:
        for obj in getattr(context, "selected_objects", ()) or ():
            if getattr(obj, "type", None) != "MESH":
                continue
            cand = getattr(obj, "active_material", None)
            if cand is None:
                for m in getattr(obj.data, "materials", ()) or ():
                    if m is not None:
                        cand = m
                        break
            if cand is not None:
                mesh_obj = obj
                bmat = cand
                break
            if mesh_obj is None:
                mesh_obj = obj

    return bmat, mesh_obj


def export_single_rsh(
    context,
    filepath,
    shader_lighting="LIT",
    texture_semantics="AUTO",
    texture_path_prefix="",
    export_textures=True,
    convert_textures_to_tga=True,
    export_material_txt=False,
    include_skinning=True,
    material_file="default.txt",
):
    """Export the active material as a standalone Rox-Engine .rsh shader (plus optional .txt/textures)."""
    bmat, mesh_obj = _resolve_active_material_and_mesh(context)
    semantic_map = resolve_texture_semantics(texture_semantics, material_file)
    spec = extract_material_shader_spec(
        bmat,
        semantic_map=semantic_map,
        texture_path_prefix=texture_path_prefix,
        lighting_mode=shader_lighting,
        mat_name=bmat.name if bmat is not None else "default",
    )

    out_dir = os.path.dirname(os.path.abspath(filepath))
    if out_dir and not os.path.isdir(out_dir):
        os.makedirs(out_dir, exist_ok=True)

    result = RshExportResult(filepath=filepath, material_name=spec.name)

    if export_textures and spec.textures:
        result.texture_count = export_material_textures(
            spec.textures.values(),
            base_export_dir=out_dir,
            texture_path_prefix=texture_path_prefix,
            convert_to_tga=convert_textures_to_tga,
            warnings=result.warnings,
        )

    has_uvs = True
    has_normals = True
    has_vertex_colors = False
    bone_count = 0

    if mesh_obj is not None and getattr(mesh_obj, "data", None) is not None:
        me = mesh_obj.data
        uv_layers = getattr(me, "uv_layers", None)
        has_uvs = bool(uv_layers is not None and len(uv_layers) > 0)
        color_attrs = getattr(me, "color_attributes", None)
        vcols = getattr(me, "vertex_colors", None)
        has_vertex_colors = bool(
            (color_attrs is not None and len(color_attrs) > 0) or (vcols is not None and len(vcols) > 0)
        )
        if include_skinning:
            arm = find_armature_for_mesh(mesh_obj)
            if arm is not None and getattr(arm, "data", None) is not None:
                bone_count = len(getattr(arm.data, "bones", ()))

    if not has_uvs and spec.textures:
        result.warnings.append(
            f"Material '{spec.name}' has textures, but mesh '{mesh_obj.name}' has no UVs; "
            "omitting samplers from .rsh."
        )

    rsh_source = generate_rsh_source(
        spec,
        has_uvs=has_uvs,
        has_normals=has_normals,
        has_vertex_colors=has_vertex_colors,
        bone_count=bone_count,
    )
    with open(filepath, "w", encoding="utf-8", newline="\n") as f:
        f.write(rsh_source)

    if export_material_txt:
        stem = os.path.splitext(filepath)[0]
        txt_path = f"{stem}.txt"
        shader_basename = os.path.basename(filepath)
        txt_source = generate_material_txt(shader_basename, backface_cull=spec.backface_cull)
        with open(txt_path, "w", encoding="utf-8", newline="\n") as f:
            f.write(txt_source)
        result.material_txt_path = txt_path

    print(
        f"Exported Rox-Engine shader: {filepath} "
        f"(material='{spec.name}', textures={result.texture_count}, bones={bone_count})"
    )
    return result
