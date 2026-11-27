# Reimport SM_RepairTorch + update EffectAnchor on BP_RepairTorch.
# UnrealEditor-Cmd -ExecutePythonScript=...

from __future__ import annotations

import unreal

MESH_PATH = "/Game/Meshes/EngineerTraining/SM_RepairTorch"
MESH_FBX = unreal.Paths.project_content_dir() + "Meshes/EngineerTraining/SM_RepairTorch.fbx"
BP_PATH = "/Game/Blueprints/Items/BP_RepairTorch"
# Blender FX_Flame (bx,by,bz) → UE (bx, -by, bz)
EFFECT_ANCHOR_UE = unreal.Vector(0.0, 7.52, 40.95)


def log(msg: str) -> None:
    unreal.log(f"[RepairTorchMesh] {msg}")


def main() -> None:
    task = unreal.AssetImportTask()
    task.filename = MESH_FBX
    task.destination_path = "/Game/Meshes/EngineerTraining"
    task.destination_name = "SM_RepairTorch"
    task.replace_existing = True
    task.automated = True
    task.save = True
    options = unreal.FbxImportUI()
    options.import_mesh = True
    options.import_as_skeletal = False
    options.import_materials = True
    options.import_textures = False
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    options.static_mesh_import_data.set_editor_property("combine_meshes", True)
    options.static_mesh_import_data.set_editor_property("auto_generate_collision", True)
    options.static_mesh_import_data.set_editor_property("import_uniform_scale", 1.0)
    options.static_mesh_import_data.set_editor_property("convert_scene", True)
    options.static_mesh_import_data.set_editor_property("force_front_x_axis", False)
    task.options = options
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.EditorAssetLibrary.load_asset(MESH_PATH)
    log(f"mesh → {mesh}")
    if mesh:
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)

    bp = unreal.EditorAssetLibrary.load_asset(BP_PATH)
    if not bp:
        log("BP missing")
        return
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(unreal.load_object(None, f"{BP_PATH}.BP_RepairTorch_C"))
    display = cdo.get_editor_property("display_mesh")
    if display and mesh:
        display.set_static_mesh(mesh)
    effect = cdo.get_editor_property("effect_anchor")
    if effect:
        effect.set_editor_property("relative_location", EFFECT_ANCHOR_UE)
        effect.set_editor_property("relative_rotation", unreal.Rotator(pitch=-20.0, yaw=0.0, roll=0.0))
        log(f"EffectAnchor → {EFFECT_ANCHOR_UE}")
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    # Touch duration so package dirty
    try:
        dur = float(cdo.get_editor_property("primary_use_vfx_duration"))
        cdo.set_editor_property("primary_use_vfx_duration", dur)
    except Exception:
        pass
    saved = unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
    unreal.EditorAssetLibrary.save_asset(BP_PATH, False)
    log(f"BP saved={saved}")


if __name__ == "__main__":
    main()
