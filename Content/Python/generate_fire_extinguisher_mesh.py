# Handheld extinguisher. Grip at the origin, nozzle along +Z, tank along -Z.
# Export: axis_forward=-Y, axis_up=Z → UE (bx, -by, bz).
# Run inside Blender, or via the Blender MCP execute_blender_code tool.

from __future__ import annotations

import math
import os

import bpy
import bmesh
from mathutils import Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MESH_DIR = os.path.join(ROOT, "Content", "Meshes", "EngineerTraining")
ICON_DIR = os.path.join(ROOT, "Content", "UI", "Icons")
BODY_FBX = os.path.join(MESH_DIR, "SM_FireExtinguisher.fbx")
SPRAY_FBX = os.path.join(MESH_DIR, "SM_FireExtinguisher_Spray.fbx")
ICON_PNG = os.path.join(ICON_DIR, "T_Icon_FireExtinguisher.png")

# Horn mouth in Blender cm. UE after convert_scene: (x, -y, z).
HORN_TIP = Vector((0.0, -4.2, 22.0))


def material(name: str, color, metallic: float = 0.0, roughness: float = 0.45, emission: float = 0.0):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = next(node for node in mat.node_tree.nodes if node.type == "BSDF_PRINCIPLED")
    rgba = (color[0], color[1], color[2], 1.0)
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    if "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = rgba
    elif "Emission" in bsdf.inputs:
        bsdf.inputs["Emission"].default_value = rgba
    if "Emission Strength" in bsdf.inputs:
        bsdf.inputs["Emission Strength"].default_value = emission
    if "Alpha" in bsdf.inputs:
        bsdf.inputs["Alpha"].default_value = color[3] if len(color) > 3 else 1.0
    return mat


def link(obj):
    col = bpy.data.collections["SC_FireExtinguisher"]
    for collection in list(obj.users_collection):
        collection.objects.unlink(obj)
    col.objects.link(obj)
    return obj


def assign(obj, mat):
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    return obj


def finish(obj, mat):
    assign(obj, mat)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.shade_smooth()
    obj.select_set(False)
    return link(obj)


def cylinder(name, radius, depth, location, rotation=(0.0, 0.0, 0.0), vertices=32):
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=vertices,
        radius=radius,
        depth=depth,
        location=location,
        rotation=rotation,
    )
    obj = bpy.context.active_object
    obj.name = name
    return obj


def uv_sphere(name, radius, location, scale=(1.0, 1.0, 1.0), segments=24, rings=12):
    bpy.ops.mesh.primitive_uv_sphere_add(
        segments=segments,
        ring_count=rings,
        radius=radius,
        location=location,
    )
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale
    bpy.ops.object.transform_apply(scale=True)
    return obj


def cube(name, size, location, rotation=(0.0, 0.0, 0.0)):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=location, rotation=rotation)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(scale=True)
    return obj


def cone(name, radius1, radius2, depth, location, rotation=(0.0, 0.0, 0.0)):
    bpy.ops.mesh.primitive_cone_add(
        vertices=24,
        radius1=radius1,
        radius2=radius2,
        depth=depth,
        location=location,
        rotation=rotation,
    )
    obj = bpy.context.active_object
    obj.name = name
    return obj


def hose(mat):
    curve = bpy.data.curves.new("HoseCurve", "CURVE")
    curve.dimensions = "3D"
    curve.resolution_u = 12
    curve.bevel_depth = 0.55
    curve.bevel_resolution = 4
    spline = curve.splines.new("BEZIER")
    spline.bezier_points.add(3)
    points = [
        Vector((0.0, 0.2, 3.2)),
        Vector((0.4, -1.2, 8.0)),
        Vector((0.2, -3.6, 14.5)),
        Vector((HORN_TIP.x, HORN_TIP.y + 1.6, HORN_TIP.z - 5.5)),
    ]
    for point, co in zip(spline.bezier_points, points):
        point.co = co
        point.handle_left_type = "AUTO"
        point.handle_right_type = "AUTO"
    obj = bpy.data.objects.new("Hose", curve)
    bpy.context.scene.collection.objects.link(obj)
    link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.convert(target="MESH")
    obj.select_set(False)
    assign(obj, mat)
    return obj


def spray_mesh(mat):
    mesh = bpy.data.meshes.new("FX_Spray")
    bm = bmesh.new()
    segments = 16
    length = 46.0
    r0 = 1.15
    r1 = 8.5
    near = []
    far = []
    for index in range(segments):
        angle = index / segments * math.tau
        near.append(bm.verts.new((math.cos(angle) * r0, math.sin(angle) * r0, 0.4)))
        far.append(bm.verts.new((math.cos(angle) * r1, math.sin(angle) * r1, length)))
    for index in range(segments):
        nxt = (index + 1) % segments
        bm.faces.new((near[index], near[nxt], far[nxt], far[index]))
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("FX_Spray", mesh)
    bpy.context.scene.collection.objects.link(obj)
    assign(obj, mat)
    return link(obj)


def clear_collection():
    col = bpy.data.collections.get("SC_FireExtinguisher")
    if col is None:
        col = bpy.data.collections.new("SC_FireExtinguisher")
        bpy.context.scene.collection.children.link(col)
    for obj in list(col.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    return col


def build():
    clear_collection()
    red = material("M_Ext_Red", (0.62, 0.025, 0.02), metallic=0.35, roughness=0.32)
    black = material("M_Ext_Black", (0.012, 0.012, 0.014), roughness=0.55)
    rubber = material("M_Ext_Rubber", (0.02, 0.02, 0.022), roughness=0.8)
    label = material("M_Ext_Label", (0.92, 0.91, 0.86), roughness=0.4)
    yellow = material("M_Ext_Yellow", (0.85, 0.55, 0.04), metallic=0.2, roughness=0.35)
    steel = material("M_Ext_Steel", (0.55, 0.56, 0.58), metallic=0.85, roughness=0.28)
    gauge = material("M_Ext_Gauge", (0.85, 0.9, 0.82), roughness=0.25)
    spray_mat = material("M_Ext_Spray", (0.75, 0.9, 1.0, 0.45), roughness=0.15, emission=2.5)

    parts = []
    tank = cylinder("Tank", 5.15, 20.0, (0.0, 0.0, -16.0))
    parts.append(finish(tank, red))
    parts.append(finish(uv_sphere("Shoulder", 5.15, (0.0, 0.0, -6.2), (1.0, 1.0, 0.48)), red))
    parts.append(finish(cylinder("Skirt", 5.45, 1.5, (0.0, 0.0, -25.6)), black))
    parts.append(finish(cylinder("Label", 5.32, 8.2, (0.0, 0.0, -16.2)), label))
    parts.append(finish(cylinder("LabelBand", 5.48, 1.15, (0.0, 0.0, -16.2)), yellow))
    parts.append(finish(cylinder("Valve", 2.15, 5.2, (0.0, 0.0, -3.4)), black))
    parts.append(finish(cylinder("Grip", 1.55, 8.0, (0.0, 0.0, 0.6)), rubber))
    parts.append(finish(cube("Lever", (1.15, 0.42, 7.2), (0.0, 2.15, 2.4)), black))
    parts.append(finish(cylinder("LeverHinge", 0.35, 2.4, (0.0, 1.15, -0.6), (math.pi / 2.0, 0.0, 0.0)), steel))
    parts.append(finish(cylinder("Gauge", 1.25, 0.35, (2.45, 0.0, -2.2), (0.0, math.pi / 2.0, 0.0)), gauge))
    parts.append(finish(cylinder("GaugeRing", 1.45, 0.22, (2.62, 0.0, -2.2), (0.0, math.pi / 2.0, 0.0)), steel))
    parts.append(finish(uv_sphere("Pin", 0.38, (-2.15, 0.15, 0.4), (1.0, 1.0, 1.0), 12, 8), yellow))
    parts.append(finish(cylinder("PinRing", 0.55, 0.18, (-2.7, 0.15, 0.4), (0.0, math.pi / 2.0, 0.0), 16), yellow))
    parts.append(hose(black))

    horn_dir = Vector((0.0, -1.0, 2.4)).normalized()
    horn_center = HORN_TIP - horn_dir * 3.2
    horn_rot = horn_dir.to_track_quat("Z", "Y").to_euler()
    parts.append(finish(cylinder("HornNeck", 1.25, 5.4, horn_center, horn_rot), black))
    flare_center = HORN_TIP - horn_dir * 1.1
    parts.append(finish(cone("Horn", 2.35, 1.15, 3.2, flare_center, horn_rot), black))
    parts.append(finish(cylinder("HornLip", 2.45, 0.35, HORN_TIP - horn_dir * 0.15, horn_rot), yellow))

    spray = spray_mesh(spray_mat)

    bpy.ops.object.select_all(action="DESELECT")
    for obj in parts:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    body = bpy.context.view_layer.objects.active
    body.name = "SM_FireExtinguisher"
    bpy.context.scene.cursor.location = (0.0, 0.0, 0.0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    body.select_set(False)

    os.makedirs(MESH_DIR, exist_ok=True)
    os.makedirs(ICON_DIR, exist_ok=True)
    render_icon(body, spray)
    # Authoring units are centimetres in a metre scene. Bake 0.01 so FBX is true metres.
    # Spray vertices already start at the local origin so the jet leaves EffectAnchor.
    for obj in (body, spray):
        obj.scale = (0.01, 0.01, 0.01)
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.transform_apply(scale=True)
        obj.select_set(False)
    export_fbx(body, BODY_FBX)
    export_fbx(spray, SPRAY_FBX)
    print("HORN_TIP_BLENDER", tuple(round(v, 2) for v in HORN_TIP))
    print("HORN_TIP_UE", (round(HORN_TIP.x, 2), round(-HORN_TIP.y, 2), round(HORN_TIP.z, 2)))
    print("exported", BODY_FBX)
    print("exported", SPRAY_FBX)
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
    obj.select_set(False)


def render_icon(body, spray):
    spray.hide_render = True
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

    cam_data = bpy.data.cameras.new("ExtIconCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 62.0
    cam = bpy.data.objects.new("ExtIconCam", cam_data)
    scene.collection.objects.link(cam)
    target = Vector((0.0, -1.5, -8.0))
    cam.location = target + Vector((28.0, -34.0, 18.0))
    direction = target - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam

    world = scene.world or bpy.data.worlds.new("ExtWorld")
    scene.world = world
    world.use_nodes = True
    background = next(node for node in world.node_tree.nodes if node.type == "BACKGROUND")
    background.inputs[0].default_value = (0.02, 0.02, 0.025, 1.0)
    background.inputs[1].default_value = 0.35

    light_data = bpy.data.lights.new("ExtKey", "AREA")
    light_data.energy = 2500
    light_data.size = 40
    key = bpy.data.objects.new("ExtKey", light_data)
    key.location = (20.0, -30.0, 25.0)
    scene.collection.objects.link(key)
    fill_data = bpy.data.lights.new("ExtFill", "AREA")
    fill_data.energy = 600
    fill_data.size = 50
    fill = bpy.data.objects.new("ExtFill", fill_data)
    fill.location = (-25.0, -10.0, 8.0)
    scene.collection.objects.link(fill)

    for hidden in bpy.context.scene.objects:
        if hidden.name in {"Cube"}:
            hidden.hide_render = True

    bpy.ops.render.render(write_still=True)
    spray.hide_render = False
    print("icon", ICON_PNG, os.path.getsize(ICON_PNG))


if __name__ == "__main__":
    build()
