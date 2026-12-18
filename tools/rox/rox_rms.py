# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

import struct
from .bin_data import BinData
from .rox_math import RoxVec3, RoxQuat

RMS_SIGNATURE = b"rox mesh"
RMS_LATEST_VERSION = 2

CHUNK_MESH_DATA = 0
CHUNK_SKELETON = 1
CHUNK_MATERIALS = 2
CHUNK_GENERAL = 3

ATTR_POS = 0
ATTR_NORMAL = 1
ATTR_COLOR = 2
ATTR_TC0 = 100

DATA_TYPE_FLOAT16 = 0
DATA_TYPE_FLOAT32 = 1
DATA_TYPE_UINT8 = 2

DRAW_TRIANGLES = 0
DRAW_TRIANGLE_STRIP = 1
DRAW_POINTS = 2
DRAW_LINES = 3
DRAW_LINE_STRIP = 4


class RmsContainer:
    class RmsChunk:
        def __init__(self, chunk_type=0, data=b""):
            self.type = chunk_type
            self.data = data

    def __init__(self):
        self.version = RMS_LATEST_VERSION
        self.chunks = []

    def load(self, file_name):
        with open(file_name, "rb") as f:
            sig = f.read(8)
            if sig != RMS_SIGNATURE:
                raise ValueError(f"Invalid .rms file signature in {file_name!r}: {sig!r}")

            def read_uint():
                return struct.unpack("<I", f.read(4))[0]

            self.version = read_uint()
            count = read_uint()
            self.chunks = []
            for _ in range(count):
                chunk_type = read_uint()
                size = read_uint()
                data = f.read(size)
                self.chunks.append(RmsContainer.RmsChunk(chunk_type, data))

    def write(self, file_name):
        out = BinData()
        out.add_data(RMS_SIGNATURE)
        out.add_uint(self.version)
        out.add_uint(len(self.chunks))
        for c in self.chunks:
            chunk_bytes = c.data.to_bytes() if isinstance(c.data, BinData) else bytes(c.data)
            out.add_uint(c.type)
            out.add_uint(len(chunk_bytes))
            out.add_data(chunk_bytes)

        with open(file_name, "wb") as f:
            f.write(out.to_bytes())


class RmsMesh:
    class RmsVertexAttribute:
        def __init__(self, attr_type=ATTR_POS, dimension=0, semantics="", data_type=DATA_TYPE_FLOAT32):
            self.type = attr_type  # pos=0, normal=1, color=2, tc0=100
            self.dimension = dimension
            self.data_type = data_type
            self.semantics = semantics

    class RmsGroup:
        def __init__(self):
            self.name = ""
            self.mat_idx = 0
            self.offset = 0
            self.count = 0
            self.element_type = DRAW_TRIANGLES
            self.aabb_min = None
            self.aabb_max = None

    class RmsParam:
        def __init__(self, name=None, value=None):
            self.name = name if name is not None else ""
            self.value = value if value is not None else ""

    class RmsVecParam:
        def __init__(self, name="", x=0.0, y=0.0, z=0.0, w=0.0):
            self.name = name
            self.x = float(x)
            self.y = float(y)
            self.z = float(z)
            self.w = float(w)

    class RmsIntParam:
        def __init__(self, name="", value=0):
            self.name = name
            self.value = int(value)

    class RmsMaterial:
        def __init__(self):
            self.name = ""
            self.textures = []
            self.params = []
            self.vec_params = []
            self.int_params = []

    class RmsJoint:
        def __init__(self):
            self.name = ""
            self.rot = RoxQuat()
            self.pos = RoxVec3()
            self.parent = -1

    def __init__(self):
        self.verts_data = []  # floats
        self.vcount = 0
        self.vert_attr = []
        self.indices = []
        self.groups = []
        self.materials = []
        self.joints = []
        self.aabb_min = None
        self.aabb_max = None

    def get_joint_idx(self, name):
        if not name:
            return -1
        for i, joint in enumerate(self.joints):
            if name == joint.name:
                return i
        return -1

    def sort_joints(self):
        for _ in range(len(self.joints)):
            had_sorted = False
            for j in range(len(self.joints)):
                p = self.joints[j].parent
                if p > j:
                    had_sorted = True
                    self.joints[j], self.joints[p] = self.joints[p], self.joints[j]
                    for k in range(len(self.joints)):
                        if self.joints[k].parent == j:
                            self.joints[k].parent = p
                        elif self.joints[k].parent == p:
                            self.joints[k].parent = j
            if not had_sorted:
                break

    def create_indices(self):
        if self.indices or self.vcount == 0:
            return

        if len(self.verts_data) % self.vcount != 0:
            raise ValueError(
                f"Vertex data length ({len(self.verts_data)}) is not divisible by vertex count ({self.vcount})"
            )

        vstride = len(self.verts_data) // self.vcount
        if self.vert_attr:
            expected_stride = sum(a.dimension for a in self.vert_attr)
            if vstride != expected_stride:
                raise ValueError(
                    f"Vertex stride ({vstride}) does not match attribute layout stride ({expected_stride})"
                )

        new_verts = []
        new_vcount = 0
        vdict = {}
        packer = struct.Struct(f"<{vstride}f")

        for i in range(self.vcount):
            off = i * vstride
            v = self.verts_data[off : off + vstride]
            # Normalize -0.0 to +0.0 and quantize to float32 so dedup matches serialized output
            key = packer.pack(*(0.0 if x == 0.0 else float(x) for x in v))
            found = vdict.get(key)
            if found is not None:
                self.indices.append(found)
                continue

            self.indices.append(new_vcount)
            vdict[key] = new_vcount
            new_verts.extend(v)
            new_vcount += 1

        self.verts_data = new_verts
        self.vcount = new_vcount

    def add_material(self, name):
        for i, mat in enumerate(self.materials):
            if name == mat.name:
                return i

        m = self.RmsMaterial()
        m.name = name
        self.materials.append(m)
        return len(self.materials) - 1

    def _compute_position_offset(self):
        offset = 0
        for attr in self.vert_attr:
            if attr.type == ATTR_POS and attr.dimension >= 3:
                return offset
            offset += attr.dimension
        return -1

    def _compute_aabb(self, vertex_indices=None):
        pos_off = self._compute_position_offset()
        if pos_off < 0 or self.vcount == 0:
            return RoxVec3(0.0, 0.0, 0.0), RoxVec3(0.0, 0.0, 0.0)

        vstride = len(self.verts_data) // self.vcount
        if vertex_indices is None:
            idx_iter = range(self.vcount)
        else:
            idx_iter = vertex_indices

        min_x = min_y = min_z = float("inf")
        max_x = max_y = max_z = float("-inf")
        has_any = False

        for vi in idx_iter:
            if vi < 0 or vi >= self.vcount:
                continue
            base = vi * vstride + pos_off
            x = self.verts_data[base]
            y = self.verts_data[base + 1]
            z = self.verts_data[base + 2]
            if x < min_x:
                min_x = x
            if y < min_y:
                min_y = y
            if z < min_z:
                min_z = z
            if x > max_x:
                max_x = x
            if y > max_y:
                max_y = y
            if z > max_z:
                max_z = z
            has_any = True

        if not has_any:
            return RoxVec3(0.0, 0.0, 0.0), RoxVec3(0.0, 0.0, 0.0)

        return RoxVec3(min_x, min_y, min_z), RoxVec3(max_x, max_y, max_z)

    def write(self, file_name, version=RMS_LATEST_VERSION):
        if version not in (1, 2):
            raise ValueError(f"Unsupported .rms version: {version}")

        out = RmsContainer()
        out.version = version

        mat_count = len(self.materials)
        jcount = len(self.joints)

        # ---------------- mesh data -----------------
        if self.vcount > 0:
            if len(self.verts_data) % self.vcount != 0:
                raise ValueError(
                    f"Vertex data length ({len(self.verts_data)}) is not divisible by vertex count ({self.vcount})"
                )
            if self.vert_attr:
                vstride = len(self.verts_data) // self.vcount
                expected_stride = sum(a.dimension for a in self.vert_attr)
                if vstride != expected_stride:
                    raise ValueError(
                        f"Vertex stride ({vstride}) does not match attribute layout stride ({expected_stride})"
                    )
            buf = BinData()

            aabb_min, aabb_max = (
                (self.aabb_min, self.aabb_max)
                if self.aabb_min is not None and self.aabb_max is not None
                else self._compute_aabb()
            )
            buf.add_floats([aabb_min.x, aabb_min.y, aabb_min.z, aabb_max.x, aabb_max.y, aabb_max.z])

            buf.add_uchar(len(self.vert_attr))
            for a in self.vert_attr:
                buf.add_uchar(a.type)
                buf.add_uchar(a.dimension)
                if version > 1:
                    buf.add_uchar(a.data_type)
                buf.add_string(a.semantics)

            buf.add_uint(self.vcount)
            buf.add_floats(self.verts_data)

            icount = len(self.indices)
            if icount > 0:
                max_idx = max(self.indices)
                if max_idx > 65535:
                    buf.add_uchar(4)  # uint32 indices
                    buf.add_uint(icount)
                    buf.add_uints(self.indices)
                else:
                    buf.add_uchar(2)  # uint16 indices
                    buf.add_uint(icount)
                    buf.add_ushorts(self.indices)
            else:
                buf.add_uchar(0)  # no indices

            groups_count = len(self.groups)
            buf.add_ushort(1)  # lods count
            buf.add_ushort(groups_count)
            for g in self.groups:
                buf.add_string(g.name)
                if g.aabb_min is not None and g.aabb_max is not None:
                    gmin, gmax = g.aabb_min, g.aabb_max
                else:
                    if icount > 0:
                        g_verts = self.indices[g.offset : g.offset + g.count]
                    else:
                        g_verts = range(g.offset, min(g.offset + g.count, self.vcount))
                    gmin, gmax = self._compute_aabb(g_verts)
                buf.add_floats([gmin.x, gmin.y, gmin.z, gmax.x, gmax.y, gmax.z])
                buf.add_ushort(g.mat_idx)
                buf.add_uint(g.offset)
                buf.add_uint(g.count)
                if version > 1:
                    buf.add_uchar(g.element_type)

            out.chunks.append(RmsContainer.RmsChunk(CHUNK_MESH_DATA, buf.to_bytes()))

        # -------------- materials data ---------------
        if mat_count > 0:
            buf = BinData()
            buf.add_ushort(mat_count)
            for m in self.materials:
                buf.add_string(m.name)
                buf.add_ushort(len(m.textures))
                for tex in m.textures:
                    buf.add_string(tex.name)
                    buf.add_string(tex.value)

                buf.add_ushort(len(m.params))
                for p in m.params:
                    buf.add_string(p.name)
                    buf.add_string(p.value)

                buf.add_ushort(len(m.vec_params))
                for p in m.vec_params:
                    buf.add_string(p.name)
                    buf.add_floats([p.x, p.y, p.z, p.w])

                buf.add_ushort(len(m.int_params))
                for p in m.int_params:
                    buf.add_string(p.name)
                    buf.add_int(p.value)

            out.chunks.append(RmsContainer.RmsChunk(CHUNK_MATERIALS, buf.to_bytes()))

        # -------------- skeleton data ---------------
        if jcount > 0:
            buf = BinData()
            buf.add_uint(jcount)
            for joint in self.joints:
                buf.add_string(joint.name)
                buf.add_floats([joint.rot.v.x, joint.rot.v.y, joint.rot.v.z, joint.rot.w])
                buf.add_floats([joint.pos.x, joint.pos.y, joint.pos.z])
                buf.add_int(joint.parent)

            out.chunks.append(RmsContainer.RmsChunk(CHUNK_SKELETON, buf.to_bytes()))

        out.write(file_name)
