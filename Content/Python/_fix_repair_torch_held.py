# Held idle yaw90. Use tip-forward = Roll +90 (Roll -90 aimed tip at head in ADS).

# See docs/REPAIR_TORCH_HAND_ORIENT_RU.md

# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/_fix_repair_torch_held.py



from __future__ import annotations



import unreal



BP_PATH = "/Game/Blueprints/Items/BP_RepairTorch"





def log(msg: str) -> None:

    unreal.log("[RepairTorchHeld] " + msg)





def main() -> None:

    bp = unreal.EditorAssetLibrary.load_asset(BP_PATH)

    if not bp:

        log("missing BP")

        return

    unreal.BlueprintEditorLibrary.compile_blueprint(bp)

    cdo = unreal.get_default_object(unreal.load_object(None, f"{BP_PATH}.BP_RepairTorch_C"))



    cdo.set_editor_property("hand_socket_name", unreal.Name("grip_r"))

    cdo.set_editor_property("held_relative_location", unreal.Vector(0.0, 0.0, 0.0))

    # Idle: OK along hanging arm.

    cdo.set_editor_property(

        "held_relative_rotation", unreal.Rotator(pitch=0.0, yaw=90.0, roll=0.0)

    )

    # ADS verified: R-90 = tip at head; R+90 = tip forward. Never Pitch.

    cdo.set_editor_property(

        "use_relative_rotation", unreal.Rotator(pitch=0.0, yaw=90.0, roll=90.0)

    )



    d = float(cdo.get_editor_property("primary_use_vfx_duration"))

    cdo.set_editor_property("primary_use_vfx_duration", d + 0.001)

    cdo.set_editor_property("primary_use_vfx_duration", d)

    unreal.BlueprintEditorLibrary.compile_blueprint(bp)

    ok = unreal.EditorAssetLibrary.save_loaded_asset(bp, False)

    unreal.EditorAssetLibrary.save_asset(BP_PATH, False)

    log("held=P0Y90R0 use=P0Y90R+90 (tip FORWARD) saved=%s" % ok)





if __name__ == "__main__":

    main()

