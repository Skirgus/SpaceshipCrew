# Reimport T_Icon_ServiceTool.png onto BP_ServiceTool.
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/reimport_service_tool_icon.py

from __future__ import annotations

import unreal

ICON_PATH = "/Game/UI/Icons/T_Icon_ServiceTool"
ICON_PNG = unreal.Paths.project_content_dir() + "UI/Icons/T_Icon_ServiceTool.png"
BP_PATH = "/Game/Blueprints/Items/BP_ServiceTool"
BP_NAME = "BP_ServiceTool"


def log(msg: str) -> None:
    unreal.log("[ServiceToolIcon] " + msg)


def main() -> None:
    if not unreal.Paths.file_exists(ICON_PNG):
        log(f"missing {ICON_PNG}")
        return

    unreal.EditorAssetLibrary.make_directory("/Game/UI/Icons")
    task = unreal.AssetImportTask()
    task.filename = ICON_PNG
    task.destination_path = "/Game/UI/Icons"
    task.destination_name = "T_Icon_ServiceTool"
    task.replace_existing = True
    task.automated = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.EditorAssetLibrary.load_asset(ICON_PATH)
    if not tex:
        log("texture missing after import")
        return
    try:
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    except Exception:
        pass
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    log(f"icon → {tex}")

    if unreal.EditorAssetLibrary.does_asset_exist(BP_PATH):
        blueprint = unreal.EditorAssetLibrary.load_asset(BP_PATH)
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        generated = unreal.load_object(None, f"{BP_PATH}.{BP_NAME}_C")
        cdo = unreal.get_default_object(generated)
        cdo.set_editor_property("inventory_icon", tex)
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        saved = unreal.EditorAssetLibrary.save_loaded_asset(blueprint)
        log(f"BP updated saved={saved}")
    else:
        log("BP_ServiceTool missing")


if __name__ == "__main__":
    main()
