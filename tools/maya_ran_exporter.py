# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

# Compatible with Autodesk Maya 2024 / 2025 / 2026 (Python 3)
# Place this file alongside the `rox/` package in your Maya scripts directory:
#   Windows: Documents/maya/<version>/scripts
#   macOS:   ~/Library/Preferences/Autodesk/maya/<version>/scripts
#   Linux:   ~/maya/<version>/scripts
# Usage in Maya Script Editor (Python):
#   import maya_ran_exporter
#   maya_ran_exporter.export()

import os
import sys

_script_dir = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else ""
if _script_dir and _script_dir not in sys.path:
    sys.path.insert(0, _script_dir)

import maya.cmds as cmds
import maya.mel as mel

from rox.rox_math import RoxQuat, RoxVec3
from rox.rox_ran import RanAnimation


def _get_scene_fps():
    """Return the active Maya scene frame rate (FPS)."""
    try:
        fps = float(mel.eval("currentTimeUnitToFPS"))
        if fps > 0.0:
            return fps
    except Exception:
        pass

    unit_map = {
        "game": 15.0,
        "film": 24.0,
        "pal": 25.0,
        "ntsc": 30.0,
        "show": 48.0,
        "palf": 50.0,
        "ntscf": 60.0,
        "23.976fps": 23.976,
        "29.97fps": 29.97,
        "59.94fps": 59.94,
    }
    time_unit = cmds.currentUnit(query=True, time=True)
    if time_unit in unit_map:
        return unit_map[time_unit]
    if time_unit.endswith("fps"):
        try:
            return float(time_unit[:-3])
        except ValueError:
            pass
    return 24.0


def export(file_name=None):
    start_dir = cmds.workspace(query=True, rootDirectory=True)
    if not file_name:
        picked = cmds.fileDialog2(
            fileMode=0,
            fileFilter="Rox-Engine Animation (*.ran)",
            startingDirectory=start_dir,
            dialogStyle=2,
            caption="Export Rox-Engine Animation (.ran)",
        )
        if not picked:
            return
        file_name = picked[0]

    if not file_name.lower().endswith(".ran"):
        file_name += ".ran"

    orig_time = cmds.currentTime(query=True)

    try:
        cmds.currentTime(0)

        class Joint:
            def __init__(self):
                self.name = ""
                self.pos = RoxVec3()
                self.irot = RoxQuat()

        joints = []
        for j in cmds.ls(type="joint") or []:
            jnt = Joint()
            jnt.name = j
            p = cmds.xform(j, translation=True, query=True)
            jnt.pos.from_xyz(p[0], p[1], p[2])
            r = cmds.xform(j, rotation=True, query=True)
            jnt.irot.from_pyr(r[0], r[1], r[2])
            jnt.irot.w = -jnt.irot.w
            joints.append(jnt)

        fps = _get_scene_fps()
        frame_time_ms = 1000.0 / fps
        min_frame = int(round(cmds.playbackOptions(query=True, minTime=True)))
        max_frame = int(round(cmds.playbackOptions(query=True, maxTime=True)))
        frames_count = max(0, max_frame - min_frame + 1)

        print(f"Exporting {len(joints)} bones, {frames_count} frames ({min_frame}..{max_frame} @ {fps:.3g} fps)")

        anim = RanAnimation()

        for j in joints:
            anim.pos_vec3_linear_curves.append(RanAnimation.BoneFrames(j.name))
            anim.rot_quat_linear_curves.append(RanAnimation.BoneFrames(j.name))

        for i in range(frames_count):
            cmds.currentTime(min_frame + i)
            t_ms = int(round(i * frame_time_ms))
            for j, jnt in enumerate(joints):
                pf = RanAnimation.PosVec3LinearFrame(t_ms)
                p = cmds.xform(jnt.name, translation=True, query=True)
                pf.pos.from_xyz(p[0], p[1], p[2])
                pf.pos = jnt.irot.rotate(pf.pos - jnt.pos)
                anim.pos_vec3_linear_curves[j].frames.append(pf)

                rf = RanAnimation.RotQuatLinearFrame(t_ms)
                r = cmds.xform(jnt.name, rotation=True, query=True)
                rf.rot.from_pyr(r[0], r[1], r[2])
                rf.rot = jnt.irot * rf.rot
                anim.rot_quat_linear_curves[j].frames.append(rf)

        anim.write(file_name)
    finally:
        cmds.currentTime(orig_time)


if __name__ == "__main__":
    export()
