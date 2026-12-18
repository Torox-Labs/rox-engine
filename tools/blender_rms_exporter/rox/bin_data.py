# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

import struct


class BinData:
    def __init__(self):
        self.data = bytearray()

    def add_uchar(self, u):
        self.data += struct.pack("<B", int(u))

    def add_ushort(self, u):
        self.data += struct.pack("<H", int(u))

    def add_ushorts(self, us):
        if us:
            self.data += struct.pack("<%dH" % len(us), *us)

    def add_int(self, i):
        self.data += struct.pack("<i", int(i))

    def add_uint(self, u):
        self.data += struct.pack("<I", int(u))

    def add_uints(self, us):
        if us:
            self.data += struct.pack("<%dI" % len(us), *us)

    def add_float(self, f):
        self.data += struct.pack("<f", float(f))

    def add_floats(self, fs):
        if fs:
            self.data += struct.pack("<%df" % len(fs), *fs)

    def add_data(self, d):
        if isinstance(d, str):
            d = d.encode("utf-8")
        if d:
            self.data += bytes(d)

    def add_string(self, s):
        encoded = ("" if s is None else str(s)).encode("utf-8")
        if len(encoded) > 0xFFFF:
            raise ValueError(f"String exceeds uint16 length limit ({len(encoded)} bytes)")
        self.add_ushort(len(encoded))
        if encoded:
            self.data += encoded

    def to_bytes(self):
        return bytes(self.data)
