# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

from dataclasses import dataclass, field
import os

from mathutils import Matrix, Quaternion, Vector

from .rox.rox_math import RoxQuat, RoxVec3
from .rox.rox_ran import RanAnimation
from .rox_utils import (
    find_armature_for_mesh,
    get_scene_fps,
    matrix_to_rox_pos_rot,
)


@dataclass
class RanExportResult:
    filepath: str
    armature_name: str = ""
    bone_count: int = 0
    frame_count: int = 0
    duration_ms: int = 0
    fps: float = 24.0
    warnings: list = field(default_factory=list)


def find_target_armature(context):
    """Resolve the armature to export: active armature, selected armature, mesh's armature, or first in scene."""
    active = getattr(context, "active_object", None)
    if active is not None:
        if active.type == "ARMATURE":
            return active
        if active.type == "MESH":
            arm = find_armature_for_mesh(active)
            if arm is not None:
                return arm

    for obj in getattr(context, "selected_objects", ()):
        if obj.type == "ARMATURE":
            return obj
    for obj in getattr(context, "selected_objects", ()):
        if obj.type == "MESH":
            arm = find_armature_for_mesh(obj)
            if arm is not None:
                return arm

    for obj in getattr(context.scene, "objects", ()):
        if obj.type == "ARMATURE":
            return obj
    return None


def _get_frame_range(scene, arm_obj, use_action_range):
    if use_action_range:
        anim_data = getattr(arm_obj, "animation_data", None)
        action = getattr(anim_data, "action", None) if anim_data is not None else None
        if action is not None and hasattr(action, "frame_range"):
            start, end = action.frame_range
            return int(round(start)), int(round(end))
    return int(round(scene.frame_start)), int(round(scene.frame_end))


def _ensure_same_hemisphere(prev_q, cur_q):
    dot = prev_q.x * cur_q.x + prev_q.y * cur_q.y + prev_q.z * cur_q.z + prev_q.w * cur_q.w
    if dot < 0.0:
        return Quaternion((-cur_q.w, -cur_q.x, -cur_q.y, -cur_q.z))
    return cur_q


def export_ran(
    context,
    filepath,
    use_action_range=True,
    frame_step=1,
    scale=1.0,
    convert_y_up=True,
):
    if scale <= 0.0:
        raise ValueError("Scale must be greater than zero.")
    frame_step = max(1, int(frame_step))

    scene = context.scene
    arm_obj = find_target_armature(context)
    if arm_obj is None:
        raise ValueError("No armature found to export animation from.")

    arm_data = arm_obj.data
    bones = list(arm_data.bones)
    if not bones:
        raise ValueError(f"Armature '{arm_obj.name}' has no bones.")

    start_frame, end_frame = _get_frame_range(scene, arm_obj, use_action_range=use_action_range)
    if end_frame < start_frame:
        start_frame, end_frame = end_frame, start_frame

    fps = get_scene_fps(scene)
    frame_time_ms = 1000.0 / fps
    frames = list(range(start_frame, end_frame + 1, frame_step))
    if frames[-1] != end_frame:
        frames.append(end_frame)

    result = RanExportResult(
        filepath=filepath,
        armature_name=arm_obj.name,
        bone_count=len(bones),
        frame_count=len(frames),
        duration_ms=int(round((end_frame - start_frame) * frame_time_ms)),
        fps=fps,
    )

    arm_world_rest = arm_obj.matrix_world.copy()
    rest_world_pos = {}
    rest_world_rot = {}
    rest_local_pos = {}
    rest_local_rot = {}
    parent_names = {}

    for bone in bones:
        pos_t, rot_t = matrix_to_rox_pos_rot(
            arm_world_rest @ bone.matrix_local, Matrix, scale=scale, convert_y_up=convert_y_up
        )
        rest_world_pos[bone.name] = Vector(pos_t)
        rest_world_rot[bone.name] = Quaternion((rot_t[3], rot_t[0], rot_t[1], rot_t[2]))
        parent_names[bone.name] = bone.parent.name if bone.parent is not None else None

    for bone in bones:
        pname = parent_names[bone.name]
        if pname is not None and pname in rest_world_rot:
            qp_inv = rest_world_rot[pname].inverted()
            rest_local_pos[bone.name] = qp_inv @ (rest_world_pos[bone.name] - rest_world_pos[pname])
            rest_local_rot[bone.name] = qp_inv @ rest_world_rot[bone.name]
        else:
            rest_local_pos[bone.name] = rest_world_pos[bone.name].copy()
            rest_local_rot[bone.name] = rest_world_rot[bone.name].copy()

    anim = RanAnimation()
    pos_curves = {}
    rot_curves = {}
    prev_rots = {}

    for bone in bones:
        pc = RanAnimation.BoneFrames(bone.name)
        rc = RanAnimation.BoneFrames(bone.name)
        anim.pos_vec3_linear_curves.append(pc)
        anim.rot_quat_linear_curves.append(rc)
        pos_curves[bone.name] = pc
        rot_curves[bone.name] = rc

    orig_frame = scene.frame_current
    try:
        for frame in frames:
            scene.frame_set(frame)
            t_ms = int(round((frame - start_frame) * frame_time_ms))
            arm_world = arm_obj.matrix_world.copy()
            pose_bones = arm_obj.pose.bones

            pose_world_pos = {}
            pose_world_rot = {}
            for bone in bones:
                pbone = pose_bones.get(bone.name)
                if pbone is None:
                    pose_world_pos[bone.name] = rest_world_pos[bone.name]
                    pose_world_rot[bone.name] = rest_world_rot[bone.name]
                    continue
                pos_t, rot_t = matrix_to_rox_pos_rot(
                    arm_world @ pbone.matrix, Matrix, scale=scale, convert_y_up=convert_y_up
                )
                pose_world_pos[bone.name] = Vector(pos_t)
                pose_world_rot[bone.name] = Quaternion((rot_t[3], rot_t[0], rot_t[1], rot_t[2]))

            for bone in bones:
                name = bone.name
                pname = parent_names[name]
                if pname is not None and pname in pose_world_rot:
                    qp_inv = pose_world_rot[pname].inverted()
                    local_pos = qp_inv @ (pose_world_pos[name] - pose_world_pos[pname])
                    local_rot = qp_inv @ pose_world_rot[name]
                else:
                    local_pos = pose_world_pos[name]
                    local_rot = pose_world_rot[name]

                delta_pos = local_pos - rest_local_pos[name]
                delta_rot = rest_local_rot[name].inverted() @ local_rot
                delta_rot.normalize()

                if name in prev_rots:
                    delta_rot = _ensure_same_hemisphere(prev_rots[name], delta_rot)
                prev_rots[name] = delta_rot.copy()

                pos_curves[name].frames.append(
                    RanAnimation.PosVec3LinearFrame(t_ms, RoxVec3(delta_pos.x, delta_pos.y, delta_pos.z))
                )
                rot_curves[name].frames.append(
                    RanAnimation.RotQuatLinearFrame(
                        t_ms, RoxQuat(delta_rot.x, delta_rot.y, delta_rot.z, delta_rot.w)
                    )
                )
    finally:
        scene.frame_set(orig_frame)

    out_dir = os.path.dirname(os.path.abspath(filepath))
    if out_dir and not os.path.isdir(out_dir):
        os.makedirs(out_dir, exist_ok=True)

    anim.write(filepath)
    print(
        f"Exported Rox-Engine animation: {filepath} "
        f"({result.bone_count} bones, {result.frame_count} frames, "
        f"{result.duration_ms} ms @ {result.fps:.3g} fps)"
    )
    return result
