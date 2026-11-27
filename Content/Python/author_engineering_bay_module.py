# Import EngineeringBay FBX and author EngineeringBay_01 (CellSize 2x2x1).
# Run in Editor Output Log:
#   py "H:/Projects/SpaceshipCrew/Content/Python/author_engineering_bay_module.py"
# Or UnrealEditor-Cmd with Editor closed.

import unreal
import os

MESH_DIR = "/Game/Meshes/EngineeringBay"
FBX_DIR = unreal.Paths.project_content_dir() + "Meshes/EngineeringBay/"
VO_PATH = "/Game/Data/ShipModules/EngineeringBay_01_VisualOverride"
DEF_PATH = "/Game/Data/ShipModules/EngineeringBay_01"
CORRIDOR_MESH = "/Game/Meshes/CorridorPanels"

MESH_NAMES = [
    "SM_EngBay_Floor_800",
    "SM_EngBay_Ceiling_800",
    "SM_EngBay_Wall_Back",
    "SM_EngBay_Wall_Left",
    "SM_EngBay_Wall_Right",
    "SM_EngBay_Wall_Front_L",
    "SM_EngBay_Wall_Front_R",
    "SM_EngineeringBay_Interior_2x2",
]


def import_mesh(mesh_name: str, uniform_scale: float):
    path = f"{MESH_DIR}/{mesh_name}"
    fbx_path = FBX_DIR + mesh_name + ".fbx"
    if not os.path.isfile(fbx_path):
        unreal.log_warning(f"FBX missing: {fbx_path}")
        return unreal.EditorAssetLibrary.load_asset(path)

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = MESH_DIR
    task.destination_name = mesh_name
    task.replace_existing = True
    task.automated = True
    task.save = True

    options = unreal.FbxImportUI()
    options.import_mesh = True
    options.import_as_skeletal = False
    options.import_materials = False
    options.import_textures = False
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    options.static_mesh_import_data.set_editor_property("combine_meshes", True)
    options.static_mesh_import_data.set_editor_property("auto_generate_collision", True)
    options.static_mesh_import_data.set_editor_property("import_uniform_scale", uniform_scale)
    options.static_mesh_import_data.set_editor_property("convert_scene", True)
    task.options = options

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.EditorAssetLibrary.load_asset(path)
    if mesh:
        e = mesh.get_bounds().box_extent * 2.0
        unreal.log(f"Imported {mesh_name} extent=({e.x:.1f}, {e.y:.1f}, {e.z:.1f}) scale={uniform_scale}")
        unreal.EditorAssetLibrary.save_asset(mesh.get_path_name(), only_if_is_dirty=False)
    return mesh


def pick_scale_for_floor():
    """Floor should be ~800x800 cm. Try common FBX unit scales."""
    for scale in (1.0, 100.0, 0.01):
        mesh = import_mesh("SM_EngBay_Floor_800", scale)
        if not mesh:
            continue
        e = mesh.get_bounds().box_extent * 2.0
        if 700.0 < e.x < 900.0 and 700.0 < e.y < 900.0:
            return scale
    return 1.0


def make_tr(location, yaw_deg=0.0):
    tr = unreal.Transform()
    tr.translation = unreal.Vector(*location)
    tr.rotation = unreal.Rotator(0.0, yaw_deg, 0.0).quaternion()
    tr.scale3d = unreal.Vector(1.0, 1.0, 1.0)
    return tr


def make_part(mesh, location, yaw_deg=0.0, wall_socket=None, opening_mesh=None):
    part = unreal.ShipModuleVisualPart()
    if mesh:
        part.set_editor_property("mesh", mesh)
    part.set_editor_property("relative_transform", make_tr(location, yaw_deg))
    if wall_socket:
        part.set_editor_property("wall_socket_name", unreal.Name(wall_socket))
        part.set_editor_property("opening_kind", unreal.ShipModuleWallOpeningKind.PASSAGE)
        if opening_mesh:
            part.set_editor_property("opening_mesh", opening_mesh)
        part.set_editor_property("airtight_when_closed", True)
        part.set_editor_property("affects_oxygen_volume", True)
    return part


def create_or_load_asset(asset_name: str, package_path: str, asset_class, factory_name: str):
    full_path = f"{package_path}/{asset_name}"
    if unreal.EditorAssetLibrary.does_asset_exist(full_path):
        return unreal.EditorAssetLibrary.load_asset(full_path)

    factory_class = getattr(unreal, factory_name, None)
    if factory_class:
        try:
            return unreal.AssetToolsHelpers.get_asset_tools().create_asset(
                asset_name, package_path, asset_class, factory_class()
            )
        except Exception as exc:
            unreal.log_warning(f"create_asset {asset_name}: {exc}")

    # Fallback: duplicate known corridor assets
    fallbacks = {
        "ShipModuleDefinition": "/Game/Data/ShipModules/Corridor_CustomPanels_01",
        "ShipModuleVisualOverride": "/Game/Data/ShipModules/Corridor_CustomPanels_01_VisualOverride",
    }
    source = fallbacks.get(asset_class.__name__)
    if source and unreal.EditorAssetLibrary.does_asset_exist(source):
        return unreal.EditorAssetLibrary.duplicate_asset(source, package_path, asset_name)
    return None


def main():
    unreal.log("=== author_engineering_bay_module start ===")
    if not unreal.EditorAssetLibrary.does_directory_exist(MESH_DIR):
        unreal.EditorAssetLibrary.make_directory(MESH_DIR)

    scale = pick_scale_for_floor()
    unreal.log(f"Using import_uniform_scale={scale}")

    meshes = {}
    for name in MESH_NAMES:
        meshes[name] = import_mesh(name, scale)

    floor = meshes.get("SM_EngBay_Floor_800")
    ceiling = meshes.get("SM_EngBay_Ceiling_800")
    wall_back = meshes.get("SM_EngBay_Wall_Back")
    wall_left = meshes.get("SM_EngBay_Wall_Left")
    wall_right = meshes.get("SM_EngBay_Wall_Right")
    wall_fl = meshes.get("SM_EngBay_Wall_Front_L")
    wall_fr = meshes.get("SM_EngBay_Wall_Front_R")

    door_fb = unreal.EditorAssetLibrary.load_asset(f"{CORRIDOR_MESH}/SM_Wall_Door_FB_400x300")

    if not all([floor, ceiling, wall_back, wall_left, wall_right]):
        unreal.log_error("Missing core EngineeringBay meshes after import")
        return

    if not unreal.EditorAssetLibrary.does_directory_exist("/Game/Data/ShipModules"):
        unreal.EditorAssetLibrary.make_directory("/Game/Data/ShipModules")

    definition = create_or_load_asset(
        "EngineeringBay_01",
        "/Game/Data/ShipModules",
        unreal.ShipModuleDefinition,
        "ShipModuleDefinitionFactory",
    )
    override = create_or_load_asset(
        "EngineeringBay_01_VisualOverride",
        "/Game/Data/ShipModules",
        unreal.ShipModuleVisualOverride,
        "ShipModuleVisualOverrideFactory",
    )
    if not definition or not override:
        unreal.log_error("Failed to create/load Definition/VisualOverride")
        return

    # Parts: meshes positioned in Blender. Dock sockets → пустой OpeningMesh = дыра без
    # «рамки» с кривым transform (иначе дверь оказывается в центре отсека).
    parts = [
        make_part(floor, (0.0, 0.0, 0.0)),
        make_part(ceiling, (0.0, 0.0, 0.0)),
        make_part(wall_left, (0.0, 0.0, 0.0)),
        make_part(wall_right, (0.0, 0.0, 0.0)),
        make_part(wall_back, (0.0, 0.0, 0.0), 0.0, "Back_X0_Y0_Z0", None),
    ]
    if wall_fl:
        parts.append(make_part(wall_fl, (0.0, 0.0, 0.0)))
    if wall_fr:
        parts.append(make_part(wall_fr, (0.0, 0.0, 0.0)))
    # Передний проём уже открыт геометрией (stubs L/R); сокет без глухой стены.
    parts.append(make_part(None, (390.0, -200.0, 0.0), 180.0, "Front_X1_Y0_Z0", None))

    override.set_editor_property("visual_parts", parts)
    unreal.EditorAssetLibrary.save_asset(override.get_path_name(), only_if_is_dirty=False)

    definition.set_editor_property("module_id", unreal.Name("EngineeringBay_01"))
    definition.set_editor_property("display_name", unreal.Text("Инженерный отсек 2×2"))
    definition.set_editor_property("module_type", unreal.ShipModuleType.REACTOR)
    definition.set_editor_property("cell_size", unreal.IntVector(2, 2, 1))
    definition.set_editor_property("has_interior", True)
    definition.set_editor_property("mass", 400.0)
    definition.set_editor_property("credit_cost", 400)
    definition.set_editor_property("visual_override", override)
    try:
        definition.set_editor_property("size", unreal.Vector(1600.0, 1600.0, 400.0))
    except Exception:
        pass

    unreal.EditorAssetLibrary.save_loaded_asset(definition)
    unreal.EditorAssetLibrary.save_loaded_asset(override)
    unreal.log(f"Parts={len(override.get_editor_property('visual_parts') or [])}")
    unreal.log("=== author_engineering_bay_module done ===")


if __name__ == "__main__":
    main()
