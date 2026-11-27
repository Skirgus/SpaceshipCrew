# Reimport T_Icon_RepairTorch from PNG (crop/scale already applied to PNG).
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/_reimport_repair_torch_icon.py

from __future__ import annotations

import unreal

ICON_PATH = "/Game/UI/Icons/T_Icon_RepairTorch"
ICON_PNG = unreal.Paths.project_content_dir() + "UI/Icons/T_Icon_RepairTorch.png"
BP_PATH = "/Game/Blueprints/Items/BP_RepairTorch"


def log(msg: str) -> None:
    unreal.log("[RepairTorchIcon] " + msg)


def main() -> None:
    if not unreal.Paths.file_exists(ICON_PNG):
        log("missing png")
        return

    unreal.EditorAssetLibrary.make_directory("/Game/UI/Icons")
    task = unreal.AssetImportTask()
    task.filename = ICON_PNG
    task.destination_path = "/Game/UI/Icons"
    task.destination_name = "T_Icon_RepairTorch"
    task.replace_existing = True
    task.automated = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.EditorAssetLibrary.load_asset(ICON_PATH)
    if not tex:
        log("import failed")
        return
    try:
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    except Exception:
        pass
    try:
        tex.set_editor_property(
            "compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON
        )
    except Exception:
        pass
    unreal.EditorAssetLibrary.save_loaded_asset(tex)

    bp = unreal.EditorAssetLibrary.load_asset(BP_PATH)
    if bp:
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(
            unreal.load_object(None, f"{BP_PATH}.BP_RepairTorch_C")
        )
        cdo.set_editor_property("inventory_icon", tex)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
        unreal.EditorAssetLibrary.save_asset(BP_PATH, False)
    log("icon reimported + BP wired saved=True")


if __name__ == "__main__":
    main()
