# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

import math
import os
import re
import struct


# Right-handed rotation of -90 deg around X: Blender (X right, Y forward, Z up)
# -> Rox/OpenGL (X right, Y up, Z backward). det = +1, so triangle winding is preserved.
_Y_UP_MAT4 = (
    (1.0, 0.0, 0.0, 0.0),
    (0.0, 0.0, 1.0, 0.0),
    (0.0, -1.0, 0.0, 0.0),
    (0.0, 0.0, 0.0, 1.0),
)

_INVALID_FILENAME_CHARS_RE = re.compile(r'[/\\:*?"<>|\s]+')


def to_rox_pos(vec, scale=1.0, convert_y_up=True):
    """Convert a 3D position vector from Blender space to Rox space."""
    x, y, z = float(vec[0]) * scale, float(vec[1]) * scale, float(vec[2]) * scale
    if convert_y_up:
        return (x, z, -y)
    return (x, y, z)


def to_rox_dir(vec, convert_y_up=True):
    """Convert a 3D direction/normal vector from Blender space to Rox space."""
    x, y, z = float(vec[0]), float(vec[1]), float(vec[2])
    if convert_y_up:
        return (x, z, -y)
    return (x, y, z)


def normalize_vec3(vec, fallback=(0.0, 1.0, 0.0)):
    """Normalize a 3-tuple safely, returning fallback if length is near zero."""
    x, y, z = vec
    length_sq = x * x + y * y + z * z
    if length_sq <= 1.0e-12:
        return fallback
    inv_len = 1.0 / math.sqrt(length_sq)
    return (x * inv_len, y * inv_len, z * inv_len)


def normalize_quat_xyzw(qx, qy, qz, qw):
    """Normalize a quaternion stored as (x, y, z, w)."""
    norm_sq = qx * qx + qy * qy + qz * qz + qw * qw
    if norm_sq <= 1.0e-12:
        return (0.0, 0.0, 0.0, 1.0)
    inv_norm = 1.0 / math.sqrt(norm_sq)
    return (qx * inv_norm, qy * inv_norm, qz * inv_norm, qw * inv_norm)


def _make_convert_matrix4(matrix_cls):
    return matrix_cls(_Y_UP_MAT4)


def matrix_to_rox_pos_rot(mat, matrix_cls, scale=1.0, convert_y_up=True):
    """Convert a Blender 4x4 transform matrix into Rox (pos_xyz, rot_xyzw)."""
    if convert_y_up:
        conv = _make_convert_matrix4(matrix_cls)
        mat = conv @ mat @ conv.inverted()

    loc, rot, _scl = mat.decompose()
    pos = (float(loc.x) * scale, float(loc.y) * scale, float(loc.z) * scale)
    quat = normalize_quat_xyzw(float(rot.x), float(rot.y), float(rot.z), float(rot.w))
    return pos, quat


def find_armature_for_mesh(obj):
    """Return the first valid ARMATURE object driving a mesh object, or None."""
    for mod in getattr(obj, "modifiers", ()):
        if getattr(mod, "type", None) == "ARMATURE":
            arm = getattr(mod, "object", None)
            if arm is not None and getattr(arm, "type", None) == "ARMATURE":
                return arm

    parent = getattr(obj, "parent", None)
    if (
        parent is not None
        and getattr(parent, "type", None) == "ARMATURE"
        and getattr(obj, "parent_type", None) == "ARMATURE"
    ):
        return parent
    return None


def sanitize_filename(name, fallback="default"):
    """Sanitize a material/mesh name into a safe cross-platform filename stem."""
    if not name:
        return fallback
    cleaned = _INVALID_FILENAME_CHARS_RE.sub("_", str(name)).strip("_.")
    return cleaned if cleaned else fallback


def join_resource_path(prefix, filename):
    """Join an optional relative subdirectory prefix and filename with POSIX slashes."""
    fname = str(filename or "").replace("\\", "/").lstrip("/")
    while fname.startswith("./"):
        fname = fname[2:]
    if not prefix:
        return fname
    p = str(prefix).replace("\\", "/").strip("/")
    while p.startswith("./"):
        p = p[2:]
    if not p:
        return fname
    return f"{p}/{fname}"


def clean_texture_filename(raw_path, prefix=""):
    """Normalize a Blender image filepath (including // relative paths and mixed slashes)."""
    if not raw_path:
        return ""
    normalized = str(raw_path).replace("\\", "/")
    name = os.path.basename(normalized)
    if not name:
        return ""
    return join_resource_path(prefix, name)


def write_tga_from_rgba_floats(filepath, width, height, pixels):
    """Write bottom-to-top RGBA float [0, 1] pixels as an uncompressed Rox-compatible TGA.

    Opaque images are written as 24-bit BGR (descriptor 0x00) and images with transparency
    as 32-bit BGRA (descriptor 0x08), keeping Blender's bottom-left origin intact for OpenGL
    UVs; RoxTexture::loadTga swaps both 24-bit BGR and 32-bit BGRA to RGB/RGBA on load.
    """
    width = int(width)
    height = int(height)
    if width <= 0 or height <= 0:
        raise ValueError(f"Invalid TGA dimensions: {width}x{height}")

    pixel_count = width * height
    expected_len = pixel_count * 4
    if len(pixels) < expected_len:
        raise ValueError(f"Pixel buffer too small: got {len(pixels)}, expected {expected_len}")

    has_alpha = False
    try:
        import numpy as np
    except ImportError:
        np = None

    if np is not None:
        if hasattr(pixels, "foreach_get"):
            arr = np.empty(len(pixels), dtype=np.float32)
            pixels.foreach_get(arr)
        else:
            arr = np.asarray(pixels, dtype=np.float32)
        rgba = np.clip(arr[:expected_len], 0.0, 1.0)
        rgba_u8 = (rgba * 255.0 + 0.5).astype(np.uint8).reshape((height, width, 4))
        has_alpha = bool(np.any(rgba_u8[:, :, 3] < 255))
        if has_alpha:
            bgra = rgba_u8[:, :, [2, 1, 0, 3]]
            body = bgra.tobytes()
            bpp = 32
            descriptor = 0x08
        else:
            bgr = rgba_u8[:, :, [2, 1, 0]]
            body = bgr.tobytes()
            bpp = 24
            descriptor = 0x00
    else:
        u8 = bytearray(expected_len)
        for i in range(0, expected_len, 4):
            r = pixels[i]
            g = pixels[i + 1]
            b = pixels[i + 2]
            a = pixels[i + 3]
            r_u8 = 0 if r <= 0.0 else (255 if r >= 1.0 else int(r * 255.0 + 0.5))
            g_u8 = 0 if g <= 0.0 else (255 if g >= 1.0 else int(g * 255.0 + 0.5))
            b_u8 = 0 if b <= 0.0 else (255 if b >= 1.0 else int(b * 255.0 + 0.5))
            a_u8 = 0 if a <= 0.0 else (255 if a >= 1.0 else int(a * 255.0 + 0.5))
            if a_u8 < 255:
                has_alpha = True
            u8[i] = b_u8
            u8[i + 1] = g_u8
            u8[i + 2] = r_u8
            u8[i + 3] = a_u8

        if has_alpha:
            body = bytes(u8)
            bpp = 32
            descriptor = 0x08
        else:
            bgr_buf = bytearray(pixel_count * 3)
            out_i = 0
            for i in range(0, expected_len, 4):
                bgr_buf[out_i] = u8[i]
                bgr_buf[out_i + 1] = u8[i + 1]
                bgr_buf[out_i + 2] = u8[i + 2]
                out_i += 3
            body = bytes(bgr_buf)
            bpp = 24
            descriptor = 0x00

    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, width, height, bpp, descriptor)
    out_dir = os.path.dirname(os.path.abspath(filepath))
    if out_dir and not os.path.isdir(out_dir):
        os.makedirs(out_dir, exist_ok=True)
    with open(filepath, "wb") as f:
        f.write(header)
        f.write(body)
    return bpp


def get_scene_fps(scene):
    """Return the active Blender scene FPS as a positive float."""
    render = getattr(scene, "render", None)
    fps = float(getattr(render, "fps", 24.0)) if render is not None else 24.0
    fps_base = float(getattr(render, "fps_base", 1.0)) if render is not None else 1.0
    if fps <= 0.0:
        return 24.0
    if fps_base <= 0.0:
        return fps
    return fps / fps_base
