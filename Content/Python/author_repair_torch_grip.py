# AM_RepairTorch_Grip — right-hand finger curl while torch is equipped.
# Keys ONLY finger (and hand_r) tracks from pistol ADS so locomotion stays free.
# enable_auto_blend_out=False; stops on unequip via AEquippableItem::StopCharacterMontage.
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/author_repair_torch_grip.py

from __future__ import annotations

import unreal

SEQ_BASE = "/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd"
SEQ_GRIP_SRC = "/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS"
SEQ_GRIP_SRC_ALT = "/Game/Characters/Mannequins/Anims/Pistol/Aim/MF_Pistol_Idle_ADS1"
USE_SEQ = "/Game/Characters/Mannequins/Anims/Unarmed/AS_RepairTorch_Use"
SEQ_PATH = "/Game/Characters/Mannequins/Anims/Unarmed/AS_RepairTorch_Grip"
MONTAGE_SRC = "/Game/Characters/Mannequins/Anims/Pistol/MM_Pistol_Fire_Montage"
MONTAGE_PATH = "/Game/Characters/Mannequins/Anims/Unarmed/AM_RepairTorch_Grip"
BP_PATH = "/Game/Blueprints/Items/BP_RepairTorch"
FPS = 30
FRAMES = 8

# Right-hand finger bones only (Manny UE5).
# Do NOT key hand_r — ADS wrist on a hanging arm parks the torch on the forearm.
GRIP_BONES = [
    "thumb_01_r", "thumb_02_r", "thumb_03_r",
    "index_01_r", "index_02_r", "index_03_r",
    "middle_01_r", "middle_02_r", "middle_03_r",
    "ring_01_r", "ring_02_r", "ring_03_r",
    "pinky_01_r", "pinky_02_r", "pinky_03_r",
]


def log(msg: str) -> None:
    unreal.log("[RepairTorchGrip] " + msg)


def force_duplicate(source: str, destination: str):
    if unreal.EditorAssetLibrary.does_asset_exist(destination):
        unreal.EditorAssetLibrary.delete_asset(destination)
        log(f"deleted {destination}")
    if not unreal.EditorAssetLibrary.does_asset_exist(source):
        log(f"missing {source}")
        return None
    unreal.EditorAssetLibrary.make_directory(destination.rsplit("/", 1)[0])
    if not unreal.EditorAssetLibrary.duplicate_asset(source, destination):
        log(f"duplicate failed {source} -> {destination}")
        return None
    return unreal.EditorAssetLibrary.load_asset(destination)


def bone_name(value) -> str:
    return str(value)


def bone_local(pose, sequence: unreal.AnimSequence, bone: str) -> unreal.Transform | None:
    """Local bone transform: prefer AnimPoseSpaces.LOCAL, else WORLD vs parent via find_bone_path_to_root."""
    try:
        # UE 5.8: LOCAL gives parent-relative directly (no get_bone_parent_name API).
        try:
            local = unreal.AnimPoseExtensions.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.LOCAL)
            if isinstance(local, tuple):
                local = local[0]
            if local is not None:
                return local
        except Exception:
            pass

        world = unreal.AnimPoseExtensions.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD)
        if isinstance(world, tuple):
            world = world[0]
        path = unreal.AnimationLibrary.find_bone_path_to_root(sequence, bone)
        if isinstance(path, tuple):
            path = path[-1] if path else []
        chain = [bone_name(item) for item in path]
        if len(chain) < 2:
            return world
        parent = unreal.AnimPoseExtensions.get_bone_pose(pose, chain[1], unreal.AnimPoseSpaces.WORLD)
        if isinstance(parent, tuple):
            parent = parent[0]
        return unreal.MathLibrary.make_relative_transform(world, parent)
    except Exception as exc:
        log(f"bone_local {bone}: {exc}")
        return None


def sample_grip_locals(src_seq: unreal.AnimSequence) -> dict[str, unreal.Transform]:
    options = unreal.AnimPoseEvaluationOptions()
    try:
        options.set_editor_property("evaluation_type", unreal.AnimDataEvalType.SOURCE)
    except Exception:
        pass
    result = unreal.AnimPoseExtensions.get_anim_pose_at_frame(src_seq, 0, options)
    pose = result[0] if isinstance(result, tuple) else result
    pose_names = set()
    try:
        raw = unreal.AnimPoseExtensions.get_bone_names(pose)
        if isinstance(raw, tuple):
            raw = raw[-1] if raw else []
        pose_names = {bone_name(n) for n in raw}
    except Exception:
        pass
    locals_out: dict[str, unreal.Transform] = {}
    for bone in GRIP_BONES:
        if pose_names and bone not in pose_names:
            log(f"skip not-in-pose {bone}")
            continue
        local = bone_local(pose, src_seq, bone)
        if local is not None:
            locals_out[bone] = local
            log(f"sampled {bone}")
        else:
            log(f"skip missing {bone}")
    return locals_out


def write_finger_sequence(sequence: unreal.AnimSequence, locals_map: dict[str, unreal.Transform]) -> bool:
    controller = sequence.get_editor_property("controller")
    if controller is None:
        model = sequence.get_editor_property("data_model_interface")
        controller = unreal.new_object(unreal.AnimDataController, sequence)
        controller.set_model(model)
        log("created anim data controller")
    if controller is None:
        log("no animation controller")
        return False

    controller.open_bracket(unreal.Text("RepairTorch grip fingers"), False)
    controller.set_frame_rate(unreal.FrameRate(FPS, 1), False)
    controller.set_number_of_frames(unreal.FrameNumber(FRAMES), False)
    controller.remove_all_bone_tracks(False)

    scale = unreal.Vector(1.0, 1.0, 1.0)
    key_count = FRAMES + 1
    for bone, local in locals_map.items():
        if not controller.add_bone_curve(bone, False):
            log(f"add_bone_curve failed {bone}")
            controller.close_bracket(False)
            return False
        positions = [local.translation] * key_count
        rotations = [local.rotation] * key_count
        scales = [scale] * key_count
        if not controller.set_bone_track_keys(bone, positions, rotations, scales, False):
            log(f"set_bone_track_keys failed {bone}")
            controller.close_bracket(False)
            return False
    controller.close_bracket(False)
    sequence.set_editor_property("enable_root_motion", False)
    try:
        sequence.set_editor_property("force_root_lock", True)
    except Exception:
        pass
    log("finger tracks=%d frames=%d" % (len(locals_map), FRAMES))
    return True


def write_looping_grip_montage(montage, sequence) -> None:
    length = max(sequence.get_play_length(), 0.25)
    tracks = list(montage.get_editor_property("slot_anim_tracks"))
    track = tracks[0]
    track.set_editor_property("slot_name", "DefaultSlot")
    anim_track = track.get_editor_property("anim_track")
    segments = list(anim_track.get_editor_property("anim_segments"))
    segment = segments[0]
    segment.set_editor_property("anim_reference", sequence)
    segment.set_editor_property("anim_start_time", 0.0)
    segment.set_editor_property("anim_end_time", length)
    segment.set_editor_property("anim_play_rate", 1.0)
    # 0 = infinite loop while equipped
    segment.set_editor_property("looping_count", 0)
    segments[0] = segment
    anim_track.set_editor_property("anim_segments", segments)
    track.set_editor_property("anim_track", anim_track)
    tracks[0] = track
    montage.set_editor_property("slot_anim_tracks", tracks)
    unreal.AnimationLibrary.remove_all_animation_notify_tracks(montage)
    montage.set_editor_property("enable_auto_blend_out", False)
    log("montage loop length=%.3f auto_blend_out=False" % length)


def assign_bp(montage) -> None:
    bp = unreal.EditorAssetLibrary.load_asset(BP_PATH)
    if not bp:
        log(f"missing {BP_PATH}")
        return
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(unreal.load_object(None, f"{BP_PATH}.BP_RepairTorch_C"))
    cdo.set_editor_property("character_equip_montage", montage)
    # Palm vs pistol-style grip handle
    cdo.set_editor_property("hand_socket_name", unreal.Name("grip_r"))
    cdo.set_editor_property("held_relative_location", unreal.Vector(0.0, 0.0, 0.0))
    # docs/REPAIR_TORCH_HAND_ORIENT_RU.md — R+90 tip forward; R-90 tip at head.
    cdo.set_editor_property("held_relative_rotation", unreal.Rotator(pitch=0.0, yaw=90.0, roll=0.0))
    try:
        cdo.set_editor_property(
            "use_relative_rotation", unreal.Rotator(pitch=0.0, yaw=90.0, roll=90.0)
        )
    except Exception:
        pass
    # Dirty CDO
    cdo.set_editor_property("primary_use_vfx_duration", 1.01)
    cdo.set_editor_property("primary_use_vfx_duration", 1.0)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
    unreal.EditorAssetLibrary.save_asset(BP_PATH, False)
    log(f"BP CharacterEquipMontage + held offsets saved={ok}")


def resolve_grip_source() -> unreal.AnimSequence | None:
    for path in (SEQ_GRIP_SRC, SEQ_GRIP_SRC_ALT, USE_SEQ):
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            asset = unreal.EditorAssetLibrary.load_asset(path)
            if isinstance(asset, unreal.AnimSequence):
                log(f"grip source → {path}")
                return asset
    return None


def main() -> None:
    log("start — finger grip from pistol ADS locals")
    grip_src = resolve_grip_source()
    if grip_src is None:
        log("no grip source sequence")
        return
    locals_map = sample_grip_locals(grip_src)

    if locals_map:
        sequence = force_duplicate(SEQ_BASE, SEQ_PATH)
        if sequence is None or not isinstance(sequence, unreal.AnimSequence):
            log("sequence duplicate failed")
            return
        if not write_finger_sequence(sequence, locals_map):
            return
    else:
        log("finger sample empty — duplicating full ADS as grip")
        src_path = SEQ_GRIP_SRC if unreal.EditorAssetLibrary.does_asset_exist(SEQ_GRIP_SRC) else USE_SEQ
        sequence = force_duplicate(src_path, SEQ_PATH)
        if sequence is None or not isinstance(sequence, unreal.AnimSequence):
            sequence = force_duplicate(SEQ_GRIP_SRC_ALT, SEQ_PATH)
        if sequence is None or not isinstance(sequence, unreal.AnimSequence):
            log("ADS fallback failed")
            return
        sequence.set_editor_property("enable_root_motion", False)
        try:
            sequence.set_editor_property("force_root_lock", True)
        except Exception:
            pass

    unreal.EditorAssetLibrary.save_loaded_asset(sequence)

    montage = force_duplicate(MONTAGE_SRC, MONTAGE_PATH)
    if montage is None or not isinstance(montage, unreal.AnimMontage):
        log("montage failed")
        return
    write_looping_grip_montage(montage, sequence)
    unreal.EditorAssetLibrary.save_loaded_asset(montage)
    assign_bp(montage)
    log("done → %s" % MONTAGE_PATH)


if __name__ == "__main__":
    main()
