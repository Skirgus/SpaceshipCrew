# Dump BP_RepairTorch attach defaults (must match what SpawnHeldVisual uses).
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/_verify_repair_torch_held.py

from __future__ import annotations

import unreal

BP_PATH = "/Game/Blueprints/Items/BP_RepairTorch"


def main() -> None:
    bp = unreal.EditorAssetLibrary.load_asset(BP_PATH)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(unreal.load_object(None, f"{BP_PATH}.BP_RepairTorch_C"))
    sock = cdo.get_editor_property("hand_socket_name")
    loc = cdo.get_editor_property("held_relative_location")
    rot = cdo.get_editor_property("held_relative_rotation")
    equip = cdo.get_editor_property("character_equip_montage")
    mesh = cdo.get_editor_property("display_mesh")
    sm = mesh.get_editor_property("static_mesh") if mesh else None
    unreal.log(
        "[VerifyHeld] HandSocketName=%r HeldLoc=(%.2f,%.2f,%.2f) HeldRot=P%.1fY%.1fR%.1f equip=%s mesh=%s"
        % (
            str(sock),
            loc.x,
            loc.y,
            loc.z,
            rot.pitch,
            rot.yaw,
            rot.roll,
            equip.get_path_name() if equip else "NONE",
            sm.get_path_name() if sm else "NONE",
        )
    )


if __name__ == "__main__":
    main()
