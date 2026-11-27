# Fix VFX wiring on BP_RepairTorch (PrimaryUseVFX + flame mesh + save NS).
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/_fix_repair_torch_vfx.py

from __future__ import annotations

import unreal

BP_PATH = "/Game/Blueprints/Items/BP_RepairTorch"
FX_PATH = "/Game/FX/NS_RepairTorch_Flame"
FX_SRC = "/Niagara/DefaultAssets/DefaultSystem"
FLAME_MESH = "/Game/Meshes/EngineerTraining/SM_RepairTorch_Flame"
EFFECT_ANCHOR_UE = unreal.Vector(0.0, 7.52, 40.95)


def log(msg: str) -> None:
    unreal.log(f"[RepairTorchVFX] {msg}")


def ensure_ns():
    if unreal.EditorAssetLibrary.does_asset_exist(FX_PATH):
        ns = unreal.EditorAssetLibrary.load_asset(FX_PATH)
        unreal.EditorAssetLibrary.save_loaded_asset(ns)
        return ns
    unreal.EditorAssetLibrary.make_directory("/Game/FX")
    if unreal.EditorAssetLibrary.does_asset_exist(FX_SRC):
        unreal.EditorAssetLibrary.duplicate_asset(FX_SRC, FX_PATH)
        ns = unreal.EditorAssetLibrary.load_asset(FX_PATH)
        if ns:
            unreal.EditorAssetLibrary.save_loaded_asset(ns)
            log(f"duplicated NS → {ns}")
            return ns
    try:
        factory = unreal.NiagaraSystemFactoryNew()
        ns = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "NS_RepairTorch_Flame", "/Game/FX", unreal.NiagaraSystem, factory
        )
        if ns:
            unreal.EditorAssetLibrary.save_loaded_asset(ns)
            return ns
    except Exception as exc:
        log(f"factory failed: {exc}")
    return None


def main() -> None:
    ns = ensure_ns()
    flame_mesh = unreal.EditorAssetLibrary.load_asset(FLAME_MESH)
    bp = unreal.EditorAssetLibrary.load_asset(BP_PATH)
    if not bp:
        log("BP missing")
        return
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    generated = unreal.load_object(None, f"{BP_PATH}.BP_RepairTorch_C")
    cdo = unreal.get_default_object(generated)

    # Dump property names containing vfx/flame/use
    try:
        props = [str(p) for p in dir(cdo) if "vfx" in str(p).lower() or "flame" in str(p).lower() or "primary" in str(p).lower()]
        log(f"cdo attrs sample={props[:40]}")
    except Exception:
        pass

    if ns:
        assigned = False
        for name in ("primary_use_vfx", "PrimaryUseVFX"):
            try:
                cdo.set_editor_property(name, ns)
                got = cdo.get_editor_property(name if name.startswith("p") else "primary_use_vfx")
                log(f"set {name} → {got}")
                assigned = got is not None
                if assigned:
                    break
            except Exception as exc:
                log(f"set {name} failed: {exc}")
        if not assigned:
            # Last resort: assign via UseVFXComponent asset
            try:
                use_vfx = cdo.get_editor_property("use_vfx_component")
                if use_vfx:
                    use_vfx.set_asset(ns)
                    log(f"UseVFXComponent.set_asset → {use_vfx.get_asset()}")
            except Exception as exc:
                log(f"UseVFXComponent assign failed: {exc}")

    cdo.set_editor_property("primary_use_vfx_duration", 1.2)

    effect = cdo.get_editor_property("effect_anchor")
    if effect:
        effect.set_editor_property("relative_location", EFFECT_ANCHOR_UE)
        effect.set_editor_property("relative_rotation", unreal.Rotator(pitch=-25.0, yaw=0.0, roll=0.0))

    flame_comp = cdo.get_editor_property("use_flame_mesh")
    if flame_comp and flame_mesh:
        try:
            flame_comp.set_editor_property("static_mesh", flame_mesh)
        except Exception:
            try:
                flame_comp.set_static_mesh(flame_mesh)
            except Exception as exc:
                log(f"flame mesh set failed: {exc}")
        flame_comp.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, 0.0))
        flame_comp.set_editor_property("relative_scale3d", unreal.Vector(1.0, 1.0, 1.0))
        flame_comp.set_visibility(False)
        flame_comp.set_hidden_in_game(True)
        try:
            sm = flame_comp.get_editor_property("static_mesh")
            log(f"UseFlameMesh → {sm}")
        except Exception as exc:
            log(f"read flame mesh: {exc}")

    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(bp)
    if ns:
        unreal.EditorAssetLibrary.save_loaded_asset(ns)
    # Re-read
    got = cdo.get_editor_property("primary_use_vfx")
    log(f"final primary_use_vfx={got} saved={saved} ns_exists={unreal.EditorAssetLibrary.does_asset_exist(FX_PATH)}")


if __name__ == "__main__":
    main()
