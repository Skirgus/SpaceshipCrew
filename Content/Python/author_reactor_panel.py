# Seat the reactor mode console on the machine's own screen, facing the door.
# Training also spawns this actor if the override does not already have one.
# Editor Output Log:
#   py "H:/Projects/SpaceshipCrew/Content/Python/author_reactor_panel.py"

import math

import unreal

REACTOR_OVERRIDE = "/Game/Data/ShipModules/Reactor_Training_01_VisualOverride"


def _without_reactor_panel(override):
    kept = []
    for item in override.get_editor_property("equipment_placements") or []:
        item_class = item.get_editor_property("equipment_class")
        class_name = item_class.get_name() if item_class else ""
        if "ReactorModePanel" not in class_name:
            kept.append(item)
    return kept


def main():
    unreal.log("=== author_reactor_panel start ===")
    panel_class = unreal.load_class(None, "/Script/SpaceshipCrew.ReactorModePanel")
    if not panel_class:
        unreal.log_error("[ReactorPanel] AReactorModePanel is missing. Compile C++ first.")
        return

    override = unreal.EditorAssetLibrary.load_asset(REACTOR_OVERRIDE)
    if not override:
        unreal.log_error("[ReactorPanel] missing reactor visual override")
        return

    placement = unreal.ShipModuleEquipmentPlacement()
    placement.set_editor_property("equipment_class", panel_class)
    yaw = math.radians(180.0)
    transform = unreal.Transform()
    # Центр штатного экрана на консоли машины, лицом в проход (+Y).
    transform.translation = unreal.Vector(30.0, -106.5, -100.0)
    transform.rotation = unreal.Quat(0.0, 0.0, math.sin(yaw * 0.5), math.cos(yaw * 0.5))
    transform.scale3d = unreal.Vector(1.0, 1.0, 1.0)
    placement.set_editor_property("relative_transform", transform)

    kept = _without_reactor_panel(override)
    kept.append(placement)
    override.set_editor_property("equipment_placements", kept)
    unreal.EditorAssetLibrary.save_loaded_asset(override)
    unreal.log("[ReactorPanel] mode console on the machine screen at (30, -106.5, -100) yaw 180")
    unreal.log("=== author_reactor_panel done ===")


if __name__ == "__main__":
    main()
