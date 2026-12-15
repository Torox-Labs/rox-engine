#!/usr/bin/env python3

# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

import argparse
import os
import sys
from operator import itemgetter

from rox.rox_rms import ATTR_NORMAL, ATTR_POS, ATTR_TC0, RmsMesh


class ObjMesh:
    class ObjMaterial:
        def __init__(self):
            self.params = {}
            self.textures = {}

    def __init__(self):
        self.vertices = []
        self.normals = []
        self.tcs = []
        self.faces = []
        self.materials = {}

    def _resolve_index(self, idx, length):
        if idx > 0:
            return idx - 1
        if idx < 0:
            return length + idx
        return -1

    def load(self, filename):
        mat = "default"
        base_dir = os.path.dirname(filename)

        with open(filename, "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                if line.startswith("#"):
                    continue
                values = line.split()
                if not values:
                    continue
                tag = values[0]
                if tag == "v":
                    self.vertices.append([float(x) for x in values[1:4]])
                elif tag == "vt":
                    self.tcs.append([float(x) for x in values[1:3]])
                elif tag == "vn":
                    self.normals.append([float(x) for x in values[1:4]])
                elif tag == "f":
                    v = []
                    tc = []
                    n = []
                    for val in values[1:]:
                        w = val.split("/")
                        v.append(self._resolve_index(int(w[0]), len(self.vertices)))
                        if len(w) >= 2 and w[1]:
                            tc.append(self._resolve_index(int(w[1]), len(self.tcs)))
                        else:
                            tc.append(-1)
                        if len(w) >= 3 and w[2]:
                            n.append(self._resolve_index(int(w[2]), len(self.normals)))
                        else:
                            n.append(-1)
                    self.faces.append((v, n, tc, mat))
                elif tag in ("usemtl", "usemat"):
                    mat = values[1]
                    if mat not in self.materials:
                        self.materials[mat] = ObjMesh.ObjMaterial()
                elif tag == "mtllib":
                    mtl_name = " ".join(values[1:])
                    mtl_path = os.path.join(base_dir, mtl_name)
                    if not os.path.isfile(mtl_path):
                        print(f"Warning: MTL file not found: {mtl_path}")
                        continue
                    self._load_mtl(mtl_path)

        if not self.materials:
            self.materials["default"] = ObjMesh.ObjMaterial()

    def _load_mtl(self, mtl_path):
        curr_mat = ""
        with open(mtl_path, "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                if line.startswith("#"):
                    continue
                values = line.split()
                if not values:
                    continue
                tag = values[0]
                if tag == "newmtl":
                    curr_mat = values[1]
                    self.materials[curr_mat] = ObjMesh.ObjMaterial()
                elif not curr_mat:
                    continue
                elif tag.startswith("map_"):
                    self.materials[curr_mat].textures[tag] = values[-1]
                else:
                    try:
                        self.materials[curr_mat].params[tag] = [float(x) for x in values[1:]]
                    except ValueError:
                        pass


def convert_obj_to_rms(src_path, dst_path, material_file="obj.txt", indexed=True):
    print(f"Converting {src_path} to {dst_path}")

    obj = ObjMesh()
    obj.load(src_path)

    obj.faces.sort(key=itemgetter(-1))

    out = RmsMesh()
    if obj.vertices:
        out.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_POS, 3, "pos"))

    has_tcs = len(obj.tcs) > 0
    if has_tcs:
        out.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_TC0, 2, "tc0"))

    has_normals = len(obj.normals) > 0
    if has_normals:
        out.vert_attr.append(RmsMesh.RmsVertexAttribute(ATTR_NORMAL, 3, "normal"))

    mat_names = list(obj.materials.keys())
    mat_index_map = {name: idx for idx, name in enumerate(mat_names)}

    last_mat = None
    for v, n, tc, mat in obj.faces:
        if mat not in mat_index_map:
            mat_index_map[mat] = len(mat_names)
            mat_names.append(mat)
            obj.materials[mat] = ObjMesh.ObjMaterial()

        if last_mat != mat:
            if out.groups:
                out.groups[-1].count = out.vcount - out.groups[-1].offset
            g = RmsMesh.RmsGroup()
            g.name = mat
            g.offset = out.vcount
            g.mat_idx = mat_index_map[mat]
            out.groups.append(g)
            last_mat = mat

        for j in range(len(v) - 2):
            for k in (0, j + 1, j + 2):
                out.verts_data.extend(obj.vertices[v[k]])
                if has_tcs:
                    if 0 <= tc[k] < len(obj.tcs):
                        out.verts_data.extend(obj.tcs[tc[k]])
                    else:
                        out.verts_data.extend([0.0, 0.0])
                if has_normals:
                    if 0 <= n[k] < len(obj.normals):
                        out.verts_data.extend(obj.normals[n[k]])
                    else:
                        out.verts_data.extend([0.0, 0.0, 1.0])
            out.vcount += 3

    if out.groups:
        out.groups[-1].count = out.vcount - out.groups[-1].offset

    for mat_name in mat_names:
        mat = obj.materials[mat_name]
        m = RmsMesh.RmsMaterial()
        m.name = mat_name
        m.params.append(RmsMesh.RmsParam("rox_material", material_file))
        for tex_sem, tex_file in mat.textures.items():
            m.textures.append(RmsMesh.RmsParam(tex_sem, tex_file))

        for param_name, param_vals in mat.params.items():
            p = RmsMesh.RmsVecParam(param_name)
            if len(param_vals) > 0:
                p.x = param_vals[0]
            if len(param_vals) > 1:
                p.y = param_vals[1]
            if len(param_vals) > 2:
                p.z = param_vals[2]
            if len(param_vals) > 3:
                p.w = param_vals[3]
            m.vec_params.append(p)

        out.materials.append(m)

    if indexed:
        out.create_indices()

    out.write(dst_path)
    print(f"Saved {dst_path} ({out.vcount} verts, {len(out.indices)} indices, {len(out.groups)} groups)")


def main():
    parser = argparse.ArgumentParser(description="Convert Wavefront .obj mesh to Rox-Engine .rms format.")
    parser.add_argument("src", help="Input .obj file")
    parser.add_argument("dst", help="Output .rms file")
    parser.add_argument("--material", default="obj.txt", help="Rox material definition file (default: obj.txt)")
    parser.add_argument("--no-indices", action="store_true", help="Do not deduplicate/index vertices")
    args = parser.parse_args()

    convert_obj_to_rms(args.src, args.dst, material_file=args.material, indexed=not args.no_indices)


if __name__ == "__main__":
    main()
