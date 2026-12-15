#!/usr/bin/env python3

# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
#
# Utility to migrate legacy nya-engine .nms/.nan files to Rox-Engine .rms/.ran formats.

import argparse
import os
import struct

from rox.bin_data import BinData
from rox.rox_ran import RAN_SIGNATURE
from rox.rox_rms import CHUNK_MATERIALS, RMS_SIGNATURE

LEGACY_NMS_SIGNATURE = b"nya mesh"
LEGACY_NAN_SIGNATURE = b"nya anim"

MATERIAL_KEY_REMAP = {
    "nya_material": "rox_material",
    "nya_shader": "rox_shader",
    "nya_blend": "rox_blend",
    "nya_cull": "rox_cull",
    "nya_zwrite": "rox_zwrite",
}


def _read_string(data, offset):
    length = struct.unpack_from("<H", data, offset)[0]
    offset += 2
    value = data[offset : offset + length].decode("utf-8", errors="replace")
    return value, offset + length


def _rewrite_material_chunk(chunk_data):
    offset = 0
    out = BinData()

    mat_count = struct.unpack_from("<H", chunk_data, offset)[0]
    offset += 2
    out.add_ushort(mat_count)

    for _ in range(mat_count):
        mat_name, offset = _read_string(chunk_data, offset)
        out.add_string(mat_name)

        tex_count = struct.unpack_from("<H", chunk_data, offset)[0]
        offset += 2
        out.add_ushort(tex_count)
        for _ in range(tex_count):
            sem, offset = _read_string(chunk_data, offset)
            fname, offset = _read_string(chunk_data, offset)
            out.add_string(sem)
            out.add_string(fname)

        str_count = struct.unpack_from("<H", chunk_data, offset)[0]
        offset += 2
        out.add_ushort(str_count)
        for _ in range(str_count):
            key, offset = _read_string(chunk_data, offset)
            val, offset = _read_string(chunk_data, offset)
            key = MATERIAL_KEY_REMAP.get(key, key)
            if key == "rox_shader" and val.lower().endswith(".nsh"):
                val = val[:-4] + ".rsh"
            out.add_string(key)
            out.add_string(val)

        vec_count = struct.unpack_from("<H", chunk_data, offset)[0]
        offset += 2
        out.add_ushort(vec_count)
        for _ in range(vec_count):
            name, offset = _read_string(chunk_data, offset)
            x, y, z, w = struct.unpack_from("<ffff", chunk_data, offset)
            offset += 16
            out.add_string(name)
            out.add_floats([x, y, z, w])

        int_count = struct.unpack_from("<H", chunk_data, offset)[0]
        offset += 2
        out.add_ushort(int_count)
        for _ in range(int_count):
            name, offset = _read_string(chunk_data, offset)
            val = struct.unpack_from("<i", chunk_data, offset)[0]
            offset += 4
            out.add_string(name)
            out.add_int(val)

    return out.to_bytes()


def convert_nms_to_rms(src_path, dst_path):
    with open(src_path, "rb") as f:
        raw = f.read()

    if len(raw) < 16:
        raise ValueError(f"File too small to be a valid mesh: {src_path}")

    sig = raw[:8]
    if sig not in (LEGACY_NMS_SIGNATURE, RMS_SIGNATURE):
        raise ValueError(f"Unexpected mesh signature in {src_path}: {sig!r}")

    version, chunk_count = struct.unpack_from("<II", raw, 8)
    offset = 16

    out = BinData()
    out.add_data(RMS_SIGNATURE)
    out.add_uint(version)
    out.add_uint(chunk_count)

    for _ in range(chunk_count):
        chunk_type, chunk_size = struct.unpack_from("<II", raw, offset)
        offset += 8
        chunk_data = raw[offset : offset + chunk_size]
        offset += chunk_size

        if chunk_type == CHUNK_MATERIALS:
            chunk_data = _rewrite_material_chunk(chunk_data)

        out.add_uint(chunk_type)
        out.add_uint(len(chunk_data))
        out.add_data(chunk_data)

    with open(dst_path, "wb") as f:
        f.write(out.to_bytes())


def convert_nan_to_ran(src_path, dst_path):
    with open(src_path, "rb") as f:
        raw = f.read()

    if len(raw) < 12:
        raise ValueError(f"File too small to be a valid animation: {src_path}")

    sig = raw[:8]
    if sig not in (LEGACY_NAN_SIGNATURE, RAN_SIGNATURE):
        raise ValueError(f"Unexpected animation signature in {src_path}: {sig!r}")

    with open(dst_path, "wb") as f:
        f.write(RAN_SIGNATURE + raw[8:])


def main():
    parser = argparse.ArgumentParser(
        description="Convert legacy nya-engine .nms/.nan files to Rox-Engine .rms/.ran files."
    )
    parser.add_argument("src", help="Input .nms or .nan file")
    parser.add_argument("dst", nargs="?", help="Output .rms or .ran file (defaults to replacing extension)")
    args = parser.parse_args()

    src = args.src
    lower = src.lower()
    if lower.endswith(".nan"):
        dst = args.dst or (os.path.splitext(src)[0] + ".ran")
        convert_nan_to_ran(src, dst)
    else:
        dst = args.dst or (os.path.splitext(src)[0] + ".rms")
        convert_nms_to_rms(src, dst)

    print(f"Converted {src} -> {dst}")


if __name__ == "__main__":
    main()
