# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

bl_info = {
    "name": "Rox-Engine Exporter (.rms / .rsh / .ran)",
    "author": "Torox Project (based on nya-engine)",
    "version": (1, 2, 0),
    "blender": (4, 2, 0),
    "location": "File > Export > Rox-Engine Mesh (.rms) / Shader (.rsh) / Animation (.ran)",
    "description": "Export Rox-Engine .rms meshes/skeletons, .rsh shaders/materials/textures, and .ran animations (Blender 4.2+ / 5.x)",
    "category": "Import-Export",
}

import bpy
from bpy.props import BoolProperty, EnumProperty, FloatProperty, IntProperty, StringProperty
from bpy_extras.io_utils import ExportHelper

from .ran_exporter import export_ran
from .rms_exporter import export_rms
from .rsh_exporter import export_single_rsh


class EXPORT_OT_rox_rms(bpy.types.Operator, ExportHelper):
    """Export scene or selected meshes, skeletons, shaders, materials, and textures to Rox-Engine formats"""

    bl_idname = "export_mesh.rox_rms"
    bl_label = "Export Rox-Engine Mesh (.rms)"
    bl_options = {"PRESET"}

    filename_ext = ".rms"
    filter_glob: StringProperty(default="*.rms", options={"HIDDEN"})

    # Include
    use_selection: BoolProperty(
        name="Selected Only",
        description="Export only selected mesh objects",
        default=False,
    )
    use_visible: BoolProperty(
        name="Visible Only",
        description="Export only visible mesh objects",
        default=False,
    )
    apply_modifiers: BoolProperty(
        name="Apply Modifiers",
        description="Evaluate modifiers before exporting geometry",
        default=True,
    )

    # Transform
    global_scale: FloatProperty(
        name="Scale",
        description="Uniform scale factor applied to exported vertex positions and skeleton joints",
        default=1.0,
        min=0.0001,
        max=10000.0,
        soft_min=0.01,
        soft_max=100.0,
    )
    convert_y_up: BoolProperty(
        name="Convert to Y-Up",
        description="Convert Blender Z-up coordinates to Rox-Engine Y-up right-handed coordinates",
        default=True,
    )

    # Geometry
    export_normals: BoolProperty(
        name="Export Normals",
        description="Export split/corner vertex normals",
        default=True,
    )
    export_uvs: BoolProperty(
        name="Export UVs",
        description="Export texture coordinates (up to 2 UV maps)",
        default=True,
    )
    tc1_as_tc0_zw: BoolProperty(
        name="Pack UV1 into UV0.zw",
        description="Pack the second UV map into the zw components of tc0",
        default=True,
    )
    export_colors: BoolProperty(
        name="Export Vertex Colors",
        description="Export active color attribute (RGBA)",
        default=True,
    )
    create_indices: BoolProperty(
        name="Create Indices",
        description="Deduplicate identical vertices and emit an index buffer",
        default=True,
    )
    rms_version: EnumProperty(
        name="RMS Version",
        description="Binary .rms format version",
        items=(
            ("2", "v2 (Latest)", "Current Rox-Engine .rms v2 format"),
            ("1", "v1 (Legacy)", "Legacy .rms v1 format without per-attribute data type or element type"),
        ),
        default="2",
    )

    # Skeleton
    export_skeleton: BoolProperty(
        name="Export Skeleton & Skinning",
        description="Export linked armature joints and normalized top-4 vertex bone weights",
        default=True,
    )

    # Materials
    export_materials: BoolProperty(
        name="Export Materials",
        description="Export material chunk with textures and parameters",
        default=True,
    )
    material_file: StringProperty(
        name="Default Material",
        description="Fallback Rox material file used when Shader Export Mode is None and no 'rox_material' property is set",
        default="default.txt",
    )
    texture_semantics: EnumProperty(
        name="Texture Semantics",
        description="Naming convention for exported texture slots",
        items=(
            ("AUTO", "Auto", "Use 'map_Kd' for obj.txt/cube.txt and 'diffuse' otherwise"),
            ("DIFFUSE", "Rox Default (diffuse)", "Use diffuse / bump / specular / roughness / metallic / emissive / alpha"),
            ("OBJ", "OBJ (map_Kd)", "Use map_Kd / map_Bump / map_Ks / map_Ns / map_Pm / map_Ke / map_d"),
        ),
        default="AUTO",
    )
    texture_path_prefix: StringProperty(
        name="Texture Prefix",
        description="Optional relative path prefix prepended to texture filenames (e.g. 'textures/')",
        default="",
    )
    export_textures: BoolProperty(
        name="Export Textures",
        description="Copy native (.tga/.dds/.ktx) textures or export Blender images alongside the .rms file",
        default=True,
    )
    convert_textures_to_tga: BoolProperty(
        name="Convert Images to TGA",
        description="Convert non-native images (.png/.jpg/packed/generated) to Rox-compatible uncompressed .tga files",
        default=True,
    )
    export_bsdf_params: BoolProperty(
        name="Export BSDF Params",
        description="Export Kd, Ks, Ns, Ke, Pbr, d, and use_tex vector parameters from Principled BSDF",
        default=True,
    )
    export_custom_props: BoolProperty(
        name="Export Custom Properties",
        description="Export Blender material custom properties (rox_material, rox_shader, rox_blend, etc.)",
        default=True,
    )

    # Shaders (.rsh)
    shader_export_mode: EnumProperty(
        name="Shader Export",
        description="Generate Rox-Engine .rsh shader files alongside the .rms mesh",
        items=(
            ("PER_MATERIAL", "Per Material", "Generate one tailored .rsh shader per material (no unused samplers)"),
            ("SHARED", "Shared Shader", "Generate a single shared .rsh shader for all materials on the mesh"),
            ("NONE", "None (Use Material File)", "Do not generate .rsh files; reference Default Material instead"),
        ),
        default="PER_MATERIAL",
    )
    prefix_shader_names: BoolProperty(
        name="Prefix with Mesh Name",
        description="Name generated shader files <mesh>_<material>.rsh to avoid collisions across exports",
        default=True,
    )
    shader_subdir: StringProperty(
        name="Shader Subfolder",
        description="Optional relative subfolder under the .rms directory for generated .rsh/.txt files (e.g. 'shaders')",
        default="",
    )
    shader_lighting: EnumProperty(
        name="Lighting Model",
        description="Lighting model generated in .rsh fragment shaders",
        items=(
            ("LIT", "Lit (PBR-lite)", "Two-light view-space diffuse/specular lighting with normal-map support"),
            ("UNLIT", "Unlit", "Output base color and emission directly without scene lighting"),
        ),
        default="LIT",
    )
    export_material_txt: BoolProperty(
        name="Write Companion .txt",
        description="Generate companion .txt material files referencing each .rsh and link them via rox_material",
        default=False,
    )

    def draw(self, context):
        layout = self.layout
        layout.use_property_split = True
        layout.use_property_decorate = False

        box = layout.box()
        box.label(text="Include", icon="OUTLINER")
        box.prop(self, "use_selection")
        box.prop(self, "use_visible")
        box.prop(self, "apply_modifiers")

        box = layout.box()
        box.label(text="Transform", icon="ORIENTATION_GLOBAL")
        box.prop(self, "global_scale")
        box.prop(self, "convert_y_up")

        box = layout.box()
        box.label(text="Geometry", icon="MESH_DATA")
        box.prop(self, "export_normals")
        box.prop(self, "export_uvs")
        sub = box.column()
        sub.enabled = self.export_uvs
        sub.prop(self, "tc1_as_tc0_zw")
        box.prop(self, "export_colors")
        box.prop(self, "create_indices")
        box.prop(self, "rms_version")

        box = layout.box()
        box.label(text="Skeleton", icon="ARMATURE_DATA")
        box.prop(self, "export_skeleton")

        box = layout.box()
        box.label(text="Materials", icon="MATERIAL")
        box.prop(self, "export_materials")
        sub = box.column()
        sub.enabled = self.export_materials
        sub.prop(self, "texture_semantics")
        sub.prop(self, "texture_path_prefix")
        sub.prop(self, "export_textures")
        tex_sub = sub.column()
        tex_sub.enabled = self.export_textures
        tex_sub.prop(self, "convert_textures_to_tga")
        sub.prop(self, "export_bsdf_params")
        sub.prop(self, "export_custom_props")
        mat_file_col = sub.column()
        mat_file_col.enabled = self.shader_export_mode == "NONE"
        mat_file_col.prop(self, "material_file")

        box = layout.box()
        box.label(text="Shaders (.rsh)", icon="SHADING_RENDERED")
        box.enabled = self.export_materials
        box.prop(self, "shader_export_mode")
        sh_sub = box.column()
        sh_sub.enabled = self.export_materials and self.shader_export_mode != "NONE"
        prefix_col = sh_sub.column()
        prefix_col.enabled = self.shader_export_mode == "PER_MATERIAL"
        prefix_col.prop(self, "prefix_shader_names")
        sh_sub.prop(self, "shader_subdir")
        sh_sub.prop(self, "shader_lighting")
        sh_sub.prop(self, "export_material_txt")

    def execute(self, context):
        filepath = bpy.path.ensure_ext(self.filepath, self.filename_ext)
        try:
            res = export_rms(
                context,
                filepath,
                use_selection=self.use_selection,
                use_visible=self.use_visible,
                apply_modifiers=self.apply_modifiers,
                scale=self.global_scale,
                convert_y_up=self.convert_y_up,
                export_normals=self.export_normals,
                export_uvs=self.export_uvs,
                tc1_as_tc0_zw=self.tc1_as_tc0_zw,
                export_colors=self.export_colors,
                export_skeleton=self.export_skeleton,
                export_materials=self.export_materials,
                material_file=self.material_file,
                texture_semantics=self.texture_semantics,
                texture_path_prefix=self.texture_path_prefix,
                export_bsdf_params=self.export_bsdf_params,
                export_custom_props=self.export_custom_props,
                create_indices=self.create_indices,
                rms_version=int(self.rms_version),
                shader_export_mode=self.shader_export_mode,
                prefix_shader_names=self.prefix_shader_names,
                shader_subdir=self.shader_subdir,
                shader_lighting=self.shader_lighting,
                export_material_txt=self.export_material_txt,
                export_textures=self.export_textures,
                convert_textures_to_tga=self.convert_textures_to_tga,
            )
        except Exception as exc:
            self.report({"ERROR"}, f"Rox .rms export failed: {exc}")
            return {"CANCELLED"}

        for warn in res.warnings:
            self.report({"WARNING"}, warn)

        self.report(
            {"INFO"},
            f"Exported .rms: {res.vertex_count} verts, {res.index_count} indices, "
            f"{res.group_count} groups, {res.joint_count} joints, "
            f"{res.shader_count} shaders, {res.texture_count} textures",
        )
        return {"FINISHED"}


class EXPORT_OT_rox_rsh(bpy.types.Operator, ExportHelper):
    """Export the active material as a standalone Rox-Engine .rsh shader file"""

    bl_idname = "export_material.rox_rsh"
    bl_label = "Export Rox-Engine Shader (.rsh)"
    bl_options = {"PRESET"}

    filename_ext = ".rsh"
    filter_glob: StringProperty(default="*.rsh", options={"HIDDEN"})

    shader_lighting: EnumProperty(
        name="Lighting Model",
        description="Lighting model generated in the .rsh fragment shader",
        items=(
            ("LIT", "Lit (PBR-lite)", "Two-light view-space diffuse/specular lighting with normal-map support"),
            ("UNLIT", "Unlit", "Output base color and emission directly without scene lighting"),
        ),
        default="LIT",
    )
    texture_semantics: EnumProperty(
        name="Texture Semantics",
        description="Naming convention for exported texture sampler semantics",
        items=(
            ("AUTO", "Auto", "Use 'map_Kd' for obj.txt/cube.txt and 'diffuse' otherwise"),
            ("DIFFUSE", "Rox Default (diffuse)", "Use diffuse / bump / specular / roughness / metallic / emissive / alpha"),
            ("OBJ", "OBJ (map_Kd)", "Use map_Kd / map_Bump / map_Ks / map_Ns / map_Pm / map_Ke / map_d"),
        ),
        default="AUTO",
    )
    texture_path_prefix: StringProperty(
        name="Texture Prefix",
        description="Optional relative path prefix prepended to exported texture filenames (e.g. 'textures/')",
        default="",
    )
    export_textures: BoolProperty(
        name="Export Textures",
        description="Copy native (.tga/.dds/.ktx) textures or export Blender images alongside the .rsh file",
        default=True,
    )
    convert_textures_to_tga: BoolProperty(
        name="Convert Images to TGA",
        description="Convert non-native images (.png/.jpg/packed/generated) to Rox-compatible uncompressed .tga files",
        default=True,
    )
    export_material_txt: BoolProperty(
        name="Write Companion .txt",
        description="Also generate a companion .txt material file referencing this .rsh shader",
        default=False,
    )
    include_skinning: BoolProperty(
        name="Include Skinning",
        description="Emit bone skinning transforms when the active mesh is driven by an armature",
        default=True,
    )

    def draw(self, context):
        layout = self.layout
        layout.use_property_split = True
        layout.use_property_decorate = False

        box = layout.box()
        box.label(text="Shader (.rsh)", icon="SHADING_RENDERED")
        box.prop(self, "shader_lighting")
        box.prop(self, "include_skinning")
        box.prop(self, "export_material_txt")

        box = layout.box()
        box.label(text="Textures", icon="TEXTURE")
        box.prop(self, "texture_semantics")
        box.prop(self, "texture_path_prefix")
        box.prop(self, "export_textures")
        tex_sub = box.column()
        tex_sub.enabled = self.export_textures
        tex_sub.prop(self, "convert_textures_to_tga")

    def execute(self, context):
        filepath = bpy.path.ensure_ext(self.filepath, self.filename_ext)
        try:
            res = export_single_rsh(
                context,
                filepath,
                shader_lighting=self.shader_lighting,
                texture_semantics=self.texture_semantics,
                texture_path_prefix=self.texture_path_prefix,
                export_textures=self.export_textures,
                convert_textures_to_tga=self.convert_textures_to_tga,
                export_material_txt=self.export_material_txt,
                include_skinning=self.include_skinning,
            )
        except Exception as exc:
            self.report({"ERROR"}, f"Rox .rsh export failed: {exc}")
            return {"CANCELLED"}

        for warn in res.warnings:
            self.report({"WARNING"}, warn)

        self.report(
            {"INFO"},
            f"Exported .rsh for '{res.material_name}' ({res.texture_count} textures)",
        )
        return {"FINISHED"}


class EXPORT_OT_rox_ran(bpy.types.Operator, ExportHelper):
    """Export active or selected armature animation to Rox-Engine .ran format"""

    bl_idname = "export_anim.rox_ran"
    bl_label = "Export Rox-Engine Animation (.ran)"
    bl_options = {"PRESET"}

    filename_ext = ".ran"
    filter_glob: StringProperty(default="*.ran", options={"HIDDEN"})

    use_action_range: BoolProperty(
        name="Use Action Frame Range",
        description="Export the active action's frame range instead of the scene frame range",
        default=True,
    )
    frame_step: IntProperty(
        name="Frame Step",
        description="Sample every N frames",
        default=1,
        min=1,
        max=100,
    )
    global_scale: FloatProperty(
        name="Scale",
        description="Uniform scale factor applied to bone translation offsets (match mesh export scale)",
        default=1.0,
        min=0.0001,
        max=10000.0,
        soft_min=0.01,
        soft_max=100.0,
    )
    convert_y_up: BoolProperty(
        name="Convert to Y-Up",
        description="Convert Blender Z-up animation transforms to Rox-Engine Y-up coordinates",
        default=True,
    )

    def draw(self, context):
        layout = self.layout
        layout.use_property_split = True
        layout.use_property_decorate = False

        box = layout.box()
        box.label(text="Animation", icon="ACTION")
        box.prop(self, "use_action_range")
        box.prop(self, "frame_step")

        box = layout.box()
        box.label(text="Transform", icon="ORIENTATION_GLOBAL")
        box.prop(self, "global_scale")
        box.prop(self, "convert_y_up")

    def execute(self, context):
        filepath = bpy.path.ensure_ext(self.filepath, self.filename_ext)
        try:
            res = export_ran(
                context,
                filepath,
                use_action_range=self.use_action_range,
                frame_step=self.frame_step,
                scale=self.global_scale,
                convert_y_up=self.convert_y_up,
            )
        except Exception as exc:
            self.report({"ERROR"}, f"Rox .ran export failed: {exc}")
            return {"CANCELLED"}

        for warn in res.warnings:
            self.report({"WARNING"}, warn)

        self.report(
            {"INFO"},
            f"Exported .ran from '{res.armature_name}': {res.bone_count} bones, "
            f"{res.frame_count} frames ({res.duration_ms} ms @ {res.fps:.3g} fps)",
        )
        return {"FINISHED"}


def menu_func_export(self, context):
    self.layout.operator(EXPORT_OT_rox_rms.bl_idname, text="Rox-Engine Mesh (.rms)")
    self.layout.operator(EXPORT_OT_rox_rsh.bl_idname, text="Rox-Engine Shader (.rsh)")
    self.layout.operator(EXPORT_OT_rox_ran.bl_idname, text="Rox-Engine Animation (.ran)")


classes = (
    EXPORT_OT_rox_rms,
    EXPORT_OT_rox_rsh,
    EXPORT_OT_rox_ran,
)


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
