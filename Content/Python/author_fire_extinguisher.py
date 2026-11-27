# BP_FireExtinguisher: mesh, icon, spray, use montage, RMB aim.
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/author_fire_extinguisher.py

from __future__ import annotations

import unreal

BP_DIR = "/Game/Blueprints/Items"
BP_NAME = "BP_FireExtinguisher"
BP_PATH = f"{BP_DIR}/{BP_NAME}"
MESH_DIR = "/Game/Meshes/EngineerTraining"
MESH_NAME = "SM_FireExtinguisher"
SPRAY_NAME = "SM_FireExtinguisher_Spray"
MESH_FBX = unreal.Paths.project_content_dir() + "Meshes/EngineerTraining/SM_FireExtinguisher.fbx"
SPRAY_FBX = unreal.Paths.project_content_dir() + "Meshes/EngineerTraining/SM_FireExtinguisher_Spray.fbx"
ICON_PATH = "/Game/UI/Icons/T_Icon_FireExtinguisher"
ICON_PNG = unreal.Paths.project_content_dir() + "UI/Icons/T_Icon_FireExtinguisher.png"
MONTAGE_PATH = "/Game/Characters/Mannequins/Anims/Unarmed/AM_FireExtinguisher_Use"
GRIP_PATH = "/Game/Characters/Mannequins/Anims/Unarmed/AM_RepairTorch_Grip"
MAT_DIR = "/Game/Materials/Items"
SPRAY_MAT_PATH = f"{MAT_DIR}/M_FireExtinguisher_Spray"
# Blender horn (0, -4.2, 22) cm → UE (x, -y, z) after convert_scene.
EFFECT_ANCHOR_UE = unreal.Vector(0.0, 4.2, 22.0)


def log(msg: str) -> None:
    unreal.log(f"[FireExtinguisher] {msg}")


def import_static_fbx(fbx_path: str, dest_name: str, import_materials: bool, collision: bool, scale: float):
    if not unreal.Paths.file_exists(fbx_path):
        log(f"missing FBX {fbx_path}")
        return unreal.EditorAssetLibrary.load_asset(f"{MESH_DIR}/{dest_name}")

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = MESH_DIR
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
    options.static_mesh_import_data.set_editor_property("auto_generate_collision", collision)
    options.static_mesh_import_data.set_editor_property("import_uniform_scale", scale)
    options.static_mesh_import_data.set_editor_property("convert_scene", True)
    options.static_mesh_import_data.set_editor_property("force_front_x_axis", False)
    task.options = options
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset = unreal.EditorAssetLibrary.load_asset(f"{MESH_DIR}/{dest_name}")
    log(f"imported {dest_name} scale={scale} → {asset}")
    return asset


def mesh_height(mesh) -> float:
    if not mesh:
        return 0.0
    bounds = mesh.get_bounds()
    return float(bounds.box_extent.z) * 2.0


def import_body():
    mesh = import_static_fbx(MESH_FBX, MESH_NAME, True, True, 1.0)
    height = mesh_height(mesh)
    log(f"body height {height:.1f} cm")
    if height > 120.0:
        mesh = import_static_fbx(MESH_FBX, MESH_NAME, True, True, 0.01)
        log(f"body height after 0.01 → {mesh_height(mesh):.1f} cm")
    elif 0.0 < height < 8.0:
        mesh = import_static_fbx(MESH_FBX, MESH_NAME, True, True, 100.0)
        log(f"body height after 100 → {mesh_height(mesh):.1f} cm")
    return mesh


def import_icon():
    if not unreal.Paths.file_exists(ICON_PNG):
        log(f"missing icon png {ICON_PNG}")
        return unreal.EditorAssetLibrary.load_asset(ICON_PATH) if unreal.EditorAssetLibrary.does_asset_exist(ICON_PATH) else None

    unreal.EditorAssetLibrary.make_directory("/Game/UI/Icons")
    task = unreal.AssetImportTask()
    task.filename = ICON_PNG
    task.destination_path = "/Game/UI/Icons"
    task.destination_name = "T_Icon_FireExtinguisher"
    task.replace_existing = True
    task.automated = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.EditorAssetLibrary.load_asset(ICON_PATH)
    if tex:
        try:
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        except Exception:
            pass
        try:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        except Exception:
            pass
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
    log(f"icon → {tex}")
    return tex


def ensure_use_montage():
    if unreal.EditorAssetLibrary.does_asset_exist(MONTAGE_PATH):
        return unreal.EditorAssetLibrary.load_asset(MONTAGE_PATH)
    try:
        import author_fire_extinguisher_use as use_mod

        use_mod.main()
    except Exception as exc:
        log(f"import use author failed: {exc}")
        script = unreal.Paths.project_content_dir() + "Python/author_fire_extinguisher_use.py"
        try:
            scope = {"__name__": "author_fire_extinguisher_use"}
            exec(compile(open(script, encoding="utf-8").read(), script, "exec"), scope)
            scope["main"]()
        except Exception as exc2:
            log(f"exec use author failed: {exc2}")
    if unreal.EditorAssetLibrary.does_asset_exist(MONTAGE_PATH):
        return unreal.EditorAssetLibrary.load_asset(MONTAGE_PATH)
    return None


def ensure_spray_material():
    unreal.EditorAssetLibrary.make_directory(MAT_DIR)
    mat = unreal.EditorAssetLibrary.load_asset(SPRAY_MAT_PATH) if unreal.EditorAssetLibrary.does_asset_exist(SPRAY_MAT_PATH) else None
    if mat is None:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "M_FireExtinguisher_Spray",
            MAT_DIR,
            unreal.Material,
            unreal.MaterialFactoryNew(),
        )
    if mat is None:
        log("spray material missing")
        return None

    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    unreal.MaterialEditingLibrary.delete_all_material_expressions(mat)
    color = unreal.MaterialEditingLibrary.create_material_expression(
        mat, unreal.MaterialExpressionConstant3Vector, -240, 0
    )
    color.set_editor_property("constant", unreal.LinearColor(0.82, 0.93, 1.0, 1.0))
    unreal.MaterialEditingLibrary.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    opacity = unreal.MaterialEditingLibrary.create_material_expression(
        mat, unreal.MaterialExpressionConstant, -240, 160
    )
    opacity.set_editor_property("r", 0.28)
    unreal.MaterialEditingLibrary.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    unreal.MaterialEditingLibrary.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log(f"spray material → {SPRAY_MAT_PATH}")
    return mat


def set_bool(cdo, names, value: bool) -> None:
    for name in names:
        try:
            cdo.set_editor_property(name, value)
            return
        except Exception:
            continue
    log(f"bool skipped {names}")


def main() -> None:
    log("start")
    parent = unreal.load_class(None, "/Script/SpaceshipCrew.FireExtinguisher")
    if not parent:
        log("AFireExtinguisher missing. Compile C++ first.")
        return

    mesh = import_body()
    spray_mesh = import_static_fbx(SPRAY_FBX, SPRAY_NAME, False, False, 1.0)
    spray_height = mesh_height(spray_mesh)
    log(f"spray length {spray_height:.1f} cm")
    if spray_height > 120.0:
        spray_mesh = import_static_fbx(SPRAY_FBX, SPRAY_NAME, False, False, 0.01)
    elif 0.0 < spray_height < 8.0:
        spray_mesh = import_static_fbx(SPRAY_FBX, SPRAY_NAME, False, False, 100.0)
    icon = import_icon()
    montage = ensure_use_montage()
    spray_mat = ensure_spray_material()
    grip = unreal.EditorAssetLibrary.load_asset(GRIP_PATH) if unreal.EditorAssetLibrary.does_asset_exist(GRIP_PATH) else None

    if spray_mesh and spray_mat:
        try:
            spray_mesh.set_material(0, spray_mat)
            unreal.EditorAssetLibrary.save_loaded_asset(spray_mesh)
        except Exception as exc:
            log(f"spray mesh material skipped: {exc}")

    if not unreal.EditorAssetLibrary.does_asset_exist(BP_PATH):
        unreal.EditorAssetLibrary.make_directory(BP_DIR)
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            BP_NAME, BP_DIR, unreal.Blueprint, factory
        )
    else:
        blueprint = unreal.EditorAssetLibrary.load_asset(BP_PATH)

    if not blueprint:
        log("failed to create/load blueprint")
        return

    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    generated = unreal.load_object(None, f"{BP_PATH}.{BP_NAME}_C")
    if not generated:
        log("generated class missing")
        return

    cdo = unreal.get_default_object(generated)
    display = cdo.get_editor_property("display_mesh")
    if display and mesh:
        display.set_static_mesh(mesh)
        display.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, 0.0))
        display.set_editor_property("relative_rotation", unreal.Rotator(0.0, 0.0, 0.0))
        display.set_editor_property("relative_scale3d", unreal.Vector(1.0, 1.0, 1.0))

    cdo.set_editor_property("display_name", "Огнетушитель")
    cdo.set_editor_property("prompt_text", "Взять")
    set_bool(cdo, ("primary_use_is_held", "b_primary_use_is_held"), True)
    set_bool(cdo, ("repairs_module_damage", "b_repairs_module_damage"), False)
    set_bool(cdo, ("aims_on_secondary_hold", "b_aims_on_secondary_hold"), True)
    set_bool(cdo, ("supports_secondary_action", "b_supports_secondary_action"), True)
    cdo.set_editor_property("hand_socket_name", "grip_r")
    cdo.set_editor_property("held_relative_location", unreal.Vector(0.0, 0.0, 0.0))
    # Positional Rotator() is (roll, pitch, yaw) and turns the nozzle sideways.
    cdo.set_editor_property("held_relative_rotation", unreal.Rotator(pitch=0.0, yaw=90.0, roll=0.0))
    cdo.set_editor_property("use_relative_rotation", unreal.Rotator(pitch=0.0, yaw=90.0, roll=90.0))

    if icon:
        cdo.set_editor_property("inventory_icon", icon)
    if montage:
        cdo.set_editor_property("character_use_montage", montage)
    if grip:
        cdo.set_editor_property("character_equip_montage", grip)
        log("equip montage → grip")

    effect = cdo.get_editor_property("effect_anchor")
    if effect:
        effect.set_editor_property("relative_location", EFFECT_ANCHOR_UE)
        effect.set_editor_property("relative_rotation", unreal.Rotator(0.0, 0.0, 0.0))

    flame = cdo.get_editor_property("use_flame_mesh")
    if flame and spray_mesh:
        try:
            flame.set_static_mesh(spray_mesh)
        except Exception:
            flame.set_editor_property("static_mesh", spray_mesh)
        flame.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, 0.0))
        flame.set_editor_property("relative_rotation", unreal.Rotator(0.0, 0.0, 0.0))
        flame.set_editor_property("relative_scale3d", unreal.Vector(1.0, 1.0, 1.0))
        if spray_mat:
            try:
                flame.set_material(0, spray_mat)
            except Exception as exc:
                log(f"flame material skipped: {exc}")
        flame.set_visibility(False)
        flame.set_hidden_in_game(True)
        log(f"UseFlameMesh → {flame.get_editor_property('static_mesh')}")

    volume = cdo.get_editor_property("interaction_volume")
    if volume:
        volume.set_editor_property("relative_scale3d", unreal.Vector(1.0, 1.0, 1.0))
        volume.set_editor_property("relative_location", unreal.Vector(0.0, 2.0, -2.0))
        volume.set_box_extent(unreal.Vector(16.0, 16.0, 28.0))

    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(blueprint)
    if mesh:
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    log(f"done → {BP_PATH} saved={saved} body_height={mesh_height(mesh):.1f}")


if __name__ == "__main__":
    main()
