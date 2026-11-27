# Use pose: nozzle forward. Same verified rotator as the repair torch.
# unreal.Rotator(x, y, z) is (roll, pitch, yaw) — always pass pitch/yaw/roll by name.

import unreal

BP_PATH = "/Game/Blueprints/Items/BP_FireExtinguisher"
BP_NAME = "BP_FireExtinguisher"


def log(msg: str) -> None:
    unreal.log("[FireExtinguisherOrient] " + msg)


def main() -> None:
    blueprint = unreal.EditorAssetLibrary.load_asset(BP_PATH)
    if not blueprint:
        log("blueprint missing")
        return
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    generated = unreal.load_object(None, f"{BP_PATH}.{BP_NAME}_C")
    cdo = unreal.get_default_object(generated)
    cdo.set_editor_property("held_relative_rotation", unreal.Rotator(pitch=0.0, yaw=90.0, roll=0.0))
    cdo.set_editor_property("use_relative_rotation", unreal.Rotator(pitch=0.0, yaw=90.0, roll=90.0))
    held = cdo.get_editor_property("held_relative_rotation")
    use = cdo.get_editor_property("use_relative_rotation")
    log(f"held P={held.pitch:.0f} Y={held.yaw:.0f} R={held.roll:.0f}")
    log(f"use P={use.pitch:.0f} Y={use.yaw:.0f} R={use.roll:.0f}")
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(blueprint)
    log(f"saved={saved}")


if __name__ == "__main__":
    main()
