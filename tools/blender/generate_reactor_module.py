"""
Hermetic 1x1x1 reactor compartment and a separate calm reactor machine.

Grid matches ship_builder_grid: 800 x 800 x 400 cm, floor top at -184.
The dock wall is the right face (the training ship places this module on the
left of TV_Engineering; the corridor's right wall keeps the hull breach).

  blender --background --python tools/blender/generate_reactor_module.py

1 Blender unit = 1 cm. Each FBX is local-centered; placements are the
RelativeTransform translations.
"""

from __future__ import annotations

import json
import math
from pathlib import Path

import bpy

PROJECT_ROOT = Path(__file__).resolve().parents[2]
EXPORT_DIR = PROJECT_ROOT / "Content" / "Meshes" / "Reactor"
PLACEMENTS_PATH = EXPORT_DIR / "part_placements.json"

PANEL_XY = 800.0
PANEL_Z = 400.0
FLOOR_THICK = 16.0
WALL_THICK = 20.0
HALF_XY = PANEL_XY * 0.5
HALF_Z = PANEL_Z * 0.5
FLOOR_REL_Z = -(HALF_Z - FLOOR_THICK * 0.5)  # -192
FLOOR_TOP_Z = FLOOR_REL_Z + FLOOR_THICK * 0.5  # -184
CEILING_REL_Z = HALF_Z - 9.0  # 191
WALL_OFF = HALF_XY - 10.0  # 390
FACE_OFF = HALF_XY - 9.0  # 391

PLACEMENTS: dict[str, list[float]] = {}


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


def _apply(obj: bpy.types.Object) -> None:
	bpy.ops.object.select_all(action="DESELECT")
	obj.select_set(True)
	bpy.context.view_layer.objects.active = obj
	bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
	obj.select_set(False)


def _material(name: str, color: tuple[float, float, float], metallic: float, rough: float) -> bpy.types.Material:
	mat = bpy.data.materials.new(name)
	mat.use_nodes = True
	bsdf = next(node for node in mat.node_tree.nodes if node.type == "BSDF_PRINCIPLED")
	bsdf.inputs[0].default_value = (color[0], color[1], color[2], 1.0)
	for socket in bsdf.inputs:
		if socket.identifier in ("Metallic", "metallic"):
			socket.default_value = metallic
		elif socket.identifier in ("Roughness", "roughness"):
			socket.default_value = rough
	return mat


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
		vertices=24,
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
	mat: bpy.types.Material,
) -> bpy.types.Object:
	bpy.ops.mesh.primitive_torus_add(
		major_radius=major,
		minor_radius=minor,
		major_segments=24,
		minor_segments=8,
		location=loc,
	)
	obj = bpy.context.active_object
	obj.name = name
	_apply(obj)
	obj.data.materials.append(mat)
	return obj


def _aabb(obj: bpy.types.Object) -> tuple[float, float, float, float, float, float]:
	half = obj.dimensions * 0.5
	loc = obj.location
	return (
		loc.x - half.x,
		loc.y - half.y,
		loc.z - half.z,
		loc.x + half.x,
		loc.y + half.y,
		loc.z + half.z,
	)


def _overlap(a: tuple[float, float, float, float, float, float], b: tuple[float, float, float, float, float, float]) -> tuple[float, float, float]:
	return (
		min(a[3], b[3]) - max(a[0], b[0]),
		min(a[4], b[4]) - max(a[1], b[1]),
		min(a[5], b[5]) - max(a[2], b[2]),
	)


def _require_overlap(label: str, a: bpy.types.Object, b: bpy.types.Object, axes: str, minimum: float = 2.0) -> None:
	overlap = _overlap(_aabb(a), _aabb(b))
	axis_index = {"x": 0, "y": 1, "z": 2}
	for axis in axes:
		depth = overlap[axis_index[axis]]
		if depth < minimum:
			raise SystemExit(f"HERMETIC FAIL {label} axis {axis}: overlap {depth:.2f} < {minimum:.0f} cm")
	print(f"HERMETIC {label} overlap=({overlap[0]:.1f}, {overlap[1]:.1f}, {overlap[2]:.1f})")


def _force_slots(obj: bpy.types.Object, materials: list[bpy.types.Material]) -> None:
	mesh = obj.data
	old = list(mesh.materials)
	for poly in mesh.polygons:
		current = old[poly.material_index] if poly.material_index < len(old) else None
		poly.material_index = materials.index(current) if current in materials else 0
	mesh.materials.clear()
	for mat in materials:
		mesh.materials.append(mat)


def _export(obj: bpy.types.Object, filename: str) -> None:
	EXPORT_DIR.mkdir(parents=True, exist_ok=True)
	bpy.ops.object.select_all(action="DESELECT")
	obj.select_set(True)
	bpy.context.view_layer.objects.active = obj
	bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")
	placement = (round(float(obj.location.x), 2), round(float(obj.location.y), 2), round(float(obj.location.z), 2))
	saved = tuple(obj.location)
	obj.location = (0.0, 0.0, 0.0)
	bpy.ops.export_scene.fbx(
		filepath=str(EXPORT_DIR / filename),
		use_selection=True,
		apply_unit_scale=True,
		apply_scale_options="FBX_SCALE_NONE",
		axis_forward="-Y",
		axis_up="Z",
		mesh_smooth_type="FACE",
		use_mesh_modifiers=True,
	)
	obj.location = saved
	PLACEMENTS[obj.name] = list(placement)
	print(f"Exported {filename} placement={placement} size={tuple(round(v, 1) for v in obj.dimensions)}")


def build_shell(hull: bpy.types.Material, light: bpy.types.Material) -> dict[str, bpy.types.Object]:
	floor = _box("SM_Reactor_Floor", (PANEL_XY, PANEL_XY, FLOOR_THICK), (0.0, 0.0, FLOOR_REL_Z), hull)
	ceiling_slab = _box("CeilingSlab", (PANEL_XY, PANEL_XY, FLOOR_THICK), (0.0, 0.0, CEILING_REL_Z), hull)
	# 6 cm panel: 4 cm below the inner ceiling face, 2 cm buried in the slab.
	ceiling_light = _box("CeilingLight", (220.0, 90.0, 6.0), (0.0, 40.0, 182.0), light)
	bpy.ops.object.select_all(action="DESELECT")
	ceiling_slab.select_set(True)
	ceiling_light.select_set(True)
	bpy.context.view_layer.objects.active = ceiling_slab
	bpy.ops.object.join()
	ceiling = bpy.context.active_object
	ceiling.name = "SM_Reactor_Ceiling"
	_force_slots(ceiling, [hull, light])
	bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")

	left = _box("SM_Reactor_Shell_Left", (PANEL_XY, WALL_THICK, PANEL_Z), (0.0, -WALL_OFF, 0.0), hull)
	right = _box("SM_Reactor_Wall_Right", (PANEL_XY, WALL_THICK, PANEL_Z), (0.0, WALL_OFF, 0.0), hull)
	front = _box("SM_Reactor_Shell_Front", (WALL_THICK, PANEL_XY, PANEL_Z), (FACE_OFF, 0.0, 0.0), hull)
	back = _box("SM_Reactor_Shell_Back", (WALL_THICK, PANEL_XY, PANEL_Z), (-FACE_OFF, 0.0, 0.0), hull)

	floor_top = _aabb(floor)[5]
	if abs(floor_top - FLOOR_TOP_Z) > 0.6:
		raise SystemExit(f"HERMETIC FAIL floor top {floor_top:.2f} != {FLOOR_TOP_Z:.0f}")

	for wall in (left, right, front, back):
		_require_overlap(f"floor/{wall.name}", floor, wall, "xyz")
		_require_overlap(f"ceiling/{wall.name}", ceiling, wall, "xyz")
	_require_overlap("left/front", left, front, "xyz")
	_require_overlap("left/back", left, back, "xyz")
	_require_overlap("right/front", right, front, "xyz")
	_require_overlap("right/back", right, back, "xyz")
	print("HERMETIC shell OK")
	return {
		"floor": floor,
		"ceiling": ceiling,
		"left": left,
		"right": right,
		"front": front,
		"back": back,
	}


def _project_uv(obj: bpy.types.Object, normal_axis: int) -> None:
	"""Stretch the faces that look along normal_axis across UV 0..1."""
	mesh = obj.data
	if not mesh.uv_layers:
		mesh.uv_layers.new(name="UVMap")
	uv_layer = mesh.uv_layers.active
	axes = [0, 1, 2]
	axes.remove(normal_axis)
	u_axis, v_axis = axes
	front = []
	us: list[float] = []
	vs: list[float] = []
	for poly in mesh.polygons:
		if abs(poly.normal[normal_axis]) < 0.5:
			continue
		front.append(poly)
		for vertex_index in poly.vertices:
			co = mesh.vertices[vertex_index].co
			us.append(co[u_axis])
			vs.append(co[v_axis])
	if not front:
		return
	min_u, max_u = min(us), max(us)
	min_v, max_v = min(vs), max(vs)
	span_u = max(max_u - min_u, 0.001)
	span_v = max(max_v - min_v, 0.001)
	for poly in mesh.polygons:
		facing = abs(poly.normal[normal_axis]) >= 0.5
		for loop_index in poly.loop_indices:
			if not facing:
				uv_layer.data[loop_index].uv = (0.02, 0.02)
				continue
			co = mesh.vertices[mesh.loops[loop_index].vertex_index].co
			uv_layer.data[loop_index].uv = ((co[u_axis] - min_u) / span_u, (co[v_axis] - min_v) / span_v)


def build_machine(
	dark: bpy.types.Material,
	hull: bpy.types.Material,
	core: bpy.types.Material,
	panel: bpy.types.Material,
	glow: bpy.types.Material,
) -> bpy.types.Object:
	# Against the left wall, clear of the right-hand door. Bottom sits 2 cm into the floor.
	origin = (30.0, -230.0)
	pedestal_z = FLOOR_TOP_Z + 10.0
	parts = [
		_box("Pedestal", (240.0, 200.0, 24.0), (origin[0], origin[1], pedestal_z), dark),
		_box("Skirt", (280.0, 230.0, 8.0), (origin[0], origin[1], FLOOR_TOP_Z + 2.0), dark),
		_cylinder("Core", 46.0, 210.0, (origin[0], origin[1], pedestal_z + 12.0 + 105.0), (0.0, 0.0, 0.0), core),
		_torus("RingLow", 78.0, 6.0, (origin[0], origin[1], pedestal_z + 40.0), hull),
		_torus("RingHigh", 78.0, 6.0, (origin[0], origin[1], pedestal_z + 180.0), hull),
		_box("ExchangerL", (64.0, 48.0, 130.0), (origin[0] - 145.0, origin[1], pedestal_z + 70.0), hull),
		_box("ExchangerR", (64.0, 48.0, 130.0), (origin[0] + 145.0, origin[1], pedestal_z + 70.0), hull),
		_cylinder(
			"PipeL",
			9.0,
			90.0,
			(origin[0] - 95.0, origin[1], pedestal_z + 90.0),
			(0.0, 1.5707963, 0.0),
			dark,
		),
		_cylinder(
			"PipeR",
			9.0,
			90.0,
			(origin[0] + 95.0, origin[1], pedestal_z + 90.0),
			(0.0, 1.5707963, 0.0),
			dark,
		),
		_cylinder("Cap", 34.0, 22.0, (origin[0], origin[1], pedestal_z + 12.0 + 210.0 + 8.0), (0.0, 0.0, 0.0), hull),
	]
	# Console on the door side (+Y). Screen faces the entrance.
	pedestal_top = FLOOR_TOP_Z + 22.0
	console = _box("Console", (124.0, 22.0, 96.0), (origin[0], origin[1] + 111.0, pedestal_top + 48.0), hull)
	screen = _box("Screen", (78.0, 3.0, 50.0), (origin[0], origin[1] + 123.5, pedestal_top + 62.0), panel)
	_project_uv(screen, 1)
	ledge = _box("Ledge", (112.0, 34.0, 8.0), (origin[0], origin[1] + 116.0, pedestal_top + 6.0), dark)
	parts.extend([console, screen, ledge])
	for index, lamp_z in enumerate((28.0, 48.0, 68.0)):
		parts.append(
			_box(
				f"Lamp{index}",
				(8.0, 5.0, 8.0),
				(origin[0] + 52.0, origin[1] + 123.0, pedestal_top + lamp_z),
				core,
			)
		)
	core_center = (origin[0], origin[1], pedestal_z + 12.0 + 105.0)
	glow_y = _box("GlowCardY", (78.0, 2.0, 150.0), core_center, glow)
	_project_uv(glow_y, 1)
	glow_x = _box("GlowCardX", (2.0, 78.0, 150.0), core_center, glow)
	_project_uv(glow_x, 0)
	parts.extend([glow_y, glow_x])
	for index, (dx, dy) in enumerate(((-78.0, -78.0), (-78.0, 78.0), (78.0, -78.0), (78.0, 78.0))):
		parts.append(
			_box(
				f"Pillar{index}",
				(18.0, 18.0, 200.0),
				(origin[0] + dx, origin[1] + dy, pedestal_z + 12.0 + 100.0),
				hull,
			)
		)

	bpy.ops.object.select_all(action="DESELECT")
	for obj in parts:
		obj.select_set(True)
	bpy.context.view_layer.objects.active = parts[0]
	bpy.ops.object.join()
	machine = bpy.context.active_object
	machine.name = "SM_Reactor_Machine"
	_force_slots(machine, [dark, hull, core, panel, glow])
	bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")

	min_x, min_y, min_z, max_x, max_y, max_z = _aabb(machine)
	if min_z > FLOOR_TOP_Z + 0.5 or min_z < FLOOR_TOP_Z - 4.0:
		raise SystemExit(f"HERMETIC FAIL machine bottom {min_z:.2f} not seated on floor {FLOOR_TOP_Z:.0f}")
	if max_z > 175.0:
		raise SystemExit(f"HERMETIC FAIL machine top {max_z:.2f} hits the ceiling")
	if max_y > -80.0:
		raise SystemExit(f"HERMETIC FAIL machine reaches the door side, max Y {max_y:.1f}")
	if min_y < -370.0 or min_x < -370.0 or max_x > 370.0:
		raise SystemExit(f"HERMETIC FAIL machine pierces a wall AABB=({min_x:.1f},{min_y:.1f})-({max_x:.1f},{max_y:.1f})")
	center = machine.location
	if abs(center.x) < 5.0 and abs(center.y) < 5.0:
		raise SystemExit("HERMETIC FAIL machine is at module center")
	print(
		f"HERMETIC machine OK bottom={min_z:.1f} top={max_z:.1f} "
		f"span=({min_x:.1f},{min_y:.1f})-({max_x:.1f},{max_y:.1f})"
	)
	# convert_scene turns Blender +Y into UE -Y, so the console would face the left wall.
	# Half a turn puts that face on UE +Y, toward the door.
	machine.rotation_euler[2] = math.pi
	_apply(machine)
	bpy.ops.object.select_all(action="DESELECT")
	machine.select_set(True)
	bpy.context.view_layer.objects.active = machine
	bpy.ops.object.origin_set(type="ORIGIN_GEOMETRY", center="BOUNDS")
	return machine


def main() -> None:
	_clear_scene()
	_units()
	hull = _material("M_Reactor_Hull", (0.72, 0.74, 0.76), 0.7, 0.38)
	dark = _material("M_Reactor_Dark", (0.10, 0.11, 0.12), 0.82, 0.32)
	core = _material("M_Reactor_Core", (0.35, 0.85, 0.95), 0.15, 0.2)
	panel = _material("M_Reactor_Panel", (0.05, 0.08, 0.1), 0.2, 0.4)
	glow = _material("M_Reactor_Glow", (0.4, 0.9, 1.0), 0.0, 0.2)
	light = _material("M_Reactor_Light", (0.9, 0.92, 0.88), 0.0, 0.4)

	shell = build_shell(hull, light)
	for obj in shell.values():
		_export(obj, f"{obj.name}.fbx")

	machine = build_machine(dark, hull, core, panel, glow)
	_export(machine, "SM_Reactor_Machine.fbx")

	with open(PLACEMENTS_PATH, "w", encoding="utf-8", newline="\n") as handle:
		json.dump(PLACEMENTS, handle, indent="\t")
		handle.write("\n")
	print(f"Wrote {PLACEMENTS_PATH}")


if __name__ == "__main__":
	main()
