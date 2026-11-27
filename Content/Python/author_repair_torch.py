# BP_RepairTorch polish: reimport mesh, icon, montage, Niagara flame, EffectAnchor.
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/author_repair_torch.py
# Prefers closed Editor. Runs use-anim author if montage missing.

from __future__ import annotations

import unreal

BP_DIR = "/Game/Blueprints/Items"
BP_NAME = "BP_RepairTorch"
BP_PATH = f"{BP_DIR}/{BP_NAME}"
MESH_PATH = "/Game/Meshes/EngineerTraining/SM_RepairTorch"
MESH_FBX = unreal.Paths.project_content_dir() + "Meshes/EngineerTraining/SM_RepairTorch.fbx"
FLAME_MESH_PATH = "/Game/Meshes/EngineerTraining/SM_RepairTorch_Flame"
FLAME_MESH_FBX = unreal.Paths.project_content_dir() + "Meshes/EngineerTraining/SM_RepairTorch_Flame.fbx"
ICON_PATH = "/Game/UI/Icons/T_Icon_RepairTorch"
ICON_PNG = unreal.Paths.project_content_dir() + "UI/Icons/T_Icon_RepairTorch.png"
MONTAGE_PATH = "/Game/Characters/Mannequins/Anims/Unarmed/AM_RepairTorch_Use"
FX_DIR = "/Game/FX"
FX_PATH = f"{FX_DIR}/NS_RepairTorch_Flame"
FX_SRC = "/Niagara/DefaultAssets/DefaultSystem"

# Blender FX_Flame local (bx, by, bz) → UE (bx, -by, bz) after convert_scene.
EFFECT_ANCHOR_UE = unreal.Vector(0.0, 7.52, 40.95)


def log(msg: str) -> None:
    unreal.log(f"[RepairTorch] {msg}")


def import_static_fbx(fbx_path: str, dest_path: str, dest_name: str, import_materials: bool = True):
    if not unreal.Paths.file_exists(fbx_path):
        log(f"missing FBX {fbx_path}")
        return unreal.EditorAssetLibrary.load_asset(f"{dest_path}/{dest_name}")

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = dest_path
    task.destination_name = dest_name
    task.replace_existing = True
    task.automated = True
    task.save = True

    options = unreal.FbxImportUI()
    options.import_mesh = True
    options.import_as_skeletal = False
    options.import_materials = import_materials
    options.import_textures = False
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    options.static_mesh_import_data.set_editor_property("combine_meshes", True)
    options.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
    options.static_mesh_import_data.set_editor_property("import_uniform_scale", 1.0)
    options.static_mesh_import_data.set_editor_property("convert_scene", True)
    options.static_mesh_import_data.set_editor_property("force_front_x_axis", False)
    task.options = options
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset = unreal.EditorAssetLibrary.load_asset(f"{dest_path}/{dest_name}")
    log(f"imported {dest_name} → {asset}")
    return asset


def reimport_mesh():
    return import_static_fbx(
        MESH_FBX,
        "/Game/Meshes/EngineerTraining",
        "SM_RepairTorch",
        import_materials=True,
    )


def reimport_flame_mesh():
    return import_static_fbx(
        FLAME_MESH_FBX,
        "/Game/Meshes/EngineerTraining",
        "SM_RepairTorch_Flame",
        import_materials=True,
    )


def import_icon():
    if not unreal.Paths.file_exists(ICON_PNG):
        log(f"missing icon png {ICON_PNG}")
        return unreal.EditorAssetLibrary.load_asset(ICON_PATH) if unreal.EditorAssetLibrary.does_asset_exist(ICON_PATH) else None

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
    if tex and hasattr(tex, "set_editor_property"):
        try:
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        except Exception:
            pass
        try:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        except Exception:
            try:
                tex.set_editor_property(
                    "compression_settings",
                    unreal.TextureCompressionSettings.TC_DEFAULT,
                )
            except Exception:
                pass
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
    log(f"icon → {tex}")
    return tex


def ensure_flame_system():
    """Plasma look = UseFlameMesh + PointLight. Do NOT use Engine DefaultSystem (huge white sprites)."""
    log("PrimaryUseVFX skipped (use flame mesh + light only)")
    return None


def ensure_use_montage():
    if unreal.EditorAssetLibrary.does_asset_exist(MONTAGE_PATH):
        return unreal.EditorAssetLibrary.load_asset(MONTAGE_PATH)
    log("montage missing — run author_repair_torch_use.py first or inline")
    try:
        import author_repair_torch_use as use_mod

        use_mod.main()
    except Exception as exc:
        log(f"inline use author failed: {exc}")
    return unreal.EditorAssetLibrary.load_asset(MONTAGE_PATH)


def main() -> None:
    log("start")
    parent = unreal.load_class(None, "/Script/SpaceshipCrew.EquippableItem")
    if not parent:
        log("AEquippableItem missing. Compile C++ first.")
        return

    mesh = reimport_mesh()
    flame_mesh = reimport_flame_mesh()
    icon = import_icon()
    flame = ensure_flame_system()
    montage = ensure_use_montage()

    if not unreal.EditorAssetLibrary.does_asset_exist(BP_PATH):
        unreal.EditorAssetLibrary.make_directory(BP_DIR)
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        blueprint = tools.create_asset(BP_NAME, BP_DIR, unreal.Blueprint, factory)
    else:
        blueprint = unreal.EditorAssetLibrary.load_asset(BP_PATH)

    if not blueprint:
        log("failed to create/load blueprint")
        return

    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    generated = unreal.load_object(None, f"{BP_PATH}.{BP_NAME}_C")
    if not generated:
        log("generated class missing — rebuild C++ / hot reload?")
        return

    cdo = unreal.get_default_object(generated)
    display = cdo.get_editor_property("display_mesh")
    if display and mesh:
        display.set_static_mesh(mesh)
        display.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, 0.0))
        display.set_editor_property("relative_rotation", unreal.Rotator(0.0, 0.0, 0.0))
        display.set_editor_property("relative_scale3d", unreal.Vector(1.0, 1.0, 1.0))

    cdo.set_editor_property("display_name", "Горелка")
    cdo.set_editor_property("prompt_text", "Взять")
    try:
        cdo.set_editor_property("supports_secondary_action", False)
    except Exception:
        try:
            cdo.set_editor_property("b_supports_secondary_action", False)
        except Exception as exc:
            log(f"secondary flag skipped: {exc}")

    cdo.set_editor_property("hand_socket_name", "hand_r")
    # Grip origin; tip along +Z in mesh — slight palm offset for Manny hand_r.
    cdo.set_editor_property("held_relative_location", unreal.Vector(6.0, 3.0, -2.0))
    cdo.set_editor_property("held_relative_rotation", unreal.Rotator(0.0, 90.0, 10.0))

    if icon:
        cdo.set_editor_property("inventory_icon", icon)
    if montage:
        cdo.set_editor_property("character_use_montage", montage)
    if flame:
        try:
            cdo.set_editor_property("primary_use_vfx", flame)
            got = cdo.get_editor_property("primary_use_vfx")
            log(f"PrimaryUseVFX → {got}")
            if got is None:
                raise RuntimeError("primary_use_vfx still None after set")
        except Exception as exc:
            log(f"PrimaryUseVFX assign failed: {exc}")
            try:
                use_vfx = cdo.get_editor_property("use_vfx_component")
                if use_vfx:
                    use_vfx.set_asset(flame)
                    log(f"fallback UseVFXComponent.set_asset → {use_vfx.get_asset()}")
            except Exception as exc2:
                log(f"UseVFXComponent fallback failed: {exc2}")
    try:
        cdo.set_editor_property("primary_use_vfx_duration", 1.2)
    except Exception:
        pass

    effect = cdo.get_editor_property("effect_anchor")
    if effect:
        effect.set_editor_property("relative_location", EFFECT_ANCHOR_UE)
        effect.set_editor_property("relative_rotation", unreal.Rotator(pitch=-25.0, yaw=0.0, roll=0.0))
        log(f"EffectAnchor → {EFFECT_ANCHOR_UE}")

    flame_comp = cdo.get_editor_property("use_flame_mesh")
    if flame_comp and flame_mesh:
        try:
            flame_comp.set_editor_property("static_mesh", flame_mesh)
        except Exception:
            flame_comp.set_static_mesh(flame_mesh)
        flame_comp.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, 0.0))
        flame_comp.set_editor_property("relative_rotation", unreal.Rotator(0.0, 0.0, 0.0))
        flame_comp.set_editor_property("relative_scale3d", unreal.Vector(1.0, 1.0, 1.0))
        flame_comp.set_visibility(False)
        flame_comp.set_hidden_in_game(True)
        log(f"UseFlameMesh → {flame_comp.get_editor_property('static_mesh')}")

    volume = cdo.get_editor_property("interaction_volume")
    if volume:
        volume.set_box_extent(unreal.Vector(40.0, 40.0, 55.0))
        volume.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, 20.0))

    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(blueprint)
    log(f"done → {BP_PATH} saved={saved}")


if __name__ == "__main__":
    main()
