# AS/AM_RepairTorch_Use — поза из MF_Pistol_Idle_ADS (руки вперёд), без кастомного IK.
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/author_repair_torch_use.py

from __future__ import annotations

import unreal

# Aim-hold: руки вынесены вперёд — читается как «работа инструментом».
SEQ_SRC = "/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS"
MONTAGE_SRC = "/Game/Characters/Mannequins/Anims/Pistol/MM_Pistol_Fire_Montage"
ANIM_DIR = "/Game/Characters/Mannequins/Anims/Unarmed"
SEQ_PATH = f"{ANIM_DIR}/AS_RepairTorch_Use"
MONTAGE_PATH = f"{ANIM_DIR}/AM_RepairTorch_Use"
FPS = 30


def log(message: str) -> None:
    unreal.log("[RepairTorchUse] " + message)


def force_duplicate(source: str, destination: str):
    """Replace destination with a fresh copy of source."""
    if unreal.EditorAssetLibrary.does_asset_exist(destination):
        unreal.EditorAssetLibrary.delete_asset(destination)
        log(f"deleted old {destination}")
    if not unreal.EditorAssetLibrary.does_asset_exist(source):
        log(f"missing source {source}")
        return None
    unreal.EditorAssetLibrary.make_directory(destination.rsplit("/", 1)[0])
    if not unreal.EditorAssetLibrary.duplicate_asset(source, destination):
        log(f"duplicate failed {source} -> {destination}")
        return None
    return unreal.EditorAssetLibrary.load_asset(destination)


def write_montage(montage, sequence) -> None:
    length = max(sequence.get_play_length(), 0.5)
    tracks = list(montage.get_editor_property("slot_anim_tracks"))
    track = tracks[0]
    track.set_editor_property("slot_name", "DefaultSlot")
    anim_track = track.get_editor_property("anim_track")
    segments = list(anim_track.get_editor_property("anim_segments"))
    segment = segments[0]
    segment.set_editor_property("anim_reference", sequence)
    segment.set_editor_property("anim_start_time", 0.0)
    # Hold first ~0.8s of ADS pose (stable aim), even if source is longer.
    end_time = min(length, 0.85)
    segment.set_editor_property("anim_end_time", end_time)
    segment.set_editor_property("anim_play_rate", 1.0)
    segment.set_editor_property("looping_count", 1)
    segments[0] = segment
    anim_track.set_editor_property("anim_segments", segments)
    track.set_editor_property("anim_track", anim_track)
    tracks[0] = track
    montage.set_editor_property("slot_anim_tracks", tracks)
    unreal.AnimationLibrary.remove_all_animation_notify_tracks(montage)
    # Blend out back to locomotion after use.
    montage.set_editor_property("enable_auto_blend_out", True)
    try:
        montage.set_editor_property("blend_out", unreal.AlphaBlend(0.2))
    except Exception:
        pass
    log("montage segment end=%.2f play_length=%.3f" % (end_time, montage.get_play_length()))


def main() -> None:
    log("start — using pistol ADS as torch-use pose")
    sequence = force_duplicate(SEQ_SRC, SEQ_PATH)
    if sequence is None or not isinstance(sequence, unreal.AnimSequence):
        # Fallback path variant
        alt = "/Game/Characters/Mannequins/Anims/Pistol/Aim/MF_Pistol_Idle_ADS1"
        log(f"primary ADS missing, try {alt}")
        sequence = force_duplicate(alt, SEQ_PATH)
    if sequence is None or not isinstance(sequence, unreal.AnimSequence):
        log("sequence missing")
        return

    sequence.set_editor_property("enable_root_motion", False)
    try:
        sequence.set_editor_property("force_root_lock", True)
    except Exception:
        pass
    unreal.EditorAssetLibrary.save_loaded_asset(sequence)

    montage = force_duplicate(MONTAGE_SRC, MONTAGE_PATH)
    if montage is None or not isinstance(montage, unreal.AnimMontage):
        log("montage missing")
        return
    write_montage(montage, sequence)
    unreal.EditorAssetLibrary.save_loaded_asset(montage)
    log("done → %s / %s" % (SEQ_PATH, MONTAGE_PATH))


if __name__ == "__main__":
    main()
