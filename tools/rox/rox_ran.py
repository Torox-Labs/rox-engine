# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

import struct
from rox.bin_data import BinData
from rox.rox_math import RoxVec3, RoxQuat

RAN_SIGNATURE = b"rox anim"
RAN_VERSION = 1


class RanAnimation:
    class PosVec3LinearFrame:
        def __init__(self, time=0, pos=None):
            self.time = int(time)
            self.pos = pos if pos is not None else RoxVec3()

    class RotQuatLinearFrame:
        def __init__(self, time=0, rot=None):
            self.time = int(time)
            self.rot = rot if rot is not None else RoxQuat()

    class FloatLinearFrame:
        def __init__(self, time=0, value=0.0):
            self.time = int(time)
            self.value = float(value)

    class BoneFrames:
        def __init__(self, name=""):
            self.name = name
            self.frames = []

    def __init__(self):
        self.version = RAN_VERSION
        self.pos_vec3_linear_curves = []
        self.rot_quat_linear_curves = []
        self.float_linear_curves = []

    def load(self, file_name):
        with open(file_name, "rb") as f:
            sig = f.read(8)
            if sig != RAN_SIGNATURE:
                raise ValueError(f"Invalid .ran file signature in {file_name!r}: {sig!r}")

            def read_uint():
                return struct.unpack("<I", f.read(4))[0]

            def read_string():
                length = struct.unpack("<H", f.read(2))[0]
                return f.read(length).decode("utf-8")

            self.version = read_uint()
            if self.version != RAN_VERSION:
                raise ValueError(f"Unsupported .ran version {self.version} in {file_name!r}")

            self.pos_vec3_linear_curves = []
            for _ in range(read_uint()):
                curve = RanAnimation.BoneFrames(read_string())
                for _ in range(read_uint()):
                    t, x, y, z = struct.unpack("<Ifff", f.read(16))
                    curve.frames.append(RanAnimation.PosVec3LinearFrame(t, RoxVec3(x, y, z)))
                self.pos_vec3_linear_curves.append(curve)

            self.rot_quat_linear_curves = []
            for _ in range(read_uint()):
                curve = RanAnimation.BoneFrames(read_string())
                for _ in range(read_uint()):
                    t, x, y, z, w = struct.unpack("<Iffff", f.read(20))
                    curve.frames.append(RanAnimation.RotQuatLinearFrame(t, RoxQuat(x, y, z, w)))
                self.rot_quat_linear_curves.append(curve)

            self.float_linear_curves = []
            for _ in range(read_uint()):
                curve = RanAnimation.BoneFrames(read_string())
                for _ in range(read_uint()):
                    t, val = struct.unpack("<If", f.read(8))
                    curve.frames.append(RanAnimation.FloatLinearFrame(t, val))
                self.float_linear_curves.append(curve)

    def write(self, file_name):
        out = BinData()
        out.add_data(RAN_SIGNATURE)
        out.add_uint(RAN_VERSION)

        out.add_uint(len(self.pos_vec3_linear_curves))
        for c in self.pos_vec3_linear_curves:
            out.add_string(c.name)
            out.add_uint(len(c.frames))
            for f in c.frames:
                out.add_uint(f.time)
                out.add_floats([f.pos.x, f.pos.y, f.pos.z])

        out.add_uint(len(self.rot_quat_linear_curves))
        for c in self.rot_quat_linear_curves:
            out.add_string(c.name)
            out.add_uint(len(c.frames))
            for f in c.frames:
                out.add_uint(f.time)
                out.add_floats([f.rot.v.x, f.rot.v.y, f.rot.v.z, f.rot.w])

        out.add_uint(len(self.float_linear_curves))
        for c in self.float_linear_curves:
            out.add_string(c.name)
            out.add_uint(len(c.frames))
            for f in c.frames:
                out.add_uint(f.time)
                out.add_float(f.value)

        data = out.to_bytes()
        with open(file_name, "wb") as fo:
            fo.write(data)

        print(f"Saved animation: {file_name} ({len(data) / 1024.0:.2f} KB)")
