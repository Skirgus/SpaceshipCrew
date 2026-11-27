# Oxygen tank module, bridge readout panel, and TrainingVessel roof mount.
# Editor must be closed. Output Log: py "H:/Projects/SpaceshipCrew/Content/Python/author_oxygen_tank.py"

from __future__ import annotations

import json
import os
import sys

import unreal

sys.path.insert(0, unreal.Paths.project_content_dir() + "Python")
from ship_builder_grid import PANEL_XY, PANEL_Z

MESH_DIR = "/Game/Meshes/OxygenTank"
MESH_NAME = "SM_OxygenTank_Shell"
MODULE_DIR = "/Game/Data/ShipModules"
MODULE_ID = "OxygenTank_Training_01"
OVERRIDE_NAME = MODULE_ID + "_VisualOverride"
BRIDGE_OVERRIDE = "/Game/Data/ShipModules/Bridge_Training_01_VisualOverride"
ENGINEERING_OVERRIDE = "/Game/Data/ShipModules/Corridor_CustomPanels_01_VisualOverride"
SHIP_JSON = os.path.join(unreal.Paths.project_content_dir(), "Data", "Ships", "TrainingVessel.json")
MAT_DIR = "/Game/Materials/OxygenTank"


def import_mesh():
    fbx_path = os.path.join(
        unreal.Paths.project_content_dir(), "Meshes", "OxygenTank", MESH_NAME + ".fbx"
    )
    if not os.path.isfile(fbx_path):
        unreal.log_error("[OxygenTank] FBX missing: %s" % fbx_path)
        return None

    unreal.EditorAssetLibrary.make_directory(MESH_DIR)
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = MESH_DIR
    task.destination_name = MESH_NAME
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
    options.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
    options.static_mesh_import_data.set_editor_property("import_uniform_scale", 1.0)
    options.static_mesh_import_data.set_editor_property("convert_scene", True)
    task.options = options

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.EditorAssetLibrary.load_asset("%s/%s" % (MESH_DIR, MESH_NAME))
    if not mesh:
        unreal.log_error("[OxygenTank] import failed")
        return None
    extent = mesh.get_bounds().box_extent * 2.0
    origin = mesh.get_bounds().origin
    unreal.log(
        "[OxygenTank] size=(%.1f,%.1f,%.1f) origin=(%.1f,%.1f,%.1f)"
        % (extent.x, extent.y, extent.z, origin.x, origin.y, origin.z)
    )
    return mesh


def ensure_material(name, rgb, metallic, rough):
    if not unreal.EditorAssetLibrary.does_directory_exist(MAT_DIR):
        unreal.EditorAssetLibrary.make_directory(MAT_DIR)
    path = "%s/%s" % (MAT_DIR, name)
    mat = unreal.EditorAssetLibrary.load_asset(path)
    if not mat:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew()
        )
        color = unreal.MaterialEditingLibrary.create_material_expression(
            mat, unreal.MaterialExpressionConstant3Vector, -350, 0
        )
        color.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
        unreal.MaterialEditingLibrary.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
        metal = unreal.MaterialEditingLibrary.create_material_expression(
            mat, unreal.MaterialExpressionConstant, -350, 180
        )
        metal.set_editor_property("r", float(metallic))
        unreal.MaterialEditingLibrary.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
        roughness = unreal.MaterialEditingLibrary.create_material_expression(
            mat, unreal.MaterialExpressionConstant, -350, 320
        )
        roughness.set_editor_property("r", float(rough))
        unreal.MaterialEditingLibrary.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
        unreal.MaterialEditingLibrary.recompile_material(mat)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def paint_mesh(mesh):
    hull = ensure_material("M_OxygenTank_Hull", (0.78, 0.80, 0.82), 0.72, 0.32)
    band = ensure_material("M_OxygenTank_Band", (0.15, 0.62, 0.28), 0.35, 0.40)
    dark = ensure_material("M_OxygenTank_Metal", (0.12, 0.13, 0.14), 0.85, 0.28)
    # Join order in Blender: dark skirt first, then hull bottles, then green bands.
    slots = [dark, hull, band]
    try:
        count = unreal.EditorStaticMeshLibrary.get_num_static_materials(mesh) if hasattr(unreal, "EditorStaticMeshLibrary") else mesh.get_num_sections(0)
    except Exception:
        count = 3
    for index, mat in enumerate(slots):
        try:
            mesh.set_material(index, mat)
        except Exception as exc:
            unreal.log_warning("[OxygenTank] material slot %d: %s" % (index, exc))
    try:
        meshes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        meshes.remove_collisions(mesh)
        body = mesh.get_editor_property("body_setup")
        if body:
            body.set_editor_property(
                "collision_trace_flag",
                unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE,
            )
    except Exception as exc:
        unreal.log_warning("[OxygenTank] collision: %s" % exc)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)


def make_contacts():
    cell = (1, 1, 1)
    half = unreal.Vector(PANEL_XY * 0.5, PANEL_XY * 0.5, PANEL_Z * 0.5)
    points = []

    def add(face, ix, iy, iz, horizontal):
        point = unreal.ShipModuleContactPoint()
        point.set_editor_property("socket_name", unreal.Name("%s_X%d_Y%d_Z%d" % (face, ix, iy, iz)))
        if face == "Back":
            loc = unreal.Vector(-half.x, 0.0, 0.0)
        elif face == "Front":
            loc = unreal.Vector(half.x, 0.0, 0.0)
        elif face == "Left":
            loc = unreal.Vector(0.0, -half.y, 0.0)
        elif face == "Right":
            loc = unreal.Vector(0.0, half.y, 0.0)
        elif face == "Bottom":
            loc = unreal.Vector(0.0, 0.0, -half.z)
        else:
            loc = unreal.Vector(0.0, 0.0, half.z)
        point.set_editor_property("relative_location", loc)
        socket_type = (
            unreal.ShipModuleSocketType.HORIZONTAL if horizontal else unreal.ShipModuleSocketType.VERTICAL
        )
        point.set_editor_property("socket_type", socket_type)
        points.append(point)

    add("Back", 0, 0, 0, True)
    add("Front", 0, 0, 0, True)
    add("Left", 0, 0, 0, True)
    add("Right", 0, 0, 0, True)
    add("Bottom", 0, 0, 0, False)
    add("Top", 0, 0, 0, False)
    return points


def create_or_load(asset_name, asset_class, factory_name):
    full = "%s/%s" % (MODULE_DIR, asset_name)
    existing = unreal.EditorAssetLibrary.load_asset(full)
    if existing:
        return existing
    factory_cls = getattr(unreal, factory_name, None)
    factory = factory_cls() if factory_cls else unreal.DataAssetFactory()
    created = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        asset_name, MODULE_DIR, asset_class, factory
    )
    if created:
        return created
    src = {
        "ShipModuleDefinition": "/Game/Data/ShipModules/Corridor_CustomPanels_01",
        "ShipModuleVisualOverride": "/Game/Data/ShipModules/Corridor_CustomPanels_01_VisualOverride",
    }.get(asset_class.__name__)
    if src and unreal.EditorAssetLibrary.does_asset_exist(src):
        return unreal.EditorAssetLibrary.duplicate_asset(src, full)
    return None


def author_module(mesh):
    definition = create_or_load(MODULE_ID, unreal.ShipModuleDefinition, "ShipModuleDefinitionFactory")
    override = create_or_load(OVERRIDE_NAME, unreal.ShipModuleVisualOverride, "ShipModuleVisualOverrideFactory")
    if not definition or not override:
        unreal.log_error("[OxygenTank] failed to create definition")
        return False

    part = unreal.ShipModuleVisualPart()
    part.set_editor_property("mesh", mesh)
    transform = unreal.Transform()
    transform.translation = unreal.Vector(0.0, 0.0, 0.0)
    transform.rotation = unreal.Quat(0.0, 0.0, 0.0, 1.0)
    transform.scale3d = unreal.Vector(1.0, 1.0, 1.0)
    part.set_editor_property("relative_transform", transform)
    override.set_editor_property("visual_parts", [part])
    override.set_editor_property("override_contact_points", False)
    unreal.EditorAssetLibrary.save_loaded_asset(override)

    definition.set_editor_property("module_id", unreal.Name(MODULE_ID))
    definition.set_editor_property("display_name", unreal.Text("Кислородный бак"))
    definition.set_editor_property(
        "description",
        unreal.Text("Внешний резервуар кислорода. Внутрь прохода нет."),
    )
    definition.set_editor_property("module_type", unreal.ShipModuleType.OXYGEN_TANK)
    definition.set_editor_property("cell_size", unreal.IntVector(1, 1, 1))
    definition.set_editor_property("has_interior", False)
    definition.set_editor_property("mass", 800.0)
    definition.set_editor_property("credit_cost", 400)
    definition.set_editor_property("oxygen_capacity", 3600.0)
    definition.set_editor_property("visual_override", override)
    definition.set_editor_property("contact_points", make_contacts())
    unreal.EditorAssetLibrary.save_loaded_asset(definition)
    unreal.log("[OxygenTank] module authored, capacity 3600, no interior")
    return True


def _without_oxygen_panel(override):
    kept = []
    for item in override.get_editor_property("equipment_placements"):
        item_class = item.get_editor_property("equipment_class")
        class_name = item_class.get_name() if item_class else ""
        if "OxygenReadoutPanel" not in class_name:
            kept.append(item)
    return kept


def place_panel():
    panel_class = unreal.load_class(None, "/Script/SpaceshipCrew.OxygenReadoutPanel")
    if not panel_class:
        unreal.log_error("[OxygenTank] AOxygenReadoutPanel is missing. Compile C++ first.")
        return False

    bridge = unreal.EditorAssetLibrary.load_asset(BRIDGE_OVERRIDE)
    engineering = unreal.EditorAssetLibrary.load_asset(ENGINEERING_OVERRIDE)
    if not bridge or not engineering:
        unreal.log_error("[OxygenTank] missing bridge or engineering visual override")
        return False

    bridge.set_editor_property("equipment_placements", _without_oxygen_panel(bridge))
    unreal.EditorAssetLibrary.save_loaded_asset(bridge)

    placement = unreal.ShipModuleEquipmentPlacement()
    placement.set_editor_property("equipment_class", panel_class)
    transform = unreal.Transform()
    # Правая стена коридора, середина отсека, на высоте груди. Лицом в комнату (−Y).
    transform.translation = unreal.Vector(0.0, 370.0, -40.0)
    transform.rotation = unreal.Quat(0.0, 0.0, 0.0, 1.0)
    transform.scale3d = unreal.Vector(1.0, 1.0, 1.0)
    placement.set_editor_property("relative_transform", transform)

    kept = _without_oxygen_panel(engineering)
    kept.append(placement)
    engineering.set_editor_property("equipment_placements", kept)
    unreal.EditorAssetLibrary.save_loaded_asset(engineering)
    unreal.log("[OxygenTank] panel placed in engineering at (0, 370, -40)")
    return True


def update_ship_json():
    if not os.path.isfile(SHIP_JSON):
        unreal.log_error("[OxygenTank] missing %s" % SHIP_JSON)
        return False
    with open(SHIP_JSON, "r", encoding="utf-8") as handle:
        document = json.load(handle)
    layout = document.setdefault("ModuleLayout", {})
    module_ids = layout.setdefault("ModuleIds", [])
    if MODULE_ID not in module_ids:
        module_ids.append(MODULE_ID)
    placed = layout.setdefault("PlacedModules", [])
    placed = [item for item in placed if item.get("InstanceId") != "TV_Oxygen"]
    placed.append(
        {
            "InstanceId": "TV_Oxygen",
            "ModuleId": MODULE_ID,
            "GridPos": {"X": 3, "Y": 0, "Z": 1},
            "YawStep": 0,
        }
    )
    layout["PlacedModules"] = placed
    connections = layout.setdefault("Connections", [])
    connections = [
        item
        for item in connections
        if item.get("ModuleAInstanceId") != "TV_Oxygen" and item.get("ModuleBInstanceId") != "TV_Oxygen"
    ]
    connections.append(
        {
            "ModuleAInstanceId": "TV_Engineering",
            "ModuleASocketName": "Top_X0_Y0_Z0",
            "ModuleBInstanceId": "TV_Oxygen",
            "ModuleBSocketName": "Bottom_X0_Y0_Z0",
        }
    )
    layout["Connections"] = connections
    with open(SHIP_JSON, "w", encoding="utf-8", newline="\n") as handle:
        json.dump(document, handle, ensure_ascii=False, indent="\t")
        handle.write("\n")
    unreal.log("[OxygenTank] TrainingVessel tank is on the engineering roof")
    return True


def main():
    unreal.log("[OxygenTank] start")
    mesh = import_mesh()
    if not mesh:
        return
    paint_mesh(mesh)
    if not author_module(mesh):
        return
    if not place_panel():
        return
    update_ship_json()
    unreal.log("[OxygenTank] done")


if os.environ.get("OXYGEN_PLACE_ONLY") == "1":
    unreal.log("[OxygenTank] place only")
    place_panel()
else:
    main()
