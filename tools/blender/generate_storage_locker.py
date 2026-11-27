"""
Шкаф инженерного отсека в палитре кресла экипажа.

1 Blender unit = 1 cm.
Корпус: origin на полу, в центре пятна. Перед (+X в UE) открыт.
Створка: origin на оси петли, в закрытом положении уходит в UE −Y.
Экспорт как у кресла: UE (x, y, z) = (blender_x, −blender_y, blender_z).

Петля в UE, см. AStorageFurniture: (HINGE_X, HINGE_Y, 0).
Положительный yaw створки открывает её в комнату (+X).

Запуск:
  blender --background --python tools/blender/generate_storage_locker.py
"""

from __future__ import annotations

import math
from pathlib import Path

import bpy

PROJECT_ROOT = Path(__file__).resolve().parents[2]
EXPORT_DIR = PROJECT_ROOT / "Content" / "Meshes" / "Equipment"

# След на полу. Перед — +X, петля — переднее ребро +Y.
HALF_D = 24.0
HALF_W = 38.0
HEIGHT = 188.0
WALL = 3.0
PLINTH = 10.0

# Ось петли. Створка в C++ сидит в нуле относительно DoorHinge.
HINGE_X = 26.2
HINGE_Y = 37.0

PREVIEW_DIR = PROJECT_ROOT / "tools" / "blender" / "_preview"


def _clear_meshes() -> None:
	for obj in list(bpy.data.objects):
		if obj.type == "MESH":
			bpy.data.objects.remove(obj, do_unlink=True)
	for block in list(bpy.data.meshes):
		if block.users == 0:
			bpy.data.meshes.remove(block)


def _ensure_units() -> None:
	scene = bpy.context.scene
	scene.unit_settings.system = "METRIC"
	scene.unit_settings.scale_length = 0.01
	scene.view_settings.view_transform = "Standard"


def _mat(name: str, color: tuple[float, float, float], roughness: float, metallic: float) -> bpy.types.Material:
	existing = bpy.data.materials.get(name)
	mat = existing or bpy.data.materials.new(name)
	mat.use_nodes = True
	bsdf = next(node for node in mat.node_tree.nodes if node.type == "BSDF_PRINCIPLED")
	bsdf.inputs["Base Color"].default_value = (color[0], color[1], color[2], 1.0)
	bsdf.inputs["Roughness"].default_value = roughness
	bsdf.inputs["Metallic"].default_value = metallic
	mat.diffuse_color = (color[0], color[1], color[2], 1.0)
	return mat


def _apply_rot_scale(obj: bpy.types.Object) -> None:
	bpy.ops.object.select_all(action="DESELECT")
	obj.select_set(True)
	bpy.context.view_layer.objects.active = obj
	bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)


def _bevel(obj: bpy.types.Object, width: float, segments: int = 2) -> None:
	if width <= 0.05:
		return
	mod = obj.modifiers.new("Bevel", "BEVEL")
	mod.width = width
	mod.segments = segments
	try:
		mod.limit_method = "ANGLE"
		mod.angle_limit = math.radians(35.0)
	except Exception:
		pass
	bpy.ops.object.select_all(action="DESELECT")
	obj.select_set(True)
	bpy.context.view_layer.objects.active = obj
	bpy.ops.object.modifier_apply(modifier=mod.name)


def _shade(obj: bpy.types.Object) -> None:
	bpy.ops.object.select_all(action="DESELECT")
	obj.select_set(True)
	bpy.context.view_layer.objects.active = obj
	bpy.ops.object.shade_smooth()


def _box(
	name: str,
	size: tuple[float, float, float],
	location: tuple[float, float, float],
	bevel: float,
	material: bpy.types.Material,
) -> bpy.types.Object:
	bpy.ops.mesh.primitive_cube_add(size=1.0, location=location)
	obj = bpy.context.active_object
	obj.name = name
	obj.scale = size
	_apply_rot_scale(obj)
	_bevel(obj, min(bevel, min(size) * 0.28))
	obj.data.materials.append(material)
	_shade(obj)
	return obj


def _cyl_z(
	name: str,
	radius: float,
	depth: float,
	location: tuple[float, float, float],
	material: bpy.types.Material,
	vertices: int = 16,
) -> bpy.types.Object:
	bpy.ops.mesh.primitive_cylinder_add(
		vertices=vertices,
		radius=radius,
		depth=depth,
		location=location,
	)
	obj = bpy.context.active_object
	obj.name = name
	if material:
		obj.data.materials.append(material)
	_shade(obj)
	return obj


def _ue(center: tuple[float, float, float]) -> tuple[float, float, float]:
	"""UE (x, y, z) → Blender, чтобы экспорт вернул те же UE-координаты."""
	return (center[0], -center[1], center[2])


def _ue_box(
	name: str,
	size: tuple[float, float, float],
	center: tuple[float, float, float],
	bevel: float,
	material: bpy.types.Material,
) -> bpy.types.Object:
	return _box(name, size, _ue(center), bevel, material)


def _ue_cyl_z(
	name: str,
	radius: float,
	depth: float,
	center: tuple[float, float, float],
	material: bpy.types.Material,
) -> bpy.types.Object:
	return _cyl_z(name, radius, depth, _ue(center), material)


def _join(name: str, meshes: list[bpy.types.Object] | None = None) -> bpy.types.Object:
	if meshes is None:
		meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
	bpy.ops.object.select_all(action="DESELECT")
	for obj in meshes:
		obj.select_set(True)
	bpy.context.view_layer.objects.active = meshes[0]
	bpy.ops.object.join()
	joined = bpy.context.active_object
	joined.name = name
	bpy.context.scene.cursor.location = (0.0, 0.0, 0.0)
	bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
	joined.location = (0.0, 0.0, 0.0)
	joined.rotation_euler = (0.0, 0.0, 0.0)
	return joined


def _print_bounds(obj: bpy.types.Object, label: str) -> None:
	xs = [vertex.co.x for vertex in obj.data.vertices]
	ys = [vertex.co.y for vertex in obj.data.vertices]
	zs = [vertex.co.z for vertex in obj.data.vertices]
	print(
		f"[{label}] UE",
		f"X {min(xs):.1f}..{max(xs):.1f}",
		f"Y {-max(ys):.1f}..{-min(ys):.1f}",
		f"Z {min(zs):.1f}..{max(zs):.1f}",
	)


def _export(obj: bpy.types.Object, filename: str) -> Path:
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
	print(f"[{obj.name}] exported", path)
	return path


def _build_body(paint, metal, interior, shelf) -> None:
	# Задняя стенка на всю ширину и высоту.
	_ue_box("Back", (WALL, HALF_W * 2.0, HEIGHT), (-HALF_D + WALL * 0.5, 0.0, HEIGHT * 0.5), 0.35, paint)
	# Боковины от внутренней грани задней стенки до переда. Не заходят в заднюю стенку.
	side_depth = HALF_D * 2.0 - WALL
	side_center_x = -HALF_D + WALL + side_depth * 0.5
	_ue_box("SideL", (side_depth, WALL, HEIGHT), (side_center_x, -HALF_W + WALL * 0.5, HEIGHT * 0.5), 0.35, paint)
	_ue_box("SideR", (side_depth, WALL, HEIGHT), (side_center_x, HALF_W - WALL * 0.5, HEIGHT * 0.5), 0.35, paint)

	inner_w = HALF_W * 2.0 - WALL * 2.0
	inner_d = side_depth
	# Крыша и цоколь между боковинами.
	_ue_box("Top", (inner_d, inner_w, WALL), (side_center_x, 0.0, HEIGHT - WALL * 0.5), 0.3, paint)
	_ue_box("Plinth", (inner_d, inner_w, PLINTH), (side_center_x, 0.0, PLINTH * 0.5), 0.25, paint)
	_ue_box("InnerFloor", (inner_d - 6.0, inner_w - 2.0, 1.2), (side_center_x + 1.0, 0.0, PLINTH + 0.7), 0.1, interior)
	liner_h = HEIGHT - PLINTH - WALL - 8.0
	liner_z = PLINTH + 4.0 + liner_h * 0.5
	liner_x = side_center_x + 1.5
	_ue_box("LinerL", (inner_d - 8.0, 1.2, liner_h), (liner_x, -HALF_W + WALL + 0.7, liner_z), 0.1, interior)
	_ue_box("LinerR", (inner_d - 8.0, 1.2, liner_h), (liner_x, HALF_W - WALL - 0.7, liner_z), 0.1, interior)

	# Светлая задняя панель: полость читается даже при плоском свете.
	_ue_box(
		"InnerBack",
		(1.4, inner_w - 1.6, HEIGHT - PLINTH - WALL - 4.0),
		(-HALF_D + WALL + 1.1, 0.0, PLINTH + (HEIGHT - PLINTH - WALL) * 0.5),
		0.15,
		interior,
	)

	# Две полки, не доходят до проёма, чтобы был виден передний торец.
	shelf_depth = 32.0
	shelf_x = -HALF_D + WALL + 1.8 + shelf_depth * 0.5
	for index, height in enumerate((68.0, 124.0)):
		_ue_box(
			f"Shelf{index}",
			(shelf_depth, inner_w - 1.2, 2.2),
			(shelf_x, 0.0, height),
			0.2,
			shelf,
		)
		_ue_box(
			f"ShelfLip{index}",
			(1.3, inner_w - 1.2, 1.1),
			(shelf_x + shelf_depth * 0.5 - 0.4, 0.0, height + 1.5),
			0.12,
			metal,
		)

	# Рама проёма чуть выступает вперёд. Петля сидит на правом косяке.
	frame_x = HALF_D + 0.8
	_ue_box("StileL", (4.0, 5.0, HEIGHT - 6.0), (frame_x, -HALF_W + 2.6, HEIGHT * 0.5), 0.28, metal)
	_ue_box("StileR", (4.0, 5.0, HEIGHT - 6.0), (frame_x, HALF_W - 2.6, HEIGHT * 0.5), 0.28, metal)
	_ue_box("RailTop", (4.0, HALF_W * 2.0, 5.0), (frame_x, 0.0, HEIGHT - 2.6), 0.28, metal)
	_ue_box("RailBottom", (4.0, HALF_W * 2.0, 6.0), (frame_x, 0.0, 8.0), 0.22, metal)

	for index, height in enumerate((30.0, 94.0, 158.0)):
		_ue_cyl_z(f"HingeBarrel{index}", 1.75, 16.0, (HINGE_X, HINGE_Y, height), metal)


def _build_door(paint, metal) -> None:
	# Координаты относительно петли. Закрытая створка перекрывает проём и уходит в −Y.
	slab_w = 72.0
	slab_h = 174.0
	slab_center = (2.4, -slab_w * 0.5 + 0.4, 96.0)
	_ue_box("DoorSlab", (2.2, slab_w, slab_h), slab_center, 0.22, paint)

	# Накладная рамка на наружной грани, как кант у кресла.
	outer_x = slab_center[0] + 1.35
	_ue_box("DoorTrimT", (0.7, slab_w, 5.2), (outer_x, slab_center[1], slab_center[2] + slab_h * 0.5 - 2.6), 0.16, metal)
	_ue_box("DoorTrimB", (0.7, slab_w, 5.2), (outer_x, slab_center[1], slab_center[2] - slab_h * 0.5 + 2.6), 0.16, metal)
	_ue_box("DoorTrimH", (0.7, 5.0, slab_h - 10.0), (outer_x, -2.2, slab_center[2]), 0.16, metal)
	_ue_box("DoorTrimF", (0.7, 5.0, slab_h - 10.0), (outer_x, -slab_w + 2.8, slab_center[2]), 0.16, metal)
	_ue_box("DoorSeam", (0.45, 1.6, slab_h - 28.0), (outer_x - 0.05, slab_center[1], slab_center[2] - 4.0), 0.1, metal)

	# Щели вентиляции в верхней трети, темнее полотна.
	recess = _mat("M_LockerRecess", (0.035, 0.037, 0.04), 0.7, 0.05)
	for index, offset in enumerate((46.0, 52.5)):
		_ue_box(
			f"Vent{index}",
			(0.4, 28.0, 1.6),
			(outer_x + 0.15, slab_center[1] - 6.0, slab_center[2] + offset),
			0.08,
			recess,
		)

	# Ручка у свободного края, стойки торчат наружу (+X).
	handle_y = -slab_w + 8.0
	_ue_box("HandlePostA", (1.8, 1.2, 1.2), (4.9, handle_y, 78.0), 0.15, metal)
	_ue_box("HandlePostB", (1.8, 1.2, 1.2), (4.9, handle_y, 114.0), 0.15, metal)
	_ue_box("HandleBar", (1.35, 1.35, 40.0), (5.55, handle_y, 96.0), 0.18, metal)

	for index, height in enumerate((48.0, 74.0, 114.0, 140.0)):
		_ue_cyl_z(f"HingeKnuckle{index}", 1.5, 12.0, (0.0, 0.0, height), metal)


def _render(
	door: bpy.types.Object,
	yaw_deg: float,
	filename: str,
	camera_location: tuple[float, float, float],
) -> None:
	door.location = _ue((HINGE_X, HINGE_Y, 0.0))
	door.rotation_euler = (0.0, 0.0, math.radians(-yaw_deg))
	for obj in list(bpy.data.objects):
		if obj.type in {"CAMERA", "LIGHT"} or obj.name.startswith("Look"):
			bpy.data.objects.remove(obj, do_unlink=True)
	scene = bpy.context.scene
	try:
		scene.render.engine = "BLENDER_EEVEE_NEXT"
	except TypeError:
		try:
			scene.render.engine = "BLENDER_EEVEE"
		except TypeError:
			pass
	scene.render.resolution_x = 1280
	scene.render.resolution_y = 720
	scene.render.film_transparent = False

	world = scene.world or bpy.data.worlds.new("World")
	scene.world = world
	world.use_nodes = True
	bg = next((node for node in world.node_tree.nodes if node.type == "BACKGROUND"), None)
	if bg:
		bg.inputs["Color"].default_value = (0.045, 0.05, 0.055, 1.0)
		bg.inputs["Strength"].default_value = 0.55

	for obj in list(bpy.data.objects):
		if obj.type == "LIGHT":
			bpy.data.objects.remove(obj, do_unlink=True)
	bpy.ops.object.light_add(type="SUN", location=(80.0, -40.0, 220.0))
	sun = bpy.context.active_object
	sun.data.energy = 3.4
	sun.rotation_euler = (math.radians(48.0), math.radians(8.0), math.radians(24.0))
	bpy.ops.object.light_add(type="AREA", location=(40.0, 80.0, 140.0))
	fill = bpy.context.active_object
	fill.data.energy = 250.0
	fill.data.size = 80.0

	bpy.ops.object.camera_add(location=camera_location)
	camera = bpy.context.active_object
	target = (10.0, 0.0, 94.0)
	constraint = camera.constraints.new("TRACK_TO")
	empty = bpy.data.objects.new("Look", None)
	scene.collection.objects.link(empty)
	empty.location = target
	constraint.target = empty
	constraint.track_axis = "TRACK_NEGATIVE_Z"
	constraint.up_axis = "UP_Y"
	camera.data.lens = 42.0
	scene.camera = camera

	PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
	scene.render.filepath = str(PREVIEW_DIR / filename)
	bpy.ops.render.render(write_still=True)
	print("[Locker] preview", scene.render.filepath)
	door.rotation_euler = (0.0, 0.0, 0.0)


def main() -> None:
	_clear_meshes()
	_ensure_units()
	# Те же значения, что у кресла: тёмная краска и шлифованный металл.
	paint = _mat("M_LockerPaint", (0.10, 0.105, 0.11), 0.55, 0.18)
	metal = _mat("M_LockerMetal", (0.62, 0.61, 0.57), 0.38, 0.72)
	interior = _mat("M_LockerInterior", (0.46, 0.47, 0.48), 0.58, 0.08)
	shelf = _mat("M_LockerShelf", (0.26, 0.265, 0.27), 0.45, 0.32)

	before = set(bpy.data.objects)
	_build_body(paint, metal, interior, shelf)
	body = _join("SM_StorageLocker", [obj for obj in bpy.data.objects if obj not in before and obj.type == "MESH"])

	before = set(bpy.data.objects)
	_build_door(paint, metal)
	door = _join("SM_StorageLocker_Door", [obj for obj in bpy.data.objects if obj not in before and obj.type == "MESH"])
	_print_bounds(body, "Body")
	_print_bounds(door, "Door")
	print(f"[Body] hinge UE ({HINGE_X:.1f}, {HINGE_Y:.1f}, 0)")

	_render(door, 0.0, "locker_closed.png", (170.0, 0.0, 100.0))
	_render(door, 105.0, "locker_open.png", (160.0, -55.0, 115.0))

	door.location = (0.0, 0.0, 0.0)
	door.rotation_euler = (0.0, 0.0, 0.0)
	_export(body, "SM_StorageLocker.fbx")
	_export(door, "SM_StorageLocker_Door.fbx")


if __name__ == "__main__":
	main()
