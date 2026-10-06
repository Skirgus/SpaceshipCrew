"""
External oxygen tank for one 800 x 800 x 400 cm ship cell.

1 Blender unit = 1 cm. Two horizontal bottles on a saddle, green bands,
a manifold and a service rail. The mesh fills the cell height so the
docking skirt sits on the roof when the bounds center is the module center.

  blender --background --python tools/blender/generate_oxygen_tank.py
"""

from __future__ import annotations

import math
from pathlib import Path

import bpy

PROJECT_ROOT = Path(__file__).resolve().parents[2]
EXPORT_DIR = PROJECT_ROOT / "Content" / "Meshes" / "OxygenTank"
EXPORT_NAME = "SM_OxygenTank_Shell.fbx"


def _clear_scene() -> None:
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    for block in list(bpy.data.meshes):
        bpy.data.meshes.remove(block)
    for block in list(bpy.data.materials):
        bpy.data.materials.remove(block)


def _units() -> None:
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01


def _material(name: str, color: tuple[float, float, float], metallic: float, rough: float) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = next(node for node in mat.node_tree.nodes if node.type == "BSDF_PRINCIPLED")
    color_input = bsdf.inputs[0]
    color_input.default_value = (color[0], color[1], color[2], 1.0)
    for socket in bsdf.inputs:
        if socket.identifier in ("Metallic", "metallic"):
            socket.default_value = metallic
        elif socket.identifier in ("Roughness", "roughness"):
            socket.default_value = rough
    return mat


def _apply(obj: bpy.types.Object) -> None:
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    obj.select_set(False)


def _box(name: str, size: tuple[float, float, float], loc: tuple[float, float, float], mat: bpy.types.Material) -> bpy.types.Object:
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    _apply(obj)
    obj.data.materials.append(mat)
    return obj


def _cylinder(
    name: str,
    radius: float,
    depth: float,
    loc: tuple[float, float, float],
    rotation: tuple[float, float, float],
    mat: bpy.types.Material,
) -> bpy.types.Object:
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=28,
        radius=radius,
        depth=depth,
        location=loc,
        rotation=rotation,
    )
    obj = bpy.context.active_object
    obj.name = name
    _apply(obj)
    obj.data.materials.append(mat)
    return obj


def _torus(
    name: str,
    major: float,
    minor: float,
    loc: tuple[float, float, float],
    rotation: tuple[float, float, float],
    mat: bpy.types.Material,
) -> bpy.types.Object:
    bpy.ops.mesh.primitive_torus_add(
        major_radius=major,
        minor_radius=minor,
        major_segments=28,
        minor_segments=10,
        location=loc,
        rotation=rotation,
    )
    obj = bpy.context.active_object
    obj.name = name
    _apply(obj)
    obj.data.materials.append(mat)
    return obj


def _join(parts: list[bpy.types.Object], name: str) -> bpy.types.Object:
    bpy.ops.object.select_all(action="DESELECT")
    for obj in parts:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    joined = bpy.context.active_object
    joined.name = name
    bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")
    return joined


def _export(obj: bpy.types.Object) -> None:
    EXPORT_DIR.mkdir(parents=True, exist_ok=True)
    path = EXPORT_DIR / EXPORT_NAME
    saved = tuple(obj.location)
    obj.location = (0.0, 0.0, 0.0)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=str(path),
        use_selection=True,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        mesh_smooth_type="FACE",
        use_mesh_modifiers=True,
    )
    obj.location = saved
    print(f"Exported {path}")
    print(f"dimensions {tuple(round(v, 1) for v in obj.dimensions)} location {tuple(round(v, 1) for v in obj.location)}")


def build() -> bpy.types.Object:
    hull = _material("M_OxygenTank_Hull", (0.78, 0.80, 0.82), 0.72, 0.32)
    band = _material("M_OxygenTank_Band", (0.15, 0.62, 0.28), 0.35, 0.40)
    dark = _material("M_OxygenTank_Metal", (0.12, 0.13, 0.14), 0.85, 0.28)

    along_x = (0.0, math.pi * 0.5, 0.0)
    parts: list[bpy.types.Object] = [
        _box("Skirt", (700.0, 620.0, 22.0), (0.0, 0.0, -189.0), dark),
        _box("Cradle_L", (640.0, 36.0, 28.0), (0.0, -155.0, -168.0), dark),
        _box("Cradle_R", (640.0, 36.0, 28.0), (0.0, 155.0, -168.0), dark),
        _cylinder("Bottle_L", 145.0, 680.0, (0.0, -155.0, -33.0), along_x, hull),
        _cylinder("Bottle_R", 145.0, 680.0, (0.0, 155.0, -33.0), along_x, hull),
        _torus("Band_L0", 145.0, 8.0, (-180.0, -155.0, -33.0), along_x, band),
        _torus("Band_L1", 145.0, 8.0, (180.0, -155.0, -33.0), along_x, band),
        _torus("Band_R0", 145.0, 8.0, (-180.0, 155.0, -33.0), along_x, band),
        _torus("Band_R1", 145.0, 8.0, (180.0, 155.0, -33.0), along_x, band),
        _box("Manifold", (50.0, 310.0, 42.0), (250.0, 0.0, -33.0), dark),
        _cylinder("ValveStem", 12.0, 70.0, (250.0, 0.0, 28.0), (0.0, 0.0, 0.0), dark),
        _torus("ValveWheel", 28.0, 4.0, (250.0, 0.0, 62.0), (math.pi * 0.5, 0.0, 0.0), band),
        _cylinder("Header", 34.0, 560.0, (0.0, 0.0, 150.0), along_x, hull),
        _box("Rail_N", (680.0, 10.0, 8.0), (0.0, 300.0, 196.0), dark),
        _box("Rail_S", (680.0, 10.0, 8.0), (0.0, -300.0, 196.0), dark),
        _box("Rail_E", (10.0, 600.0, 8.0), (340.0, 0.0, 196.0), dark),
        _box("Rail_W", (10.0, 600.0, 8.0), (-340.0, 0.0, 196.0), dark),
    ]
    return _join(parts, "SM_OxygenTank_Shell")


def main() -> None:
    _clear_scene()
    _units()
    tank = build()
    _export(tank)


if __name__ == "__main__":
    main()
