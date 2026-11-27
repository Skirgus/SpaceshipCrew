# Place the electricity console beside the oxygen panel on the engineering right wall.
# The dock door toward the reactor stays: Left on the corridor, Right on the reactor.
# Editor must be closed. Output Log:
#   py "H:/Projects/SpaceshipCrew/Content/Python/author_electricity_panel.py"

import unreal

ENGINEERING_OVERRIDE = "/Game/Data/ShipModules/Corridor_CustomPanels_01_VisualOverride"
REACTOR_OVERRIDE = "/Game/Data/ShipModules/Reactor_Training_01_VisualOverride"
DOOR_MESH = "/Game/Meshes/CorridorPanels/SM_Wall_Door_400x300"
SLIDING_DOOR = "/Game/Blueprints/Doors/BP_SlidingDoor"


def _without_electricity_panel(override):
    kept = []
    for item in override.get_editor_property("equipment_placements"):
        item_class = item.get_editor_property("equipment_class")
        class_name = item_class.get_name() if item_class else ""
        if "ElectricityPanel" not in class_name:
            kept.append(item)
    return kept


def _part_mesh_name(part):
    mesh = part.get_editor_property("mesh")
    return mesh.get_name() if mesh else ""


def restore_opening(override, match, socket_name, opening_mesh, door_class):
    """Вернуть стыковочную дверь на стену, у которой сокет был снят."""
    parts = list(override.get_editor_property("visual_parts") or [])
    restored = 0
    for part in parts:
        if not match(part):
            continue
        part.set_editor_property("wall_socket_name", unreal.Name(socket_name))
        part.set_editor_property("opening_kind", unreal.ShipModuleWallOpeningKind.SLIDING_DOOR)
        part.set_editor_property("opening_mesh", opening_mesh)
        part.set_editor_property("opening_actor_class", door_class)
        part.set_editor_property("airtight_when_closed", True)
        part.set_editor_property("affects_oxygen_volume", True)
        restored += 1
        unreal.log("[Electricity] restored sliding door on socket %s" % socket_name)
    override.set_editor_property("visual_parts", parts)
    return restored


def main():
    unreal.log("=== author_electricity_panel start ===")
    panel_class = unreal.load_class(None, "/Script/SpaceshipCrew.ElectricityPanel")
    if not panel_class:
        unreal.log_error("[Electricity] AElectricityPanel is missing. Compile C++ first.")
        return

    engineering = unreal.EditorAssetLibrary.load_asset(ENGINEERING_OVERRIDE)
    if not engineering:
        unreal.log_error("[Electricity] missing engineering visual override")
        return

    door_mesh = unreal.EditorAssetLibrary.load_asset(DOOR_MESH)
    door_class = (
        unreal.EditorAssetLibrary.load_blueprint_class(SLIDING_DOOR)
        if unreal.EditorAssetLibrary.does_asset_exist(SLIDING_DOOR)
        else None
    )
    if not door_mesh or not door_class:
        unreal.log_error("[Electricity] corridor door mesh or BP_SlidingDoor missing")
        return

    restored = restore_opening(
        engineering,
        lambda part: "Wall_Solid" in _part_mesh_name(part)
        and part.get_editor_property("relative_transform").translation.y < -100.0,
        "Left_X0_Y0_Z0",
        door_mesh,
        door_class,
    )
    reactor = unreal.EditorAssetLibrary.load_asset(REACTOR_OVERRIDE)
    if reactor:
        restored += restore_opening(
            reactor,
            lambda part: "Wall_Right" in _part_mesh_name(part),
            "Right_X0_Y0_Z0",
            door_mesh,
            door_class,
        )
        unreal.EditorAssetLibrary.save_loaded_asset(reactor)
    else:
        unreal.log_warning("[Electricity] reactor visual override missing, its door stays closed")

    placement = unreal.ShipModuleEquipmentPlacement()
    placement.set_editor_property("equipment_class", panel_class)
    transform = unreal.Transform()
    # Правая стена, рядом с кислородом (0, 370). Лицом в комнату (−Y), тот же yaw.
    transform.translation = unreal.Vector(110.0, 370.0, -40.0)
    transform.rotation = unreal.Quat(0.0, 0.0, 0.0, 1.0)
    transform.scale3d = unreal.Vector(1.0, 1.0, 1.0)
    placement.set_editor_property("relative_transform", transform)

    kept = _without_electricity_panel(engineering)
    kept.append(placement)
    engineering.set_editor_property("equipment_placements", kept)
    unreal.EditorAssetLibrary.save_loaded_asset(engineering)
    unreal.log("[Electricity] restored %d dock door(s); panel at (110, 370, -40) beside oxygen" % restored)
    unreal.log("=== author_electricity_panel done ===")


if __name__ == "__main__":
    main()
