# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

bl_info = {
    "name": "Rox-Engine Mesh Exporter (.rms)",
    "author": "Torox Project (based on nya-engine)",
    "version": (1, 0, 0),
    "blender": (4, 2, 0),
    "location": "File > Export > Rox-Engine Mesh (.rms)",
    "description": "Export Rox-Engine .rms mesh (compatible with Blender 4.2+ / 5.x)",
    "category": "Import-Export",
}

import bpy
from bpy.props import BoolProperty, StringProperty
from bpy_extras.io_utils import ExportHelper

from .rms_exporter import export_rms


class EXPORT_OT_rox_rms(bpy.types.Operator, ExportHelper):
    """Export scene or selected meshes to Rox-Engine .rms format"""

    bl_idname = "export_mesh.rox_rms"
    bl_label = "Export Rox-Engine Mesh (.rms)"
    bl_options = {"PRESET"}

    filename_ext = ".rms"
    filter_glob: StringProperty(default="*.rms", options={"HIDDEN"})

    use_selection: BoolProperty(
        name="Selected Only",
        description="Export only selected mesh objects",
        default=False,
    )
    tc1_as_tc0_zw: BoolProperty(
        name="Pack UV1 into UV0.zw",
        description="Pack the second UV map into the zw components of tc0",
        default=True,
    )
    material_file: StringProperty(
        name="Default Material",
        description="Rox material definition file assigned to exported materials",
        default="default.txt",
    )

    def execute(self, context):
        filepath = bpy.path.ensure_ext(self.filepath, self.filename_ext)
        export_rms(
            context,
            filepath,
            use_selection=self.use_selection,
            tc1_as_tc0_zw=self.tc1_as_tc0_zw,
            material_file=self.material_file,
        )
        return {"FINISHED"}


def menu_func_export(self, context):
    self.layout.operator(EXPORT_OT_rox_rms.bl_idname, text="Rox-Engine Mesh (.rms)")


classes = (EXPORT_OT_rox_rms,)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)
    bpy.types.TOPBAR_MT_file_export.append(menu_func_export)


def unregister():
    bpy.types.TOPBAR_MT_file_export.remove(menu_func_export)
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)


if __name__ == "__main__":
    register()
