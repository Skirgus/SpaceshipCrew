# List right-hand bones + sockets on SKM_Manny_Simple (palm attach candidates).
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/_dump_manny_hand_sockets.py

from __future__ import annotations

import unreal

MESH_CANDIDATES = [
    "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple",
    "/Game/Characters/Mannequins/Meshes/SKM_Manny",
]


def log(msg: str) -> None:
    unreal.log("[MannyHand] " + msg)


def main() -> None:
    skm = None
    for path in MESH_CANDIDATES:
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            skm = unreal.EditorAssetLibrary.load_asset(path)
            log("mesh → %s" % path)
            break
    if not skm:
        log("no mannequin mesh found")
        return

    skeleton = skm.get_editor_property("skeleton")
    pose = unreal.AnimPoseExtensions.get_reference_pose(skeleton)
    names = unreal.AnimPoseExtensions.get_bone_names(pose)
    if isinstance(names, tuple):
        names = names[-1] if names else []
    names = [str(n) for n in names]

    handish = [
        n
        for n in names
        if any(
            k in n.lower()
            for k in ("hand", "weapon", "thumb", "index", "middle", "ring", "pinky", "palm", "ik_hand")
        )
        and n.lower().endswith("_r")
        or n.lower() in ("weapon_r", "hand_r", "ik_hand_r", "ik_hand_gun")
    ]
    # Also catch weapon_r without _r suffix pattern
    for n in names:
        if "weapon" in n.lower() or n in ("hand_r", "ik_hand_r", "ik_hand_gun"):
            if n not in handish:
                handish.append(n)

    log("right-hand-related bones (%d):" % len(handish))
    for n in sorted(set(handish)):
        # parent via path
        path = unreal.AnimationLibrary.find_bone_path_to_root(
            # need a sequence with this skeleton — use ref via first anim if needed
            skeleton,
            n,
        ) if False else None
        try:
            # AnimationLibrary.find_bone_path_to_root wants AnimSequence, not skeleton
            parent = "?"
        except Exception:
            parent = "?"
        xf = unreal.AnimPoseExtensions.get_bone_pose(pose, n, unreal.AnimPoseSpaces.WORLD)
        if isinstance(xf, tuple):
            xf = xf[0]
        t = xf.translation
        log("  bone %-20s loc=(%.1f, %.1f, %.1f)" % (n, t.x, t.y, t.z))

    # Compare hand_r vs middle_01_r distance (palm depth)
    def loc(bone: str):
        if bone not in names:
            return None
        xf = unreal.AnimPoseExtensions.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD)
        if isinstance(xf, tuple):
            xf = xf[0]
        return xf.translation

    hand = loc("hand_r")
    mid = loc("middle_01_r")
    if hand and mid:
        d = unreal.Vector(mid.x - hand.x, mid.y - hand.y, mid.z - hand.z)
        log(
            "hand_r → middle_01_r delta=(%.1f, %.1f, %.1f) len=%.1f cm"
            % (d.x, d.y, d.z, (d.x * d.x + d.y * d.y + d.z * d.z) ** 0.5)
        )

    # Sockets on the skeletal mesh asset
    try:
        sockets = skm.get_editor_property("sockets")
        if sockets is None:
            # UE5: sockets live on skeleton
            sockets = skeleton.get_editor_property("sockets") if skeleton else None
        log("sockets count raw=%s" % (len(sockets) if sockets is not None else None))
        if sockets:
            for s in sockets:
                name = str(s.get_editor_property("socket_name"))
                bone = str(s.get_editor_property("bone_name"))
                rel = s.get_editor_property("relative_location")
                if any(k in name.lower() or k in bone.lower() for k in ("hand", "weapon", "gun", "r")):
                    log(
                        "  socket %-20s bone=%-16s rel=(%.1f, %.1f, %.1f)"
                        % (name, bone, rel.x, rel.y, rel.z)
                    )
    except Exception as exc:
        log("socket dump failed: %s" % exc)

    # Also try Skeleton.sockets
    try:
        sk_sockets = skeleton.get_editor_property("sockets")
        log("skeleton.sockets=%d" % (len(sk_sockets) if sk_sockets else 0))
        for s in sk_sockets or []:
            name = str(s.get_editor_property("socket_name"))
            bone = str(s.get_editor_property("bone_name"))
            if "weapon" in name.lower() or "hand" in name.lower() or name.endswith("_r"):
                rel = s.get_editor_property("relative_location")
                log(
                    "  sk-socket %-20s bone=%-16s rel=(%.1f, %.1f, %.1f)"
                    % (name, bone, rel.x, rel.y, rel.z)
                )
    except Exception as exc:
        log("skeleton sockets: %s" % exc)


if __name__ == "__main__":
    main()
