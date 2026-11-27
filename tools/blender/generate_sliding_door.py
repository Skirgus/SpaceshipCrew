"""
Sliding door leaves, airlock stern frame, and a wall control panel.

1 Blender unit = 1 cm. Export matches CorridorPanels: axis_forward=-Y, axis_up=Z,
mesh origin at bounds center, object location cleared for the FBX.

  blender --background --python tools/blender/generate_sliding_door.py
"""

from __future__ import annotations

import math
from pathlib import Path

import bpy

PROJECT_ROOT = Path(__file__).resolve().parents[2]
EXPORT_DIR = PROJECT_ROOT / "Content" / "Meshes" / "Doors"

PANEL_XY = 800.0
PANEL_Z = 400.0
WALL_THICK = 20.0
FLOOR_TOP = -PANEL_Z * 0.5 + 16.0  # -184

# Corridor hatch.
NARROW_W = 122.0
NARROW_T = 6.0
NARROW_H = 258.0

# Stern cargo hatch: 400 cm clear, 360 cm tall, 200 cm jambs in an 800 cm wall.
STERN_OPEN_W = 400.0
STERN_OPEN_H = 360.0
STERN_LEAF_W = 202.0
STERN_LEAF_T = 6.0
STERN_LEAF_H = 360.0


def _clear_scene() -> None:
	bpy.ops.object.select_all(action="SELECT")
	bpy.ops.object.delete(use_global=False)
	for block in list(bpy.data.meshes):
		bpy.data.meshes.remove(block)


def _ensure_unit_cm() -> None:
	scene = bpy.context.scene
	scene.unit_settings.system = "METRIC"
	scene.unit_settings.scale_length = 0.01


def _apply(obj: bpy.types.Object) -> None:
	bpy.context.view_layer.objects.active = obj
	obj.select_set(True)
	bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
	obj.select_set(False)


def _box(name: str, size: tuple[float, float, float], loc: tuple[float, float, float]) -> bpy.types.Object:
	bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc)
	obj = bpy.context.active_object
	obj.name = name
	obj.scale = size
	_apply(obj)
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


def _export(obj: bpy.types.Object, filename: str) -> None:
	EXPORT_DIR.mkdir(parents=True, exist_ok=True)
	path = EXPORT_DIR / filename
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
	)
	obj.location = saved
	print(f"Exported {path}")


def _leaf(name: str, width: float, thick: float, height: float) -> bpy.types.Object:
	"""One sliding leaf, thin in Y. A shallow rib on each face stays inside the width."""
	rib_w = width - 16.0
	rib_h = height - 24.0
	rib_t = 1.2
	parts = [
		_box("slab", (width, thick, height), (0.0, 0.0, 0.0)),
		_box("rib_pos", (rib_w, rib_t, rib_h), (0.0, thick * 0.5 + rib_t * 0.5, 0.0)),
		_box("rib_neg", (rib_w, rib_t, rib_h), (0.0, -(thick * 0.5 + rib_t * 0.5), 0.0)),
	]
	leaf = _join(parts, name)
	_uv_leaf_face(leaf)
	return leaf


def _uv_leaf_face(obj: bpy.types.Object) -> None:
	"""Large faces show one hatch texture. Thin edges sample the metal frame."""
	import bmesh

	mesh = obj.data
	bm = bmesh.new()
	bm.from_mesh(mesh)
	uv_layer = bm.loops.layers.uv.verify()
	xs = [vert.co.x for vert in bm.verts]
	zs = [vert.co.z for vert in bm.verts]
	min_x, max_x = min(xs), max(xs)
	min_z, max_z = min(zs), max(zs)
	span_x = max(max_x - min_x, 0.001)
	span_z = max(max_z - min_z, 0.001)
	for face in bm.faces:
		for loop in face.loops:
			co = loop.vert.co
			u = (co.x - min_x) / span_x
			v = (co.z - min_z) / span_z
			if abs(face.normal.y) < 0.6:
				if abs(face.normal.x) >= abs(face.normal.z):
					u = 0.04 if face.normal.x < 0.0 else 0.96
				else:
					v = 0.04 if face.normal.z < 0.0 else 0.96
			loop[uv_layer].uv = (u, v)
	bm.to_mesh(mesh)
	bm.free()


def _stern_frame() -> bpy.types.Object:
	"""FB wall, thin in X, with a 400×360 cutout whose bottom sits on the floor."""
	door_bottom = FLOOR_TOP
	top_z = door_bottom + STERN_OPEN_H
	bot_h = door_bottom - (-PANEL_Z * 0.5)
	top_h = PANEL_Z * 0.5 - top_z
	side_w = (PANEL_XY - STERN_OPEN_W) * 0.5
	zc = door_bottom + STERN_OPEN_H * 0.5
	parts = [
		_box("bot", (WALL_THICK, PANEL_XY, bot_h), (0.0, 0.0, -PANEL_Z * 0.5 + bot_h * 0.5)),
		_box("top", (WALL_THICK, PANEL_XY, top_h), (0.0, 0.0, top_z + top_h * 0.5)),
		_box("L", (WALL_THICK, side_w, STERN_OPEN_H), (0.0, -STERN_OPEN_W * 0.5 - side_w * 0.5, zc)),
		_box("R", (WALL_THICK, side_w, STERN_OPEN_H), (0.0, STERN_OPEN_W * 0.5 + side_w * 0.5, zc)),
	]
	return _join(parts, "SM_AirlockSternDoor_Frame_FB")


def _slot(obj: bpy.types.Object, name: str) -> None:
	mat = bpy.data.materials.get(name)
	if mat is None:
		mat = bpy.data.materials.new(name)
	obj.data.materials.clear()
	obj.data.materials.append(mat)


def _panel() -> bpy.types.Object:
	"""Wall plate, thin in X. +X faces the room. Outer size stays 10×36×52 cm.

	Material slots: body, trim, dark screen, door-state bar, module-status bulb.
	"""
	body = _box("body", (8.0, 36.0, 52.0), (-1.0, 0.0, 0.0))
	_slot(body, "DoorPanel_Body")

	face = _box("face", (1.6, 32.0, 46.0), (3.2, 0.0, 0.0))
	_slot(face, "DoorPanel_Trim")

	screen = _box("screen", (0.7, 22.0, 16.0), (4.15, 0.0, 7.0))
	_slot(screen, "DoorPanel_Screen")

	door_lamp = _box("door_lamp", (0.8, 16.0, 4.2), (4.6, 0.0, 7.0))
	_slot(door_lamp, "DoorPanel_DoorLamp")

	bpy.ops.mesh.primitive_cylinder_add(
		vertices=20,
		radius=2.5,
		depth=0.9,
		location=(4.55, 9.0, -12.0),
		rotation=(0.0, math.pi * 0.5, 0.0),
	)
	bulb = bpy.context.active_object
	bulb.name = "status_lamp"
	_apply(bulb)
	_slot(bulb, "DoorPanel_StatusLamp")

	collar = _box("collar", (1.2, 6.6, 6.6), (4.0, 9.0, -12.0))
	_slot(collar, "DoorPanel_Trim")

	joined = _join(
		[body, face, screen, door_lamp, bulb, collar],
		"SM_DoorControlPanel",
	)
	print(
		"PANEL_DIM",
		f"{joined.dimensions.x:.2f} {joined.dimensions.y:.2f} {joined.dimensions.z:.2f}",
	)
	return joined


def main() -> None:
	_ensure_unit_cm()

	_clear_scene()
	_export(_leaf("SM_SlidingDoor_Leaf", NARROW_W, NARROW_T, NARROW_H), "SM_SlidingDoor_Leaf.fbx")

	_clear_scene()
	_export(
		_leaf("SM_AirlockSternDoor_Leaf", STERN_LEAF_W, STERN_LEAF_T, STERN_LEAF_H),
		"SM_AirlockSternDoor_Leaf.fbx",
	)

	_clear_scene()
	_export(_stern_frame(), "SM_AirlockSternDoor_Frame_FB.fbx")

	_clear_scene()
	_export(_panel(), "SM_DoorControlPanel.fbx")


if __name__ == "__main__":
	main()
