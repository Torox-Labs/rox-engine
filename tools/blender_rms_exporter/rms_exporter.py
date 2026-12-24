# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

from dataclasses import dataclass, field
import os

import bpy
from mathutils import Matrix

from .rox.rox_rms import (
    ATTR_COLOR,
    ATTR_NORMAL,
    ATTR_POS,
    ATTR_TC0,
    RmsMesh,
)
from .rox_utils import (
    find_armature_for_mesh,
    join_resource_path,
    matrix_to_rox_pos_rot,
    normalize_vec3,
    sanitize_filename,
    to_rox_dir,
    to_rox_pos,
)
from .rsh_exporter import (
    MaterialShaderSpec,
    export_material_textures,
    extract_material_shader_spec,
    generate_material_txt,
    generate_rsh_source,
    resolve_texture_semantics,
)


@dataclass
class ExportResult:
    filepath: str
    vertex_count: int = 0
    index_count: int = 0
    group_count: int = 0
    material_count: int = 0
    joint_count: int = 0
    shader_count: int = 0
    material_txt_count: int = 0
    texture_count: int = 0
    shader_files: list = field(default_factory=list)
    warnings: list = field(default_factory=list)


_SKIP_CUSTOM_PROP_PREFIXES = ("_",)
_SKIP_CUSTOM_PROP_NAMES = frozenset({"cycles", "cycles_visibility", "rna_type"})


def _extract_material_custom_props(blender_mat):
    """Extract custom properties (e.g. rox_material, rox_shader, rox_blend, rox_cull, rox_zwrite)."""
    str_params = []
    vec_params = []
    int_params = []
    if blender_mat is None or not hasattr(blender_mat, "keys"):
        return str_params, vec_params, int_params

    for key in blender_mat.keys():
        if key in _SKIP_CUSTOM_PROP_NAMES or any(key.startswith(p) for p in _SKIP_CUSTOM_PROP_PREFIXES):
            continue
        try:
            val = blender_mat[key]
        except Exception:
            continue

        if isinstance(val, str):
            str_params.append(RmsMesh.RmsParam(key, val))
        elif isinstance(val, bool):
            int_params.append(RmsMesh.RmsIntParam(key, 1 if val else 0))
        elif isinstance(val, int):
            int_params.append(RmsMesh.RmsIntParam(key, val))
        elif isinstance(val, float):
            vec_params.append(RmsMesh.RmsVecParam(key, val, 0.0, 0.0, 0.0))
        elif hasattr(val, "__len__") and not isinstance(val, (bytes, bytearray, dict)):
            try:
                nums = [float(x) for x in val]
            except (TypeError, ValueError):
                continue
            if 1 <= len(nums) <= 4:
                padded = nums + [0.0] * (4 - len(nums))
                vec_params.append(RmsMesh.RmsVecParam(key, padded[0], padded[1], padded[2], padded[3]))

    return str_params, vec_params, int_params


def _get_uv_value(uv_layer, loop_idx):
    """Read UV coordinate safely across Blender 3.5+, 4.x, and 5.x."""
    if hasattr(uv_layer, "uv") and len(uv_layer.uv) > loop_idx:
        uv = uv_layer.uv[loop_idx].vector
        return float(uv[0]), float(uv[1])
    uv = uv_layer.data[loop_idx].uv
    return float(uv[0]), float(uv[1])


def _get_loop_normal(me, loop_idx, vert_idx):
    """Read split/corner normal safely in Blender 4.1+ / 5.x without deprecated calc_normals_split()."""
    if hasattr(me, "corner_normals") and len(me.corner_normals) > loop_idx:
        return me.corner_normals[loop_idx].vector
    return me.vertices[vert_idx].normal


def _get_active_color_layer(me):
    """Return (layer, domain) for the mesh's active color attribute or legacy vertex_colors."""
    color_attrs = getattr(me, "color_attributes", None)
    if color_attrs is not None and len(color_attrs) > 0:
        attr = getattr(color_attrs, "active_color", None)
        if attr is None:
            idx = getattr(color_attrs, "render_color_index", -1)
            if 0 <= idx < len(color_attrs):
                attr = color_attrs[idx]
        if attr is None:
            attr = color_attrs[0]
        domain = getattr(attr, "domain", "CORNER")
        if domain in ("POINT", "CORNER") and len(attr.data) > 0:
            return attr, domain

    vcols = getattr(me, "vertex_colors", None)
    if vcols is not None and len(vcols) > 0:
        layer = getattr(vcols, "active", None) or vcols[0]
        if len(layer.data) > 0:
            return layer, "CORNER"

    return None, None


def _read_color_rgba(color_layer, domain, loop_idx, vert_idx):
    idx = vert_idx if domain == "POINT" else loop_idx
    col = color_layer.data[idx].color
    if len(col) >= 4:
        return float(col[0]), float(col[1]), float(col[2]), float(col[3])
    if len(col) == 3:
        return float(col[0]), float(col[1]), float(col[2]), 1.0
    return 1.0, 1.0, 1.0, 1.0


def _collect_armature_joints(arm_obj, scale=1.0, convert_y_up=True):
    """Build RmsJoint list (sorted parent-before-child) and bone_name -> index map."""
    arm_data = arm_obj.data
    arm_world = arm_obj.matrix_world.copy()
    joints = []
    name_to_raw_idx = {}

    for bone in arm_data.bones:
        joint = RmsMesh.RmsJoint()
        joint.name = bone.name
        bone_world = arm_world @ bone.matrix_local
        pos, rot = matrix_to_rox_pos_rot(bone_world, Matrix, scale=scale, convert_y_up=convert_y_up)
        joint.pos.from_xyz(pos[0], pos[1], pos[2])
        joint.rot.v.from_xyz(rot[0], rot[1], rot[2])
        joint.rot.w = rot[3]
        joint.parent = -1
        name_to_raw_idx[bone.name] = len(joints)
        joints.append(joint)

    for i, bone in enumerate(arm_data.bones):
        if bone.parent is not None:
            joints[i].parent = name_to_raw_idx.get(bone.parent.name, -1)

    tmp = RmsMesh()
    tmp.joints = joints
    tmp.sort_joints()
    bone_map = {j.name: idx for idx, j in enumerate(tmp.joints)}
    return tmp.joints, bone_map


def _get_vertex_skinning(vert, vertex_groups, bone_map):
    """Return (idx0..3, weight0..3) normalized for the strongest 4 bone influences."""
    pairs = []
    for g in getattr(vert, "groups", ()):
        w = float(g.weight)
        if w < 0.001:
            continue
        gi = int(g.group)
        if 0 <= gi < len(vertex_groups):
            bone_idx = bone_map.get(vertex_groups[gi].name)
            if bone_idx is not None:
                pairs.append((bone_idx, w))

    if not pairs:
        return (0.0, 0.0, 0.0, 0.0), (0.0, 0.0, 0.0, 0.0)

    pairs.sort(key=lambda item: item[1], reverse=True)
    pairs = pairs[:4]
    total = sum(w for _, w in pairs)
    if total <= 0.001:
        return (0.0, 0.0, 0.0, 0.0), (0.0, 0.0, 0.0, 0.0)

    idxs = [float(bi) for bi, _ in pairs] + [0.0] * (4 - len(pairs))
    weights = [w / total for _, w in pairs] + [0.0] * (4 - len(pairs))
    return tuple(idxs), tuple(weights)


def _acquire_mesh(obj, depsgraph, apply_modifiers):
    if apply_modifiers:
        eval_obj = obj.evaluated_get(depsgraph)
        me = eval_obj.to_mesh(preserve_all_data_layers=True, depsgraph=depsgraph)
        return eval_obj, me, True
    return obj, obj.data, False


def _release_mesh(eval_obj, is_temp):
    if is_temp:
        eval_obj.to_mesh_clear()


def _gather_mesh_objects(context, use_selection=False, use_visible=False):
    objects = context.selected_objects if use_selection else context.scene.objects
    result = []
    for obj in objects:
        if obj.type != "MESH":
            continue
        if use_visible:
            if getattr(obj, "hide_viewport", False):
                continue
            if hasattr(obj, "visible_get") and not obj.visible_get():
                continue
        result.append(obj)
    return result


def export_rms(
    context,
    filepath,
    use_selection=False,
    use_visible=False,
    apply_modifiers=True,
    scale=1.0,
    convert_y_up=True,
    export_normals=True,
    export_uvs=True,
    tc1_as_tc0_zw=True,
    export_colors=True,
    export_skeleton=True,
    export_materials=True,
    material_file="default.txt",
    texture_semantics="AUTO",
    texture_path_prefix="",
    export_bsdf_params=True,
    export_custom_props=True,
    create_indices=True,
    rms_version=2,
    shader_export_mode="PER_MATERIAL",
    prefix_shader_names=True,
    shader_subdir="",
    shader_lighting="LIT",
    export_material_txt=False,
    export_textures=True,
    convert_textures_to_tga=True,
):
    if scale <= 0.0:
        raise ValueError("Scale must be greater than zero.")
    if rms_version not in (1, 2):
        raise ValueError(f"Unsupported .rms version: {rms_version}")
    shader_mode = (shader_export_mode or "NONE").upper()
    if shader_mode not in ("PER_MATERIAL", "SHARED", "NONE"):
        raise ValueError(f"Unsupported shader_export_mode: {shader_export_mode}")

    result = ExportResult(filepath=filepath)
    mesh = RmsMesh()
    depsgraph = context.evaluated_depsgraph_get()
    mesh_objects = _gather_mesh_objects(context, use_selection=use_selection, use_visible=use_visible)

    if not mesh_objects:
        raise ValueError("No mesh objects found to export.")

    # Pass 1: inspect evaluated meshes that actually contain triangles so vertex layout matches every group
    valid_objects = []
    tc_count = 0
    has_any_colors = False
    target_armature = None
    bone_map = {}

    for obj in mesh_objects:
        eval_obj, me, is_temp = _acquire_mesh(obj, depsgraph, apply_modifiers)
        try:
            if me is None:
                continue
            me.calc_loop_triangles()
            if not me.loop_triangles:
                continue

            if export_uvs:
                uv_len = min(len(me.uv_layers), 2)
                if uv_len > tc_count:
                    tc_count = uv_len

            if export_colors:
                color_layer, _domain = _get_active_color_layer(me)
                if color_layer is not None:
                    has_any_colors = True

            arm = find_armature_for_mesh(obj) if export_skeleton else None
            if arm is not None:
                if target_armature is None:
                    target_armature = arm
                elif arm is not target_armature:
                    result.warnings.append(
                        f"Object '{obj.name}' references armature '{arm.name}', "
                        f"but primary armature is '{target_armature.name}'; skipping its extra skeleton."
                    )
                    arm = None

            valid_objects.append((obj, arm))
        finally:
            _release_mesh(eval_obj, is_temp)

    if not valid_objects:
        raise ValueError("Selected mesh objects contain no triangles to export.")

    if target_armature is not None and export_skeleton:
        mesh.joints, bone_map = _collect_armature_joints(
            target_armature, scale=scale, convert_y_up=convert_y_up
        )

    need_skinning = bool(mesh.joints)
    blender_materials = {}

    # Pass 2: emit vertex data and groups with consistent attribute stride
    for obj, arm in valid_objects:
        eval_obj, me, is_temp = _acquire_mesh(obj, depsgraph, apply_modifiers)
        try:
            me.calc_loop_triangles()
            if not me.loop_triangles:
                continue

            uv_layers = me.uv_layers if export_uvs else ()
            has_tc = tc_count >= 1 and len(uv_layers) >= 1
            has_tc2 = tc_count >= 2 and len(uv_layers) >= 2
            color_layer, color_domain = _get_active_color_layer(me) if has_any_colors else (None, None)
            use_skin = need_skinning and arm is target_armature and len(getattr(obj, "vertex_groups", ())) > 0
            vertex_groups = obj.vertex_groups if use_skin else ()

            matrix = eval_obj.matrix_world.copy()
            normal_matrix = matrix.to_3x3().inverted_safe().transposed()
            flip_winding = matrix.determinant() < 0.0

            tris_by_mat = {}
            for tri in me.loop_triangles:
                tris_by_mat.setdefault(tri.material_index, []).append(tri)

            mats = me.materials
            for slot_idx, tris in tris_by_mat.items():
                bmat = mats[slot_idx] if (mats and 0 <= slot_idx < len(mats)) else None
                mat_name = bmat.name if bmat is not None else "default"
                if export_materials:
                    mat_idx = mesh.add_material(mat_name)
                    if mat_name not in blender_materials and bmat is not None:
                        blender_materials[mat_name] = bmat
                else:
                    mat_idx = 0

                group = RmsMesh.RmsGroup()
                group.name = obj.name if len(tris_by_mat) == 1 else f"{obj.name}_{mat_name}"
                group.mat_idx = mat_idx
                group.offset = mesh.vcount

                for tri in tris:
                    loops = tri.loops
                    loop_order = (loops[0], loops[2], loops[1]) if flip_winding else (loops[0], loops[1], loops[2])
                    for loop_idx in loop_order:
                        vi = me.loops[loop_idx].vertex_index
                        vert = me.vertices[vi]

                        # Position
                        v_world = matrix @ vert.co
                        px, py, pz = to_rox_pos(v_world, scale=scale, convert_y_up=convert_y_up)
                        mesh.verts_data.extend((px, py, pz))

                        # UV0 / UV1
                        if tc_count >= 1:
                            if has_tc:
                                mesh.verts_data.extend(_get_uv_value(uv_layers[0], loop_idx))
                            else:
                                mesh.verts_data.extend((0.0, 0.0))
                        if tc_count >= 2:
                            if has_tc2:
                                mesh.verts_data.extend(_get_uv_value(uv_layers[1], loop_idx))
                            else:
                                mesh.verts_data.extend((0.0, 0.0))

                        # Normal
                        if export_normals:
                            n_world = normal_matrix @ _get_loop_normal(me, loop_idx, vi)
                            nx, ny, nz = normalize_vec3(to_rox_dir(n_world, convert_y_up=convert_y_up))
                            mesh.verts_data.extend((nx, ny, nz))

                        # Vertex Color
                        if has_any_colors:
                            if color_layer is not None:
                                mesh.verts_data.extend(_read_color_rgba(color_layer, color_domain, loop_idx, vi))
                            else:
                                mesh.verts_data.extend((1.0, 1.0, 1.0, 1.0))

                        # Skinning weights (bone_idx, bone_weight)
                        if need_skinning:
                            if use_skin:
                                b_idxs, b_weights = _get_vertex_skinning(vert, vertex_groups, bone_map)
                                mesh.verts_data.extend(b_idxs)
                                mesh.verts_data.extend(b_weights)
                            else:
                                mesh.verts_data.extend((0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0))

                    mesh.vcount += 3

                group.count = mesh.vcount - group.offset
                mesh.groups.append(group)
        finally:
            _release_mesh(eval_obj, is_temp)

    # Declare vertex attribute layout in exact interleaved order
    mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_POS, 3, "pos"))

    if tc_count > 0:
        if tc_count > 1 and tc1_as_tc0_zw:
            mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0, 4, "tc0_tc1"))
        else:
            mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0, 2, "tc0"))
            if tc_count > 1:
                mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0 + 1, 2, "tc1"))

    if export_normals:
        mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_NORMAL, 3, "normal"))

    if has_any_colors:
        mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_COLOR, 4, "color"))

    if need_skinning:
        mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0 + 2, 4, "bone_idx"))
        mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0 + 3, 4, "bone_weight"))

    out_dir = os.path.dirname(os.path.abspath(filepath))
    if out_dir and not os.path.isdir(out_dir):
        os.makedirs(out_dir, exist_ok=True)
    mesh_stem = sanitize_filename(os.path.splitext(os.path.basename(filepath))[0], fallback="mesh")

    # Populate materials, export textures, and generate .rsh / .txt files
    if export_materials:
        semantic_map = resolve_texture_semantics(texture_semantics, material_file)
        shader_subdir_norm = join_resource_path(shader_subdir, "").rstrip("/")
        shader_out_dir = os.path.join(out_dir, *shader_subdir_norm.split("/")) if shader_subdir_norm else out_dir
        exported_tex_cache = {}
        used_shader_stems = set()
        no_uv_tex_warned = False
        mat_entries = []

        for m in mesh.materials:
            bmat = blender_materials.get(m.name)
            has_rox_material = False
            has_rox_shader = False
            has_rox_zwrite = False
            has_rox_cull = False

            if bmat is not None and export_custom_props:
                str_props, vec_props, int_props = _extract_material_custom_props(bmat)
                for p in str_props:
                    if p.name == "rox_material":
                        if not p.value.strip():
                            continue
                        has_rox_material = True
                    elif p.name == "rox_shader":
                        if not p.value.strip():
                            continue
                        has_rox_shader = True
                    elif p.name == "rox_zwrite":
                        has_rox_zwrite = True
                    elif p.name == "rox_cull":
                        has_rox_cull = True
                    m.params.append(p)
                m.vec_params.extend(vec_props)
                m.int_params.extend(int_props)

            spec = extract_material_shader_spec(
                bmat,
                semantic_map=semantic_map,
                texture_path_prefix=texture_path_prefix,
                lighting_mode=shader_lighting,
                mat_name=m.name,
            )

            if export_textures and spec.textures:
                result.texture_count += export_material_textures(
                    spec.textures.values(),
                    base_export_dir=out_dir,
                    texture_path_prefix=texture_path_prefix,
                    convert_to_tga=convert_textures_to_tga,
                    exported_cache=exported_tex_cache,
                    warnings=result.warnings,
                )

            for slot in spec.textures.values():
                m.textures.append(RmsMesh.RmsParam(slot.semantic, slot.filename))

            if tc_count == 0 and spec.textures and shader_mode != "NONE" and not no_uv_tex_warned:
                result.warnings.append(
                    "One or more materials reference textures, but exported meshes have no UVs; "
                    "omitting samplers from generated .rsh shaders."
                )
                no_uv_tex_warned = True

            if export_bsdf_params and bmat is not None:
                has_diffuse_tex = "diffuse" in spec.textures
                existing_vec_names = {p.name for p in m.vec_params}
                bsdf_vecs = (
                    RmsMesh.RmsVecParam("Kd", *spec.base_color),
                    RmsMesh.RmsVecParam("Ks", spec.specular, spec.specular, spec.specular, 1.0),
                    RmsMesh.RmsVecParam("Ns", spec.shininess, 0.0, 0.0, 0.0),
                    RmsMesh.RmsVecParam("Ke", *spec.emission_color, spec.emission_strength),
                    RmsMesh.RmsVecParam("Pbr", spec.metallic, spec.roughness, spec.alpha, spec.alpha_cutoff),
                    RmsMesh.RmsVecParam("d", spec.alpha, 0.0, 0.0, 0.0),
                    RmsMesh.RmsVecParam("use_tex", 1.0 if has_diffuse_tex else 0.0, 0.0, 0.0, 0.0),
                )
                for vp in bsdf_vecs:
                    if vp.name not in existing_vec_names:
                        m.vec_params.append(vp)

            mat_entries.append((m, bmat, spec, has_rox_material, has_rox_shader, has_rox_zwrite, has_rox_cull))

        if shader_mode == "PER_MATERIAL":
            for m, _bmat, spec, has_rm, has_rs, has_zw, has_cull in mat_entries:
                if has_rm or has_rs:
                    continue

                mat_safe = sanitize_filename(m.name, fallback="default")
                base_stem = f"{mesh_stem}_{mat_safe}" if prefix_shader_names else mat_safe
                stem = base_stem
                suffix = 2
                while stem in used_shader_stems:
                    stem = f"{base_stem}_{suffix}"
                    suffix += 1
                used_shader_stems.add(stem)

                os.makedirs(shader_out_dir, exist_ok=True)
                shader_filename = f"{stem}.rsh"
                shader_abs = os.path.join(shader_out_dir, shader_filename)
                shader_rel = join_resource_path(shader_subdir_norm, shader_filename)
                rsh_src = generate_rsh_source(
                    spec,
                    has_uvs=(tc_count > 0),
                    has_normals=export_normals,
                    has_vertex_colors=has_any_colors,
                    bone_count=len(mesh.joints),
                )
                with open(shader_abs, "w", encoding="utf-8", newline="\n") as f:
                    f.write(rsh_src)
                result.shader_count += 1
                result.shader_files.append(shader_abs)

                if export_material_txt:
                    txt_filename = f"{stem}.txt"
                    txt_abs = os.path.join(shader_out_dir, txt_filename)
                    txt_rel = join_resource_path(shader_subdir_norm, txt_filename)
                    txt_src = generate_material_txt(shader_filename, backface_cull=spec.backface_cull)
                    with open(txt_abs, "w", encoding="utf-8", newline="\n") as f:
                        f.write(txt_src)
                    result.material_txt_count += 1
                    m.params.insert(0, RmsMesh.RmsParam("rox_material", txt_rel))
                else:
                    m.params.insert(0, RmsMesh.RmsParam("rox_shader", shader_rel))
                    if not has_zw:
                        m.params.append(RmsMesh.RmsParam("rox_zwrite", "true"))
                    if spec.backface_cull and not has_cull:
                        m.params.append(RmsMesh.RmsParam("rox_cull", "ccw"))

        elif shader_mode == "SHARED":
            targets = [e for e in mat_entries if not e[3] and not e[4]]
            if targets:
                diffuse_flags = ["diffuse" in e[2].textures for e in targets]
                has_any_diffuse = any(diffuse_flags)
                if has_any_diffuse and not all(diffuse_flags):
                    result.warnings.append(
                        "SHARED shader mode with mixed textured and untextured materials: "
                        "the shared .rsh declares 'base_map', so untextured materials may show a missing-texture warning."
                    )

                os.makedirs(shader_out_dir, exist_ok=True)
                shader_filename = f"{mesh_stem}.rsh"
                shader_abs = os.path.join(shader_out_dir, shader_filename)
                shader_rel = join_resource_path(shader_subdir_norm, shader_filename)
                shared_spec = MaterialShaderSpec(
                    name=mesh_stem,
                    unlit=((shader_lighting or "LIT").upper() == "UNLIT"),
                )
                rsh_src = generate_rsh_source(
                    shared_spec,
                    has_uvs=(tc_count > 0),
                    has_normals=export_normals,
                    has_vertex_colors=has_any_colors,
                    bone_count=len(mesh.joints),
                    force_diffuse_sampler=(semantic_map["diffuse"] if has_any_diffuse else None),
                )
                with open(shader_abs, "w", encoding="utf-8", newline="\n") as f:
                    f.write(rsh_src)
                result.shader_count += 1
                result.shader_files.append(shader_abs)

                txt_rel = ""
                if export_material_txt:
                    txt_filename = f"{mesh_stem}.txt"
                    txt_abs = os.path.join(shader_out_dir, txt_filename)
                    txt_rel = join_resource_path(shader_subdir_norm, txt_filename)
                    all_cull = all(e[2].backface_cull for e in targets)
                    txt_src = generate_material_txt(shader_filename, backface_cull=all_cull)
                    with open(txt_abs, "w", encoding="utf-8", newline="\n") as f:
                        f.write(txt_src)
                    result.material_txt_count += 1

                for m, _bmat, spec, _has_rm, _has_rs, has_zw, has_cull in targets:
                    if export_material_txt:
                        m.params.insert(0, RmsMesh.RmsParam("rox_material", txt_rel))
                    else:
                        m.params.insert(0, RmsMesh.RmsParam("rox_shader", shader_rel))
                        if not has_zw:
                            m.params.append(RmsMesh.RmsParam("rox_zwrite", "true"))
                        if spec.backface_cull and not has_cull:
                            m.params.append(RmsMesh.RmsParam("rox_cull", "ccw"))

        else:  # NONE
            for m, _bmat, _spec, has_rm, _has_rs, _has_zw, _has_cull in mat_entries:
                if not has_rm and material_file:
                    m.params.insert(0, RmsMesh.RmsParam("rox_material", material_file))

    if create_indices:
        mesh.create_indices()

    mesh.write(filepath, version=rms_version)

    result.vertex_count = mesh.vcount
    result.index_count = len(mesh.indices)
    result.group_count = len(mesh.groups)
    result.material_count = len(mesh.materials)
    result.joint_count = len(mesh.joints)

    print(
        f"Exported Rox-Engine mesh: {filepath} "
        f"({result.vertex_count} verts, {result.index_count} indices, "
        f"{result.group_count} groups, {result.material_count} materials, "
        f"{result.joint_count} joints, {result.shader_count} shaders, "
        f"{result.texture_count} textures)"
    )
    return result
