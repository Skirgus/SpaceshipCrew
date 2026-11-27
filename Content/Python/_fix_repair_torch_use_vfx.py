# Wire ADS-based use montage on BP; clear bad Niagara.
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/_fix_repair_torch_use_vfx.py

from __future__ import annotations

import importlib.util
from pathlib import Path

import unreal

BP_PATH = "/Game/Blueprints/Items/BP_RepairTorch"
EFFECT_ANCHOR_UE = unreal.Vector(0.0, 7.52, 40.95)


def log(msg: str) -> None:
    unreal.log(f"[RepairTorchUseVFX] {msg}")


def main() -> None:
    use_path = Path(unreal.Paths.project_content_dir()) / "Python" / "author_repair_torch_use.py"
    spec = importlib.util.spec_from_file_location("author_repair_torch_use", str(use_path))
    mod = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(mod)
    mod.main()

    montage = unreal.EditorAssetLibrary.load_asset(
        "/Game/Characters/Mannequins/Anims/Unarmed/AM_RepairTorch_Use"
    )
    flame_mesh = unreal.EditorAssetLibrary.load_asset(
        "/Game/Meshes/EngineerTraining/SM_RepairTorch_Flame"
    )

    bp = unreal.EditorAssetLibrary.load_asset(BP_PATH)
    if not bp:
        log("BP missing")
        return
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(unreal.load_object(None, f"{BP_PATH}.BP_RepairTorch_C"))

    cdo.set_editor_property("primary_use_vfx", None)
    if montage:
        cdo.set_editor_property("character_use_montage", montage)
        log(f"montage → {montage}")

    effect = cdo.get_editor_property("effect_anchor")
    if effect:
        effect.set_editor_property("relative_location", EFFECT_ANCHOR_UE)
        effect.set_editor_property("relative_rotation", unreal.Rotator(pitch=-20.0, yaw=0.0, roll=0.0))

    flame_comp = cdo.get_editor_property("use_flame_mesh")
    if flame_comp and flame_mesh:
        flame_comp.set_editor_property("static_mesh", flame_mesh)
        flame_comp.set_editor_property("relative_scale3d", unreal.Vector(0.8, 0.8, 1.2))
        flame_comp.set_visibility(False)
        flame_comp.set_hidden_in_game(True)

    use_vfx = cdo.get_editor_property("use_vfx_component")
    if use_vfx:
        try:
            use_vfx.set_asset(None)
            use_vfx.deactivate()
            use_vfx.set_visibility(False)
        except Exception as exc:
            log(f"UseVFX clear: {exc}")

    cdo.set_editor_property("primary_use_vfx_duration", 1.0)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo.set_editor_property("primary_use_vfx_duration", 1.01)
    cdo.set_editor_property("primary_use_vfx_duration", 1.0)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
    unreal.EditorAssetLibrary.save_asset(BP_PATH, False)
    log(f"done saved={ok}")


if __name__ == "__main__":
    main()
