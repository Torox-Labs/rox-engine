# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

import os
import sys

# Allow importing sibling `rox` package when installed directly from rox-engine/tools/
_tools_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _tools_dir not in sys.path and os.path.isdir(os.path.join(_tools_dir, "rox")):
    sys.path.insert(0, _tools_dir)

import bpy
from rox.rox_rms import ATTR_NORMAL, ATTR_POS, ATTR_TC0, RmsMesh


def _find_image_node_upstream(socket, visited=None):
    """Walk upstream through shader nodes (e.g. Normal Map, Bump, Mix) to find a TEX_IMAGE node."""
    if visited is None:
        visited = set()
    if not socket or not socket.is_linked:
        return None

    for link in socket.links:
        node = link.from_node
        if node in visited:
            continue
        visited.add(node)
        if node.type == "TEX_IMAGE" and getattr(node, "image", None):
            return node
        for inp in node.inputs:
            found = _find_image_node_upstream(inp, visited)
            if found is not None:
                return found
    return None


def _extract_material_textures(blender_mat):
    """Extract texture semantics from Blender 4.x/5.x Principled BSDF or generic shader node trees."""
    textures = []
    if not blender_mat or not getattr(blender_mat, "node_tree", None):
        return textures

    seen = set()

    def add_tex(semantic, image):
        if not image or not image.filepath:
            return
        filename = bpy.path.basename(image.filepath)
        if filename and (semantic, filename) not in seen:
            seen.add((semantic, filename))
            textures.append(RmsMesh.RmsParam(semantic, filename))

    # First check Principled BSDF inputs (covers Blender 4.0-5.x socket names, including through Normal Map / Bump nodes)
    bsdf_socket_map = (
        ("Base Color", "diffuse"),
        ("Normal", "bump"),
        ("Specular IOR Level", "specular"),
        ("Specular", "specular"),
        ("Roughness", "specular"),
        ("Emission Color", "emissive"),
    )
    for node in blender_mat.node_tree.nodes:
        if node.type == "BSDF_PRINCIPLED":
            for socket_name, semantic in bsdf_socket_map:
                sock = node.inputs.get(socket_name)
                img_node = _find_image_node_upstream(sock) if sock is not None else None
                if img_node is not None:
                    add_tex(semantic, img_node.image)

    # Fallback: scan any remaining TEX_IMAGE nodes directly
    if not textures:
        for node in blender_mat.node_tree.nodes:
            if node.type == "TEX_IMAGE" and getattr(node, "image", None):
                add_tex("diffuse", node.image)

    return textures


def _get_uv_value(uv_layer, loop_idx):
    """Read UV coordinate safely across Blender 3.5+, 4.x, and 5.x."""
    if hasattr(uv_layer, "uv") and len(uv_layer.uv) > loop_idx:
        uv = uv_layer.uv[loop_idx].vector
        return uv[0], uv[1]
    uv = uv_layer.data[loop_idx].uv
    return uv[0], uv[1]


def _get_loop_normal(me, loop_idx, vert_idx):
    """Read split/corner normal safely in Blender 4.1+ / 5.x without deprecated calc_normals_split()."""
    if hasattr(me, "corner_normals") and len(me.corner_normals) > loop_idx:
        return me.corner_normals[loop_idx].vector
    return me.vertices[vert_idx].normal


def export_rms(context, filepath, use_selection=False, tc1_as_tc0_zw=True, material_file="default.txt"):
    mesh = RmsMesh()
    depsgraph = context.evaluated_depsgraph_get()

    objects = context.selected_objects if use_selection else context.scene.objects
    mesh_objects = [obj for obj in objects if obj.type == "MESH"]

    tc_count = 0
    for obj in mesh_objects:
        mesh_tc_count = len(obj.data.uv_layers)
        if mesh_tc_count > tc_count:
            tc_count = mesh_tc_count

    blender_materials = {}

    for obj in mesh_objects:
        eval_obj = obj.evaluated_get(depsgraph)
        me = eval_obj.to_mesh(preserve_all_data_layers=True, depsgraph=depsgraph)
        try:
            me.calc_loop_triangles()
            if not me.loop_triangles:
                continue

            uv_layers = me.uv_layers
            has_tc = len(uv_layers) > 0
            has_tc2 = len(uv_layers) > 1
            blank_tc = tc_count > 0 and not has_tc
            blank_tc2 = tc_count > 1 and not has_tc2

            matrix = eval_obj.matrix_world.copy()
            normal_matrix = matrix.to_3x3().inverted_safe().transposed()

            # Group triangles by material slot so multi-material meshes export cleanly
            tris_by_mat = {}
            for tri in me.loop_triangles:
                tris_by_mat.setdefault(tri.material_index, []).append(tri)

            mats = me.materials
            for slot_idx, tris in tris_by_mat.items():
                bmat = mats[slot_idx] if (mats and slot_idx < len(mats)) else None
                mat_name = bmat.name if bmat is not None else "default"
                mat_idx = mesh.add_material(mat_name)
                if mat_name not in blender_materials and bmat is not None:
                    blender_materials[mat_name] = bmat

                group = RmsMesh.RmsGroup()
                group.name = obj.name if len(tris_by_mat) == 1 else f"{obj.name}_{mat_name}"
                group.mat_idx = mat_idx
                group.offset = mesh.vcount

                for tri in tris:
                    for loop_idx in tri.loops:
                        vi = me.loops[loop_idx].vertex_index
                        v = matrix @ me.vertices[vi].co
                        mesh.verts_data.append(v.x)
                        mesh.verts_data.append(v.z)
                        mesh.verts_data.append(-v.y)

                        if has_tc:
                            u, tv = _get_uv_value(uv_layers[0], loop_idx)
                            mesh.verts_data.append(u)
                            mesh.verts_data.append(tv)
                        elif blank_tc:
                            mesh.verts_data.append(0.0)
                            mesh.verts_data.append(0.0)

                        if has_tc2:
                            u2, tv2 = _get_uv_value(uv_layers[1], loop_idx)
                            mesh.verts_data.append(u2)
                            mesh.verts_data.append(tv2)
                        elif blank_tc2:
                            mesh.verts_data.append(0.0)
                            mesh.verts_data.append(0.0)

                        n = (normal_matrix @ _get_loop_normal(me, loop_idx, vi)).normalized()
                        mesh.verts_data.append(n.x)
                        mesh.verts_data.append(n.z)
                        mesh.verts_data.append(-n.y)

                    mesh.vcount += 3

                group.count = mesh.vcount - group.offset
                mesh.groups.append(group)
        finally:
            eval_obj.to_mesh_clear()

    mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_POS, 3, "pos"))

    if tc_count > 0:
        if tc_count > 1 and tc1_as_tc0_zw:
            mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0, 4, "tc0_tc1"))
        else:
            mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0, 2, "tc0"))

        if tc_count > 1 and not tc1_as_tc0_zw:
            mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0 + 1, 2, "tc1"))

    mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_NORMAL, 3, "normal"))

    for m in mesh.materials:
        m.params.append(RmsMesh.RmsParam("rox_material", material_file))
        bmat = blender_materials.get(m.name)
        if bmat is not None:
            m.textures.extend(_extract_material_textures(bmat))

    mesh.create_indices()
    mesh.write(filepath)
    print(f"Exported Rox-Engine mesh: {filepath} ({mesh.vcount} verts, {len(mesh.indices)} indices, {len(mesh.groups)} groups)")
