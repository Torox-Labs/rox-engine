# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

# Compatible with Autodesk Maya 2024 / 2025 / 2026 (Python 3 + Maya Python API 2.0)
# Place this file alongside the `rox/` package in your Maya scripts directory:
#   Windows: Documents/maya/<version>/scripts
#   macOS:   ~/Library/Preferences/Autodesk/maya/<version>/scripts
#   Linux:   ~/maya/<version>/scripts
# Usage in Maya Script Editor (Python):
#   import maya_rms_exporter
#   maya_rms_exporter.export()

import os
import sys

_script_dir = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else ""
if _script_dir and _script_dir not in sys.path:
    sys.path.insert(0, _script_dir)

import maya.api.OpenMaya as om
import maya.api.OpenMayaAnim as oma
import maya.cmds as cmds

from rox.rox_rms import ATTR_NORMAL, ATTR_POS, ATTR_TC0, RmsMesh

textures_cut_path = "textures/"
tc1_as_tc0_zw = True
default_material_file = "default.txt"


def _get_connected_file_texture(mat_name, attr_names):
    """Find a connected Maya `file` texture node across classic and PBR shader attributes."""
    for attr in attr_names:
        full_attr = f"{mat_name}.{attr}"
        if not cmds.objExists(full_attr):
            continue
        conns = cmds.listConnections(full_attr, source=True, destination=False) or []
        for node in conns:
            node_type = cmds.nodeType(node)
            if node_type == "file":
                tex = cmds.getAttr(f"{node}.fileTextureName") or ""
                idx = tex.find(textures_cut_path)
                if idx >= 0:
                    tex = tex[idx + len(textures_cut_path) :]
                return tex
            # Follow through bump2d / aiNormalMap / colorCorrect / place2dTexture chains
            if node_type in ("bump2d", "aiNormalMap", "colorCorrect", "remapColor"):
                sub = _get_connected_file_texture(node, ("bumpValue", "input", "inColor"))
                if sub:
                    return sub
    return None


def _build_per_face_vertex_uvs(fn_mesh, uv_set_name, vert_counts):
    """Expand assigned UV indices aligned with `getVertices()` face-vertex order."""
    uv_counts, uv_ids = fn_mesh.getAssignedUVs(uv_set_name)
    out = []
    uv_cursor = 0
    for face_idx, vcount in enumerate(vert_counts):
        if uv_counts[face_idx] == vcount:
            for k in range(vcount):
                out.append(uv_ids[uv_cursor + k])
            uv_cursor += vcount
        else:
            for _ in range(vcount):
                out.append(-1)
            uv_cursor += uv_counts[face_idx]
    return out


def export(file_name=None):
    start_dir = cmds.workspace(query=True, rootDirectory=True)
    if not file_name:
        picked = cmds.fileDialog2(
            fileMode=0,
            fileFilter="Rox-Engine Mesh (*.rms)",
            startingDirectory=start_dir,
            dialogStyle=2,
            caption="Export Rox-Engine Mesh (.rms)",
        )
        if not picked:
            return
        file_name = picked[0]

    if not file_name.lower().endswith(".rms"):
        file_name += ".rms"

    orig_time = cmds.currentTime(query=True)
    cmds.currentTime(0)

    tri_nodes = []
    try:
        for m in cmds.ls(type="mesh", noIntermediate=True) or []:
            tri = cmds.polyTriangulate(m, constructionHistory=True)
            if tri:
                tri_nodes.extend(tri)

        mesh = RmsMesh()

        # ---- Skeleton ----
        for j in cmds.ls(type="joint") or []:
            jnt = RmsMesh.RmsJoint()
            jnt.name = j
            p = cmds.xform(j, absolute=True, translation=True, query=True, worldSpace=True)
            jnt.pos.from_xyz(p[0], p[1], p[2])
            r = cmds.xform(j, absolute=True, rotation=True, query=True, worldSpace=True)
            jnt.rot.from_pyr(r[0], r[1], r[2])
            mesh.joints.append(jnt)

        for j in mesh.joints:
            parents = cmds.listRelatives(j.name, parent=True)
            if parents:
                j.parent = mesh.get_joint_idx(parents[0])

        mesh.sort_joints()

        # ---- Collect non-intermediate meshes ----
        maya_meshes = []
        it_dag = om.MItDag(om.MItDag.kDepthFirst, om.MFn.kTransform)
        while not it_dag.isDone():
            dag_path = it_dag.getPath()
            fn_dag = om.MFnDagNode(dag_path)
            if not fn_dag.isIntermediateObject:
                for i in range(fn_dag.childCount()):
                    child = fn_dag.child(i)
                    child_path = om.MDagPath(dag_path)
                    child_path.push(child)
                    if child_path.node().apiType() == om.MFn.kMesh:
                        fn_mesh = om.MFnMesh(child_path)
                        if not fn_mesh.isIntermediateObject:
                            maya_meshes.append(fn_mesh)
            it_dag.next()

        tc_count = 0
        need_skinning = len(mesh.joints) > 0

        for fn_mesh in maya_meshes:
            uv_sets = fn_mesh.getUVSetNames() or []
            if len(uv_sets) > tc_count:
                tc_count = len(uv_sets)

        for fn_mesh in maya_meshes:
            group_base_name = fn_mesh.partialPathName()
            uv_sets = fn_mesh.getUVSetNames() or []

            has_tc = len(uv_sets) > 0
            has_tc2 = len(uv_sets) > 1
            blank_tc = tc_count > 0 and not has_tc
            blank_tc2 = tc_count > 1 and not has_tc2

            vert_counts, vert_inds = fn_mesh.getVertices()
            points = fn_mesh.getPoints(om.MSpace.kWorld)

            tc_us, tc_vs, tc_inds = [], [], []
            if has_tc:
                tc_us, tc_vs = fn_mesh.getUVs(uv_sets[0])
                tc_inds = _build_per_face_vertex_uvs(fn_mesh, uv_sets[0], vert_counts)

            tc2_us, tc2_vs, tc2_inds = [], [], []
            if has_tc2:
                tc2_us, tc2_vs = fn_mesh.getUVs(uv_sets[1])
                tc2_inds = _build_per_face_vertex_uvs(fn_mesh, uv_sets[1], vert_counts)

            normals = fn_mesh.getNormals(om.MSpace.kWorld)
            _normal_counts, normal_inds = fn_mesh.getNormalIds()

            weights = []
            influences_count = 0
            joints_remap = []

            if need_skinning:
                try:
                    plug_in_mesh = fn_mesh.findPlug("inMesh", False)
                    it_dg = om.MItDependencyGraph(
                        plug_in_mesh,
                        om.MFn.kSkinClusterFilter,
                        om.MItDependencyGraph.kUpstream,
                        om.MItDependencyGraph.kDepthFirst,
                        om.MItDependencyGraph.kNodeLevel,
                    )
                    while not it_dg.isDone():
                        sc = oma.MFnSkinCluster(it_dg.currentNode())
                        fn_set = om.MFnSet(sc.deformerSet)
                        members = fn_set.getMembers(False)
                        dag_path, components = members.getComponent(0)
                        weights, influences_count = sc.getWeights(dag_path, components)
                        influences = sc.influenceObjects()
                        joints_remap = [mesh.get_joint_idx(inf.partialPathName()) for inf in influences]
                        break
                except Exception:
                    pass

            # Resolve connected shading groups -> surface materials (supports Lambert/Blinn/Phong/StandardSurface/OpenPBR)
            shaders, face_mat_indices = fn_mesh.getConnectedShaders(0)
            shader_to_mat_idx = {}
            for s_idx, sg_obj in enumerate(shaders):
                plug_shader = om.MFnDependencyNode(sg_obj).findPlug("surfaceShader", False)
                mats = plug_shader.connectedTo(True, False)
                if mats:
                    mat_name = om.MFnDependencyNode(mats[0].node()).name()
                else:
                    mat_name = "default"
                shader_to_mat_idx[s_idx] = mesh.add_material(mat_name)

            if not shader_to_mat_idx:
                shader_to_mat_idx[0] = mesh.add_material("default")

            # Group faces by shader index so multi-material meshes work cleanly
            faces_by_shader = {}
            fv_offset = 0
            for face_idx, vcount in enumerate(vert_counts):
                s_idx = face_mat_indices[face_idx] if face_idx < len(face_mat_indices) else 0
                if s_idx < 0 or s_idx not in shader_to_mat_idx:
                    s_idx = next(iter(shader_to_mat_idx.keys()))
                faces_by_shader.setdefault(s_idx, []).append((fv_offset, vcount))
                fv_offset += vcount

            for s_idx, face_spans in faces_by_shader.items():
                mat_idx = shader_to_mat_idx[s_idx]
                group = RmsMesh.RmsGroup()
                group.name = (
                    group_base_name
                    if len(faces_by_shader) == 1
                    else f"{group_base_name}_{mesh.materials[mat_idx].name}"
                )
                group.mat_idx = mat_idx
                group.offset = mesh.vcount

                group_vert_count = 0
                for span_start, vcount in face_spans:
                    for i in range(span_start, span_start + vcount):
                        vi = vert_inds[i]
                        p = points[vi]
                        mesh.verts_data.append(p.x)
                        mesh.verts_data.append(p.y)
                        mesh.verts_data.append(p.z)

                        if has_tc:
                            tci = tc_inds[i]
                            if 0 <= tci < len(tc_us):
                                mesh.verts_data.append(tc_us[tci])
                                mesh.verts_data.append(tc_vs[tci])
                            else:
                                mesh.verts_data.append(0.0)
                                mesh.verts_data.append(0.0)
                        elif blank_tc:
                            mesh.verts_data.append(0.0)
                            mesh.verts_data.append(0.0)

                        if has_tc2:
                            tci2 = tc2_inds[i]
                            if 0 <= tci2 < len(tc2_us):
                                mesh.verts_data.append(tc2_us[tci2])
                                mesh.verts_data.append(tc2_vs[tci2])
                            else:
                                mesh.verts_data.append(0.0)
                                mesh.verts_data.append(0.0)
                        elif blank_tc2:
                            mesh.verts_data.append(0.0)
                            mesh.verts_data.append(0.0)

                        n = normals[normal_inds[i]]
                        mesh.verts_data.append(n.x)
                        mesh.verts_data.append(n.y)
                        mesh.verts_data.append(n.z)

                        if need_skinning:
                            if influences_count > 0:
                                off = vi * influences_count
                                pairs = []
                                for j in range(influences_count):
                                    w = weights[off + j]
                                    if w >= 0.001:
                                        pairs.append((joints_remap[j], w))
                                # Keep top 4 strongest bone influences and normalize
                                pairs.sort(key=lambda item: item[1], reverse=True)
                                pairs = pairs[:4]
                            else:
                                pairs = []

                            ws_sum = sum(w for _, w in pairs)
                            for j_idx, _ in pairs:
                                mesh.verts_data.append(float(j_idx))
                            for _ in range(len(pairs), 4):
                                mesh.verts_data.append(0.0)

                            if ws_sum > 0.001:
                                for _, w in pairs:
                                    mesh.verts_data.append(w / ws_sum)
                                for _ in range(len(pairs), 4):
                                    mesh.verts_data.append(0.0)
                            else:
                                for _ in range(4):
                                    mesh.verts_data.append(0.0)

                        group_vert_count += 1

                group.count = group_vert_count
                mesh.vcount += group_vert_count
                mesh.groups.append(group)

        mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_POS, 3, "pos"))

        if tc_count > 0:
            if tc_count > 1 and tc1_as_tc0_zw:
                mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0, 4, "tc0_tc1"))
            else:
                mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0, 2, "tc0"))

            if tc_count > 1 and not tc1_as_tc0_zw:
                mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0 + 1, 2, "tc1"))

        mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_NORMAL, 3, "normal"))

        if need_skinning:
            mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0 + 2, 4, "bone_idx"))
            mesh.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0 + 3, 4, "bone_weight"))

        mesh.create_indices()

        # ---- Materials ----
        for m in mesh.materials:
            has_rox_mat = False
            if cmds.objExists(m.name):
                user_attrs = cmds.listAttr(m.name, userDefined=True) or []
                for attr in user_attrs:
                    val = cmds.getAttr(f"{m.name}.{attr}")
                    if attr == "rox_material":
                        has_rox_mat = True
                    m.params.append(RmsMesh.RmsParam(attr, str(val)))

                diffuse_tex = _get_connected_file_texture(m.name, ("baseColor", "color", "outColor"))
                if diffuse_tex:
                    m.textures.append(RmsMesh.RmsParam("diffuse", diffuse_tex))

                bump_tex = _get_connected_file_texture(m.name, ("normalCamera", "geometryNormal", "bump"))
                if bump_tex:
                    m.textures.append(RmsMesh.RmsParam("bump", bump_tex))

                spec_tex = _get_connected_file_texture(m.name, ("specularColor", "specularRoughness"))
                if spec_tex:
                    m.textures.append(RmsMesh.RmsParam("specular", spec_tex))

                ambient_tex = _get_connected_file_texture(m.name, ("ambientColor",))
                if ambient_tex:
                    m.textures.append(RmsMesh.RmsParam("ambient", ambient_tex))

            if not has_rox_mat:
                m.params.append(RmsMesh.RmsParam("rox_material", default_material_file))

        mesh.write(file_name)
        print(f"Exported Rox-Engine mesh: {file_name} ({mesh.vcount} verts, {len(mesh.indices)} indices, {len(mesh.groups)} groups)")
    finally:
        if tri_nodes:
            existing = [n for n in tri_nodes if cmds.objExists(n)]
            if existing:
                cmds.delete(existing)
        cmds.currentTime(orig_time)


if __name__ == "__main__":
    export()
