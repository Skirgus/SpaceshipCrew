"""
Генерация мешей для тренировки инженера в Blender (E0).

Запуск через Blender MCP execute_blender_code (exec файла) или:
  blender --background --python tools/blender/generate_engineer_training_meshes.py

Экспорт FBX в Content/Meshes/EngineerTraining/ (см. UE import_uniform_scale в скилле модулей).
Масштаб: 1 Blender unit = 1 cm (как UE).
"""

from __future__ import annotations

import math
import os
from pathlib import Path

import bpy

# Корень проекта SpaceshipCrew (…/tools/blender/ → parents[2])
PROJECT_ROOT = Path(__file__).resolve().parents[2]
EXPORT_DIR = PROJECT_ROOT / "Content" / "Meshes" / "EngineerTraining"


def _clear_scene() -> None:
	bpy.ops.object.select_all(action="SELECT")
	bpy.ops.object.delete(use_global=False)
	for block in bpy.data.meshes:
		bpy.data.meshes.remove(block)


def _ensure_unit_cm() -> None:
	scene = bpy.context.scene
	scene.unit_settings.system = "METRIC"
	scene.unit_settings.scale_length = 0.01  # 1 BU = 1 cm


def _apply_all(obj: bpy.types.Object) -> None:
	bpy.context.view_layer.objects.active = obj
	obj.select_set(True)
	bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
	obj.select_set(False)


def _box(name: str, size: tuple[float, float, float], location: tuple[float, float, float]) -> bpy.types.Object:
	bpy.ops.mesh.primitive_cube_add(size=1.0, location=location)
	obj = bpy.context.active_object
	obj.name = name
	obj.scale = size
	_apply_all(obj)
	return obj


def _join(objects: list[bpy.types.Object], name: str) -> bpy.types.Object:
	bpy.ops.object.select_all(action="DESELECT")
	if len(objects) == 1:
		obj = objects[0]
		obj.name = name
		bpy.context.view_layer.objects.active = obj
		obj.select_set(True)
		bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")
		obj.location = (0.0, 0.0, 0.0)
		_apply_all(obj)
		return obj

	for obj in objects:
		obj.select_set(True)
	bpy.context.view_layer.objects.active = objects[0]
	bpy.ops.object.join()
	joined = bpy.context.active_object
	joined.name = name
	bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")
	joined.location = (0.0, 0.0, 0.0)
	_apply_all(joined)
	return joined


def _export_fbx(obj: bpy.types.Object, filename: str) -> Path:
	EXPORT_DIR.mkdir(parents=True, exist_ok=True)
	path = EXPORT_DIR / filename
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
	return path


def build_energy_console() -> Path:
	"""Консоль энергосети: корпус + экран + постамент (occupy-friendly)."""
	_clear_scene()
	_ensure_unit_cm()
	parts = [
		_box("EC_Base", (80.0, 60.0, 10.0), (0.0, 0.0, 5.0)),
		_box("EC_Body", (70.0, 40.0, 90.0), (0.0, 10.0, 55.0)),
		_box("EC_Screen", (50.0, 4.0, 35.0), (0.0, -12.0, 70.0)),
		_box("EC_Panel", (55.0, 25.0, 4.0), (0.0, -5.0, 40.0)),
	]
	joined = _join(parts, "SM_EnergyConsole")
	# Поднять так, чтобы низ стоял на Z=0
	min_z = min((v.co.z for v in joined.data.vertices), default=0.0)
	joined.location.z -= min_z
	_apply_all(joined)
	return _export_fbx(joined, "SM_EnergyConsole.fbx")


def _cylinder(
	name: str,
	radius: float,
	depth: float,
	location: tuple[float, float, float],
	rotation_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
	vertices: int = 16,
) -> bpy.types.Object:
	bpy.ops.mesh.primitive_cylinder_add(
		vertices=vertices,
		radius=radius,
		depth=depth,
		location=location,
		rotation=rotation_euler,
	)
	obj = bpy.context.active_object
	obj.name = name
	_apply_all(obj)
	return obj


def _cone(
	name: str,
	radius1: float,
	radius2: float,
	depth: float,
	location: tuple[float, float, float],
	rotation_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
	vertices: int = 16,
) -> bpy.types.Object:
	bpy.ops.mesh.primitive_cone_add(
		vertices=vertices,
		radius1=radius1,
		radius2=radius2,
		depth=depth,
		location=location,
		rotation=rotation_euler,
	)
	obj = bpy.context.active_object
	obj.name = name
	_apply_all(obj)
	return obj


def _mat(name: str, color: tuple[float, float, float, float], metallic: float = 0.0, rough: float = 0.5, emit: float = 0.0) -> bpy.types.Material:
	mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
	mat.use_nodes = True
	bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
	bsdf.inputs["Base Color"].default_value = color
	bsdf.inputs["Metallic"].default_value = metallic
	bsdf.inputs["Roughness"].default_value = rough
	emit_key = "Emission Color" if "Emission Color" in bsdf.inputs else "Emission"
	if emit_key in bsdf.inputs:
		bsdf.inputs[emit_key].default_value = (color[0], color[1], color[2], 1.0)
	if "Emission Strength" in bsdf.inputs:
		bsdf.inputs["Emission Strength"].default_value = emit
	mat.diffuse_color = color
	return mat


def _assign_mat(obj: bpy.types.Object, mat: bpy.types.Material) -> None:
	if obj.data.materials:
		obj.data.materials[0] = mat
	else:
		obj.data.materials.append(mat)


def _cyl_from_to(
	name: str,
	radius: float,
	start: tuple[float, float, float],
	end: tuple[float, float, float],
	vertices: int = 16,
) -> bpy.types.Object:
	"""Cylinder whose ends sit on start/end (axis along segment)."""
	sx, sy, sz = start
	ex, ey, ez = end
	dx, dy, dz = ex - sx, ey - sy, ez - sz
	length = math.sqrt(dx * dx + dy * dy + dz * dz)
	if length < 1.0e-4:
		length = 1.0
		dx, dy, dz = 0.0, 0.0, 1.0
	cx, cy, cz = (sx + ex) * 0.5, (sy + ey) * 0.5, (sz + ez) * 0.5
	# Default cylinder axis = +Z. Rotate Z → direction.
	direction = (dx / length, dy / length, dz / length)
	# Track quat: local +Z to direction.
	from mathutils import Vector, Matrix

	z_axis = Vector((0.0, 0.0, 1.0))
	target = Vector(direction)
	quat = z_axis.rotation_difference(target)
	euler = quat.to_euler("XYZ")
	bpy.ops.mesh.primitive_cylinder_add(
		vertices=vertices,
		radius=radius,
		depth=length,
		location=(cx, cy, cz),
		rotation=(euler.x, euler.y, euler.z),
	)
	obj = bpy.context.active_object
	obj.name = name
	_apply_all(obj)
	return obj


def _cone_from_to(
	name: str,
	radius1: float,
	radius2: float,
	start: tuple[float, float, float],
	end: tuple[float, float, float],
	vertices: int = 16,
) -> bpy.types.Object:
	"""Cone: wide at start, narrow at end."""
	sx, sy, sz = start
	ex, ey, ez = end
	dx, dy, dz = ex - sx, ey - sy, ez - sz
	length = math.sqrt(dx * dx + dy * dy + dz * dz)
	if length < 1.0e-4:
		length = 1.0
		dx, dy, dz = 0.0, 0.0, 1.0
	cx, cy, cz = (sx + ex) * 0.5, (sy + ey) * 0.5, (sz + ez) * 0.5
	from mathutils import Vector

	z_axis = Vector((0.0, 0.0, 1.0))
	target = Vector((dx / length, dy / length, dz / length))
	euler = z_axis.rotation_difference(target).to_euler("XYZ")
	bpy.ops.mesh.primitive_cone_add(
		vertices=vertices,
		radius1=radius1,
		radius2=radius2,
		depth=length,
		location=(cx, cy, cz),
		rotation=(euler.x, euler.y, euler.z),
	)
	obj = bpy.context.active_object
	obj.name = name
	_apply_all(obj)
	return obj


def build_repair_torch() -> Path:
	"""Handheld plasma cutter as one solid join — overlapping segments, no air gaps."""
	_clear_scene()
	_ensure_unit_cm()

	mat_metal = _mat("M_Torch_Metal", (0.45, 0.48, 0.52, 1.0), metallic=0.85, rough=0.35)
	mat_dark = _mat("M_Torch_Dark", (0.08, 0.09, 0.11, 1.0), metallic=0.4, rough=0.55)
	mat_accent = _mat("M_Torch_Accent", (0.15, 0.55, 0.75, 1.0), metallic=0.2, rough=0.4)
	mat_tip = _mat("M_Torch_Tip", (0.4, 0.85, 1.0, 1.0), metallic=0.0, rough=0.25, emit=4.0)

	# Vertical stack (Z up). Each joint overlaps ~2 cm so islands don't float.
	# Grip 0..26, body 24..36, collar 34..38, then gooseneck continuous to tip.
	grip = _cyl_from_to("Torch_Grip", 2.2, (0.0, 0.0, 0.0), (0.0, 0.0, 26.0), vertices=18)
	_assign_mat(grip, mat_metal)
	flange = _cyl_from_to("Torch_Flange", 2.9, (0.0, 0.0, 0.0), (0.0, 0.0, 3.0), vertices=16)
	_assign_mat(flange, mat_dark)
	trigger = _box("Torch_Trigger", (1.8, 3.2, 5.0), (0.0, -2.6, 12.0))
	_assign_mat(trigger, mat_dark)
	# Guard plate fused into grip (overlaps trigger).
	guard = _box("Torch_Guard", (3.4, 1.4, 9.0), (0.0, -3.8, 12.5))
	_assign_mat(guard, mat_metal)

	# Fuel bottle fused to grip (+Y).
	bottle = _cyl_from_to("Torch_Bottle", 3.0, (0.0, 5.2, 4.0), (0.0, 5.2, 20.0), vertices=16)
	_assign_mat(bottle, mat_dark)
	# Bridge grip ↔ bottle (no gap).
	bridge = _box("Torch_Bridge", (2.4, 4.0, 6.0), (0.0, 2.6, 12.0))
	_assign_mat(bridge, mat_dark)
	cap = _cyl_from_to("Torch_Cap", 2.2, (0.0, 5.2, 18.5), (0.0, 5.2, 22.0), vertices=12)
	_assign_mat(cap, mat_accent)
	# Hose: bottle cap → body (overlapping both ends).
	hose = _cyl_from_to("Torch_Hose", 0.8, (0.0, 5.2, 21.0), (0.0, 1.0, 28.0), vertices=10)
	_assign_mat(hose, mat_dark)

	body = _cyl_from_to("Torch_Body", 3.0, (0.0, 0.0, 24.0), (0.0, 0.0, 36.0), vertices=16)
	_assign_mat(body, mat_dark)
	collar = _cyl_from_to("Torch_Collar", 3.5, (0.0, 0.0, 34.5), (0.0, 0.0, 38.0), vertices=16)
	_assign_mat(collar, mat_accent)

	# Continuous gooseneck: three overlapping segments bending toward -Y.
	# Collar top (0,0,38) → mid → tip. Overlap 2 cm at each joint.
	neck = _cyl_from_to("Torch_Neck", 1.9, (0.0, 0.0, 36.5), (0.0, -3.5, 44.0), vertices=14)
	_assign_mat(neck, mat_metal)
	nozzle = _cone_from_to("Torch_Nozzle", 2.2, 0.9, (0.0, -2.8, 42.5), (0.0, -6.0, 49.0), vertices=14)
	_assign_mat(nozzle, mat_dark)
	tip = _cyl_from_to("Torch_Tip", 0.7, (0.0, -5.5, 48.0), (0.0, -7.2, 52.5), vertices=12)
	_assign_mat(tip, mat_tip)

	parts = [
		grip,
		flange,
		trigger,
		guard,
		bottle,
		bridge,
		cap,
		hose,
		body,
		collar,
		neck,
		nozzle,
		tip,
	]
	joined = _join(parts, "SM_RepairTorch")

	bb_world = [joined.matrix_world @ v.co for v in joined.data.vertices]
	min_z = min(p.z for p in bb_world)
	joined.location.z -= min_z
	_apply_all(joined)

	# Origin at grip mid (~13 cm) for hand_r.
	bpy.context.scene.cursor.location = (0.0, 0.0, 13.0)
	bpy.ops.object.select_all(action="DESELECT")
	joined.select_set(True)
	bpy.context.view_layer.objects.active = joined
	bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
	joined.location = (0.0, 0.0, 0.0)
	_apply_all(joined)

	verts = [joined.matrix_world @ v.co for v in joined.data.vertices]
	tip_pt = max(verts, key=lambda p: p.z - 0.2 * p.y)
	# Flame slightly past tip along gooseneck (-Y, +Z).
	flame_loc = (float(tip_pt.x), float(tip_pt.y) - 0.8, float(tip_pt.z) + 1.2)

	flame = bpy.data.objects.new("FX_Flame", None)
	flame.empty_display_type = "SPHERE"
	flame.empty_display_size = 1.5
	bpy.context.collection.objects.link(flame)
	flame.parent = joined
	flame.location = flame_loc
	joined["EffectAnchorLocal"] = flame_loc

	fbx_path = EXPORT_DIR / "SM_RepairTorch.fbx"
	EXPORT_DIR.mkdir(parents=True, exist_ok=True)
	bpy.ops.object.select_all(action="DESELECT")
	joined.select_set(True)
	flame.select_set(True)
	bpy.context.view_layer.objects.active = joined
	bpy.ops.export_scene.fbx(
		filepath=str(fbx_path),
		use_selection=True,
		apply_unit_scale=True,
		apply_scale_options="FBX_SCALE_NONE",
		axis_forward="-Y",
		axis_up="Z",
		mesh_smooth_type="FACE",
		object_types={"MESH", "EMPTY"},
	)
	return fbx_path


def build_panel(name: str, cracked: bool) -> Path:
	"""Настенная панель 120×8×180; damaged = выдавленный «пробой»."""
	_clear_scene()
	_ensure_unit_cm()
	parts = [_box("Panel_Main", (120.0, 8.0, 180.0), (0.0, 0.0, 90.0))]
	if cracked:
		parts.append(_box("Panel_Scar", (40.0, 12.0, 50.0), (10.0, -2.0, 100.0)))
		parts.append(_box("Panel_Scar2", (25.0, 14.0, 30.0), (-20.0, -3.0, 70.0)))
	joined = _join(parts, name)
	min_z = min((v.co.z for v in joined.data.vertices), default=0.0)
	joined.location.z -= min_z
	_apply_all(joined)
	return _export_fbx(joined, f"{name}.fbx")


def build_tech_bay_shell() -> Path:
	"""
	Упрощённый tech-bay 1×1×1 (600×600×400): пол + потолок + 3 стены (Front открыт для стыка).
	Для тренировочного уровня; стыковка с CorridorPanels через Front.
	"""
	_clear_scene()
	_ensure_unit_cm()
	# Пол / потолок (толщина ~16)
	floor = _box("TB_Floor", (800.0, 800.0, 16.0), (0.0, 0.0, -192.0))
	ceil = _box("TB_Ceil", (800.0, 800.0, 16.0), (0.0, 0.0, 191.0))
	left = _box("TB_Left", (800.0, 20.0, 400.0), (0.0, -390.0, 0.0))
	right = _box("TB_Right", (800.0, 20.0, 400.0), (0.0, 390.0, 0.0))
	back = _box("TB_Back", (20.0, 800.0, 400.0), (-391.0, 0.0, 0.0))
	joined = _join([floor, ceil, left, right, back], "SM_TechBay_Interior_1x1x1")
	joined.location = (0.0, 0.0, 0.0)
	_apply_all(joined)
	return _export_fbx(joined, "SM_TechBay_Interior_1x1x1.fbx")


def main() -> None:
	paths = [
		build_energy_console(),
		build_repair_torch(),
		build_panel("SM_HullPanel_Intact", cracked=False),
		build_panel("SM_HullPanel_Damaged", cracked=True),
		build_tech_bay_shell(),
	]
	print("Exported:")
	for p in paths:
		print(f"  {p}")


if __name__ == "__main__":
	main()
