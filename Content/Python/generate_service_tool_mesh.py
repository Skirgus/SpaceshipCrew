# Handheld service probe. Grip at origin, tip along +Z, body along -Z.
# Export: axis_forward=-Y, axis_up=Z → UE (bx, -by, bz).

from __future__ import annotations

import math
import os

import bpy
from mathutils import Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MESH_DIR = os.path.join(ROOT, "Content", "Meshes", "EngineerTraining")
ICON_DIR = os.path.join(ROOT, "Content", "UI", "Icons")
BODY_FBX = os.path.join(MESH_DIR, "SM_ServiceTool.fbx")
ICON_PNG = os.path.join(ICON_DIR, "T_Icon_ServiceTool.png")
TIP = Vector((0.0, 0.0, 18.0))


def material(name: str, color, metallic: float = 0.2, roughness: float = 0.4, emission: float = 0.0):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = next(node for node in mat.node_tree.nodes if node.type == "BSDF_PRINCIPLED")
    rgba = (color[0], color[1], color[2], 1.0)
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = rgba
    if "Emission Strength" in bsdf.inputs:
        bsdf.inputs["Emission Strength"].default_value = emission
    return mat


def link(obj):
    col = bpy.data.collections["SC_ServiceTool"]
    for collection in list(obj.users_collection):
        collection.objects.unlink(obj)
    col.objects.link(obj)
    return obj


def finish(obj, mat):
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.shade_smooth()
    obj.select_set(False)
    return link(obj)


def cylinder(name, radius, depth, location, rotation=(0.0, 0.0, 0.0), vertices=28):
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=vertices, radius=radius, depth=depth, location=location, rotation=rotation
    )
    obj = bpy.context.active_object
    obj.name = name
    return obj


def cube(name, size, location, rotation=(0.0, 0.0, 0.0)):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=location, rotation=rotation)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(scale=True)
    return obj


def uv_sphere(name, radius, location, scale=(1.0, 1.0, 1.0)):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=20, ring_count=10, radius=radius, location=location)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale
    bpy.ops.object.transform_apply(scale=True)
    return obj


def clear_collection():
    col = bpy.data.collections.get("SC_ServiceTool")
    if col is None:
        col = bpy.data.collections.new("SC_ServiceTool")
        bpy.context.scene.collection.children.link(col)
    for obj in list(col.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    return col


def build():
    clear_collection()
    amber = material("M_Svc_Amber", (0.72, 0.48, 0.08), metallic=0.35, roughness=0.35)
    black = material("M_Svc_Black", (0.02, 0.02, 0.025), roughness=0.55)
    steel = material("M_Svc_Steel", (0.55, 0.57, 0.6), metallic=0.85, roughness=0.28)
    screen = material("M_Svc_Screen", (0.15, 0.85, 0.55), metallic=0.1, roughness=0.2, emission=3.5)
    tip_mat = material("M_Svc_Tip", (0.95, 0.75, 0.2), metallic=0.4, roughness=0.25, emission=1.2)

    parts = []
    parts.append(finish(cylinder("Grip", 1.55, 10.0, (0.0, 0.0, -2.0)), black))
    parts.append(finish(cylinder("GripRing", 1.75, 0.7, (0.0, 0.0, 2.6)), amber))
    parts.append(finish(cylinder("Body", 2.05, 8.5, (0.0, 0.0, 7.5)), amber))
    parts.append(finish(cube("Screen", (2.6, 0.25, 4.2), (0.0, 1.95, 7.2)), screen))
    parts.append(finish(cylinder("Collar", 1.35, 2.2, (0.0, 0.0, 12.8)), steel))
    parts.append(finish(cylinder("Shaft", 0.55, 7.0, (0.0, 0.0, TIP.z - 3.5)), steel))
    parts.append(finish(uv_sphere("Tip", 0.85, TIP, (1.0, 1.0, 1.35)), tip_mat))
    parts.append(finish(cube("Trigger", (0.7, 1.1, 2.4), (0.0, -1.7, 1.2)), black))

    bpy.ops.object.select_all(action="DESELECT")
    for obj in parts:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    body = bpy.context.view_layer.objects.active
    body.name = "SM_ServiceTool"
    bpy.context.scene.cursor.location = (0.0, 0.0, 0.0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")

    os.makedirs(MESH_DIR, exist_ok=True)
    os.makedirs(ICON_DIR, exist_ok=True)
    render_icon(body)
    body.scale = (0.01, 0.01, 0.01)
    bpy.ops.object.select_all(action="DESELECT")
    body.select_set(True)
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.transform_apply(scale=True)
    export_fbx(body, BODY_FBX)
    print("TIP_UE", (0.0, 0.0, 18.0))
    print("exported", BODY_FBX)
    print("exported", ICON_PNG)


def export_fbx(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=path,
        use_selection=True,
        apply_unit_scale=True,
        global_scale=1.0,
        axis_forward="-Y",
        axis_up="Z",
        object_types={"MESH"},
        mesh_smooth_type="FACE",
        use_mesh_modifiers=True,
        bake_anim=False,
        path_mode="AUTO",
    )


def render_icon(body):
    scene = bpy.context.scene
    scene.render.resolution_x = 512
    scene.render.resolution_y = 512
    scene.render.film_transparent = True
    scene.render.filepath = ICON_PNG
    try:
        scene.render.image_settings.file_format = "PNG"
        scene.render.image_settings.color_mode = "RGBA"
    except TypeError as exc:
        print("image settings", exc)

    cam_data = bpy.data.cameras.new("SvcIconCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 42.0
    cam = bpy.data.objects.new("SvcIconCam", cam_data)
    scene.collection.objects.link(cam)
    target = Vector((0.0, 0.0, 4.0))
    cam.location = target + Vector((22.0, -28.0, 12.0))
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam

    world = scene.world or bpy.data.worlds.new("SvcWorld")
    scene.world = world
    world.use_nodes = True
    background = next(node for node in world.node_tree.nodes if node.type == "BACKGROUND")
    background.inputs[0].default_value = (0.02, 0.02, 0.025, 1.0)
    background.inputs[1].default_value = 0.35

    key_data = bpy.data.lights.new("SvcKey", "AREA")
    key_data.energy = 2200
    key_data.size = 35
    key = bpy.data.objects.new("SvcKey", key_data)
    key.location = (18.0, -24.0, 20.0)
    scene.collection.objects.link(key)

    bpy.ops.render.render(write_still=True)
    print("icon", ICON_PNG, os.path.getsize(ICON_PNG))


if __name__ == "__main__":
    build()
