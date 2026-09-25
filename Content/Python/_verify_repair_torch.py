import unreal
bp = unreal.EditorAssetLibrary.load_asset("/Game/Blueprints/Items/BP_RepairTorch")
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
cdo = unreal.get_default_object(unreal.load_object(None, "/Game/Blueprints/Items/BP_RepairTorch.BP_RepairTorch_C"))
vfx = cdo.get_editor_property("primary_use_vfx")
flame = cdo.get_editor_property("use_flame_mesh")
sm = flame.get_editor_property("static_mesh") if flame else None
anchor = cdo.get_editor_property("effect_anchor")
loc = anchor.get_editor_property("relative_location") if anchor else None
icon = cdo.get_editor_property("inventory_icon")
mont = cdo.get_editor_property("character_use_montage")
unreal.log(f"[Verify] vfx={vfx}")
unreal.log(f"[Verify] flame_mesh={sm}")
unreal.log(f"[Verify] anchor={loc}")
unreal.log(f"[Verify] icon={icon}")
unreal.log(f"[Verify] montage={mont}")
