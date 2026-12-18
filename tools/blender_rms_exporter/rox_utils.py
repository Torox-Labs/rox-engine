# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

import math
import os


# Right-handed rotation of -90 deg around X: Blender (X right, Y forward, Z up)
# -> Rox/OpenGL (X right, Y up, Z backward). det = +1, so triangle winding is preserved.
_Y_UP_MAT4 = (
    (1.0, 0.0, 0.0, 0.0),
    (0.0, 0.0, 1.0, 0.0),
    (0.0, -1.0, 0.0, 0.0),
    (0.0, 0.0, 0.0, 1.0),
)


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


def clean_texture_filename(raw_path, prefix=""):
    """Normalize a Blender image filepath (including // relative paths and mixed slashes)."""
    if not raw_path:
        return ""
    normalized = str(raw_path).replace("\\", "/")
    name = os.path.basename(normalized)
    if not name:
        return ""
    if prefix:
        p = prefix.replace("\\", "/")
        if not p.endswith("/"):
            p += "/"
        return p + name
    return name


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
