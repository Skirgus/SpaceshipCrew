# Import the hollow locker body and hinged door.
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/author_storage_locker.py

from __future__ import annotations

import os

import unreal

MESH_DIR = "/Game/Meshes/Equipment"
HINGE = unreal.Vector(26.2, 37.0, 0.0)
DOOR_YAW = 105.0


def log(message: str) -> None:
    unreal.log("[StorageLocker] " + message)


def import_mesh(filename: str, asset_name: str, uniform_scale: float):
    fbx = os.path.join(unreal.Paths.project_content_dir(), "Meshes", "Equipment", filename)
    if not os.path.isfile(fbx):
        log(f"FBX missing: {fbx}")
        return None

    unreal.EditorAssetLibrary.make_directory(MESH_DIR)
    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = MESH_DIR
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True

    options = unreal.FbxImportUI()
    options.import_mesh = True
    options.import_as_skeletal = False
    options.import_materials = True
    options.import_textures = False
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    options.static_mesh_import_data.set_editor_property("combine_meshes", True)
    options.static_mesh_import_data.set_editor_property("auto_generate_collision", True)
    options.static_mesh_import_data.set_editor_property("import_uniform_scale", uniform_scale)
    options.static_mesh_import_data.set_editor_property("convert_scene", True)
    task.options = options

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.EditorAssetLibrary.load_asset(f"{MESH_DIR}/{asset_name}")
    if not mesh:
        log(f"import failed: {asset_name}")
        return None
    extent = mesh.get_bounds().box_extent * 2.0
    log(f"{asset_name} scale={uniform_scale} size=({extent.x:.1f},{extent.y:.1f},{extent.z:.1f})")
    return mesh


def load_mesh(filename: str, asset_name: str, expected_height: float):
    chosen = None
    for scale in (1.0, 100.0, 0.01):
        mesh = import_mesh(filename, asset_name, scale)
        if not mesh:
            return None
        height = (mesh.get_bounds().box_extent * 2.0).z
        chosen = mesh
        if abs(height - expected_height) < 25.0:
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
            return mesh
    log(f"{asset_name} height is outside the expected range")
    return chosen


def _component(actor, name: str):
    for component in actor.get_components_by_class(unreal.SceneComponent):
        if component.get_name() == name:
            return component
    return None


def _worlds():
    found = []
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    for getter in ("get_editor_world", "get_game_world"):
        if hasattr(editor, getter):
            world = getattr(editor, getter)()
            if world:
                found.append(world)
    level_lib = getattr(unreal, "EditorLevelLibrary", None)
    if level_lib and hasattr(level_lib, "get_pie_worlds"):
        try:
            found.extend(level_lib.get_pie_worlds(False) or [])
        except Exception as error:
            log(f"pie worlds: {error}")
    unique = []
    seen = set()
    for world in found:
        key = world.get_path_name()
        if key not in seen:
            seen.add(key)
            unique.append(world)
    return unique


def patch_spawned_cabinets(body, door) -> None:
    locker_class = unreal.load_class(None, "/Script/SpaceshipCrew.StorageFurniture")
    if not locker_class:
        log("AStorageFurniture is not loaded yet")
        return
    for world in _worlds():
        actors = unreal.GameplayStatics.get_all_actors_of_class(world, locker_class)
        log(f"{world.get_name()} cabinets={len(actors)}")
        for actor in actors:
            display = _component(actor, "DisplayMesh")
            hinge = _component(actor, "DoorHinge")
            door_mesh = _component(actor, "DoorMesh")
            handle = _component(actor, "DoorHandle")
            if display:
                display.set_static_mesh(body)
                display.set_relative_location(unreal.Vector(0.0, 0.0, 0.0))
                display.set_relative_scale3d(unreal.Vector(1.0, 1.0, 1.0))
            if hinge:
                hinge.set_relative_location(HINGE)
                hinge.set_relative_rotation(unreal.Rotator(0.0, DOOR_YAW, 0.0))
            if door_mesh:
                door_mesh.set_static_mesh(door)
                door_mesh.set_relative_location(unreal.Vector(0.0, 0.0, 0.0))
                door_mesh.set_relative_rotation(unreal.Rotator(0.0, 0.0, 0.0))
                door_mesh.set_relative_scale3d(unreal.Vector(1.0, 1.0, 1.0))
                door_mesh.set_visibility(True)
            if handle:
                handle.set_static_mesh(None)
                handle.set_visibility(False)
            try:
                actor.set_editor_property("door_open_yaw", DOOR_YAW)
            except Exception as error:
                log(f"door yaw property: {error}")


def main() -> None:
    log("start")
    body = load_mesh("SM_StorageLocker.fbx", "SM_StorageLocker", 188.0)
    door = load_mesh("SM_StorageLocker_Door.fbx", "SM_StorageLocker_Door", 174.0)
    if body and door:
        patch_spawned_cabinets(body, door)
    log("done")


if __name__ == "__main__":
    main()
