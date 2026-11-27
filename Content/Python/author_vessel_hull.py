# Author the continuous-hull training ship and point TrainingVessel at it.
# Output Log: py "H:/Projects/SpaceshipCrew/Content/Python/author_vessel_hull.py"

import json
import math
import os
import unreal

MESH_DIR = "/Game/Meshes/Vessel"
TEX_DIR = "/Game/Meshes/Vessel/Textures"
MAT_DIR = "/Game/Meshes/Vessel/Materials"
MODULE_DIR = "/Game/Data/ShipModules"
FBX_DIR = unreal.Paths.project_content_dir() + "Meshes/Vessel/"
TEX_SRC = os.path.join(FBX_DIR, "Textures", "Source")
SHIP_JSON = unreal.Paths.project_content_dir() + "Data/Ships/TrainingVessel.json"

PANEL_XY = 800.0
PANEL_Z = 400.0


def log(msg):
	unreal.log("[Vessel] " + msg)


def make_tr(location, yaw_deg=0.0):
	tr = unreal.Transform()
	tr.translation = unreal.Vector(float(location[0]), float(location[1]), float(location[2]))
	yaw = math.radians(float(yaw_deg))
	tr.rotation = unreal.Quat(0.0, 0.0, math.sin(yaw * 0.5), math.cos(yaw * 0.5))
	tr.scale3d = unreal.Vector(1.0, 1.0, 1.0)
	return tr


def make_part(mesh, location, yaw_deg=0.0, socket=None, opening=None, door=None):
	part = unreal.ShipModuleVisualPart()
	if mesh:
		part.set_editor_property("mesh", mesh)
	part.set_editor_property("relative_transform", make_tr(location, yaw_deg))
	if socket:
		part.set_editor_property("wall_socket_name", unreal.Name(socket))
		part.set_editor_property("opening_kind", unreal.ShipModuleWallOpeningKind.SLIDING_DOOR)
		if opening:
			part.set_editor_property("opening_mesh", opening)
		if door:
			part.set_editor_property("opening_actor_class", door)
		part.set_editor_property("airtight_when_closed", True)
		part.set_editor_property("affects_oxygen_volume", True)
	return part


def import_fbx(name, scale, asset_name=None):
	# OBJ, not FBX: the editor's FBX reader drops these generated meshes.
	# Coordinates are already Unreal centimetres.
	# asset_name can differ from the file so solid walls contain "Shell" and
	# ceilings contain "Ceiling": the preview only collides those tokens.
	asset_name = asset_name or name
	obj = FBX_DIR + name + ".obj"
	task = unreal.AssetImportTask()
	task.set_editor_property("filename", obj)
	task.set_editor_property("destination_path", MESH_DIR)
	task.set_editor_property("destination_name", asset_name)
	task.set_editor_property("replace_existing", True)
	task.set_editor_property("automated", True)
	task.set_editor_property("save", True)
	unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
	mesh = unreal.EditorAssetLibrary.load_asset("%s/%s" % (MESH_DIR, asset_name))
	if mesh:
		e = mesh.get_bounds().box_extent * 2.0
		log("%s size=(%.1f,%.1f,%.1f) scale=%s" % (name, e.x, e.y, e.z, scale))
	else:
		log("IMPORT FAILED " + name)
	return mesh


def import_texture(name):
	png = os.path.join(TEX_SRC, name + ".png")
	if not unreal.EditorAssetLibrary.does_directory_exist(TEX_DIR):
		unreal.EditorAssetLibrary.make_directory(TEX_DIR)
	task = unreal.AssetImportTask()
	task.set_editor_property("filename", png)
	task.set_editor_property("destination_path", TEX_DIR)
	task.set_editor_property("destination_name", name)
	task.set_editor_property("replace_existing", True)
	task.set_editor_property("automated", True)
	task.set_editor_property("save", True)
	factory = unreal.TextureFactory()
	try:
		factory.set_editor_property("create_material", False)
	except Exception:
		pass
	task.set_editor_property("factory", factory)
	unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
	tex = unreal.EditorAssetLibrary.load_asset("%s/%s" % (TEX_DIR, name))
	if tex:
		tex.set_editor_property("srgb", True)
		tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
	return tex


def make_material(name, texture=None, color=None):
	if not unreal.EditorAssetLibrary.does_directory_exist(MAT_DIR):
		unreal.EditorAssetLibrary.make_directory(MAT_DIR)
	path = "%s/%s" % (MAT_DIR, name)
	mat = unreal.EditorAssetLibrary.load_asset(path)
	if not mat:
		mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
			name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew()
		)
	lib = unreal.MaterialEditingLibrary
	lib.delete_all_material_expressions(mat)
	if texture:
		sample = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -300, 0)
		sample.set_editor_property("texture", texture)
		lib.connect_material_property(sample, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
	else:
		node = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -300, 0)
		node.set_editor_property("constant", unreal.LinearColor(color[0], color[1], color[2], 1.0))
		lib.connect_material_property(node, "", unreal.MaterialProperty.MP_BASE_COLOR)
	mat.set_editor_property("used_with_instanced_static_meshes", True)
	lib.recompile_material(mat)
	unreal.EditorAssetLibrary.save_loaded_asset(mat)
	return mat


def box_collision(mesh):
	unreal.EditorStaticMeshLibrary.remove_collisions(mesh)
	unreal.EditorStaticMeshLibrary.add_simple_collisions(mesh, unreal.ScriptingCollisionShapeType.BOX)
	body = mesh.get_editor_property("body_setup")
	if body:
		body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
	unreal.EditorAssetLibrary.save_loaded_asset(mesh)


def complex_collision(mesh):
	unreal.EditorStaticMeshLibrary.remove_collisions(mesh)
	body = mesh.get_editor_property("body_setup")
	if body:
		body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
	unreal.EditorAssetLibrary.save_loaded_asset(mesh)


def paint(mesh, hull, interior):
	if not mesh:
		return
	mesh.set_material(0, hull)
	try:
		mesh.set_material(1, interior)
	except Exception:
		pass
	unreal.EditorAssetLibrary.save_loaded_asset(mesh)


def variant(base, suffix, hull, interior, framed=False):
	src = "%s/%s" % (MESH_DIR, base)
	dst_name = "%s_%s" % (base, suffix)
	dst = "%s/%s" % (MESH_DIR, dst_name)
	if unreal.EditorAssetLibrary.does_asset_exist(dst):
		unreal.EditorAssetLibrary.delete_asset(dst)
	dup = unreal.EditorAssetLibrary.duplicate_asset(src, dst)
	paint(dup, hull, interior)
	if framed:
		complex_collision(dup)
	else:
		box_collision(dup)
	return dup


def make_contacts(cell):
	cx, cy, cz = cell
	half = unreal.Vector(cx * PANEL_XY * 0.5, cy * PANEL_XY * 0.5, cz * PANEL_Z * 0.5)
	points = []

	def add(face, ix, iy, iz, horizontal):
		gx = -half.x + (ix + 0.5) * PANEL_XY
		gy = -half.y + (iy + 0.5) * PANEL_XY
		gz = -half.z + (iz + 0.5) * PANEL_Z
		if face == "Back":
			loc = unreal.Vector(-half.x, gy, gz)
		elif face == "Front":
			loc = unreal.Vector(half.x, gy, gz)
		elif face == "Left":
			loc = unreal.Vector(gx, -half.y, gz)
		elif face == "Right":
			loc = unreal.Vector(gx, half.y, gz)
		elif face == "Bottom":
			loc = unreal.Vector(gx, gy, -half.z)
		else:
			loc = unreal.Vector(gx, gy, half.z)
		cp = unreal.ShipModuleContactPoint()
		cp.set_editor_property("socket_name", unreal.Name("%s_X%d_Y%d_Z%d" % (face, ix, iy, iz)))
		cp.set_editor_property("relative_location", loc)
		cp.set_editor_property(
			"socket_type",
			unreal.ShipModuleSocketType.HORIZONTAL if horizontal else unreal.ShipModuleSocketType.VERTICAL,
		)
		points.append(cp)

	for iy in range(cy):
		for iz in range(cz):
			add("Back", 0, iy, iz, True)
			add("Front", cx - 1, iy, iz, True)
	for ix in range(cx):
		for iz in range(cz):
			add("Left", ix, 0, iz, True)
			add("Right", ix, cy - 1, iz, True)
	for ix in range(cx):
		for iy in range(cy):
			add("Bottom", ix, iy, 0, False)
			add("Top", ix, iy, cz - 1, False)
	return points


def create_definition(module_id):
	full = "%s/%s" % (MODULE_DIR, module_id)
	asset = unreal.EditorAssetLibrary.load_asset(full)
	if asset:
		return asset
	return unreal.AssetToolsHelpers.get_asset_tools().create_asset(
		module_id, MODULE_DIR, unreal.ShipModuleDefinition, unreal.ShipModuleDefinitionFactory()
	)


def create_override(module_id):
	name = module_id + "_VisualOverride"
	full = "%s/%s" % (MODULE_DIR, name)
	asset = unreal.EditorAssetLibrary.load_asset(full)
	if asset:
		return asset
	return unreal.AssetToolsHelpers.get_asset_tools().create_asset(
		name, MODULE_DIR, unreal.ShipModuleVisualOverride, unreal.ShipModuleVisualOverrideFactory()
	)


def place_engineering_panels():
	"""Oxygen and power screens on the room-facing face of the engineering console."""
	oxygen = unreal.load_class(None, "/Script/SpaceshipCrew.OxygenReadoutPanel")
	power = unreal.load_class(None, "/Script/SpaceshipCrew.ElectricityPanel")
	override = unreal.EditorAssetLibrary.load_asset(
		"/Game/Data/ShipModules/Engineering_Vessel_01_VisualOverride"
	)
	if not oxygen or not power or not override:
		log("engineering panels missing: oxygen=%s power=%s override=%s" % (bool(oxygen), bool(power), bool(override)))
		return
	# Console center (160, -320) sits against the left wall. Face toward the room at Y=-260.
	# Screen looks along local -Y; yaw 180 turns that toward +Y, into the room.
	# Oxygen on the left, electricity on the right.
	yaw = math.radians(180.0)
	placements = []
	for cls, loc in ((oxygen, (110.0, -252.0, -40.0)), (power, (210.0, -252.0, -40.0))):
		placement = unreal.ShipModuleEquipmentPlacement()
		placement.set_editor_property("equipment_class", cls)
		tr = unreal.Transform()
		tr.translation = unreal.Vector(loc[0], loc[1], loc[2])
		tr.rotation = unreal.Quat(0.0, 0.0, math.sin(yaw * 0.5), math.cos(yaw * 0.5))
		tr.scale3d = unreal.Vector(1.0, 1.0, 1.0)
		placement.set_editor_property("relative_transform", tr)
		placements.append(placement)
	override.set_editor_property("equipment_placements", placements)
	unreal.EditorAssetLibrary.save_loaded_asset(override)
	log("engineering panels: oxygen and electricity on the console face")


def author(module_id, display, module_type, cell, parts, interior=True, forced=None, oxygen_capacity=0.0):
	definition = create_definition(module_id)
	override = create_override(module_id)
	override.set_editor_property("visual_parts", parts)
	definition.set_editor_property("module_id", unreal.Name(module_id))
	definition.set_editor_property("display_name", unreal.Text(display))
	definition.set_editor_property("module_type", module_type)
	definition.set_editor_property("cell_size", unreal.IntVector(cell[0], cell[1], cell[2]))
	definition.set_editor_property("has_interior", interior)
	definition.set_editor_property("oxygen_capacity", float(oxygen_capacity))
	definition.set_editor_property("mass", float(120 * cell[0] * cell[1]))
	definition.set_editor_property("credit_cost", int(100 * cell[0] * cell[1]))
	definition.set_editor_property("visual_override", override)
	definition.set_editor_property("contact_points", make_contacts(cell))
	if forced is not None:
		definition.set_editor_property("forced_opening_side", forced)
	for i, part in enumerate(parts):
		t = part.get_editor_property("relative_transform").translation
		sock = part.get_editor_property("wall_socket_name")
		log("%s[%d] loc=(%.0f,%.0f,%.0f) sock=%s" % (module_id, i, t.x, t.y, t.z, sock))
	unreal.EditorAssetLibrary.save_loaded_asset(definition)
	unreal.EditorAssetLibrary.save_loaded_asset(override)
	return True


def room_parts(kit, doors, props, door_class, wide=False):
	"""doors: list of (socket, translation, yaw, framed). props: list of (mesh, loc)."""
	floor = kit["floor2"] if wide else kit["floor"]
	ceil = kit["ceil2"] if wide else kit["ceil"]
	parts = [
		make_part(floor, (0.0, 0.0, -192.0)),
		make_part(ceil, (0.0, 0.0, 191.0)),
	]
	for socket, loc, yaw, framed in doors:
		mesh = kit["frame"] if framed else kit["wall"]
		opening = kit["frame"] if framed else None
		# LR frames are the left-authored mesh. FB frames are the back-authored mesh.
		# The caller passes the right mesh via framed being the mesh key instead.
		if isinstance(framed, str):
			mesh = kit[framed]
			opening = kit[framed] if socket else None
			if not socket:
				opening = None
		parts.append(make_part(mesh, loc, yaw, socket, opening if socket else None, door_class if socket else None))
	for mesh, loc in props:
		parts.append(make_part(mesh, loc))
	return parts


def main():
	log("=== author_vessel_hull start ===")
	if not unreal.EditorAssetLibrary.does_directory_exist(MESH_DIR):
		unreal.EditorAssetLibrary.make_directory(MESH_DIR)

	# Scale check on a wall that must be ~800 cm long.
	scale = 1.0
	probe = import_fbx("SM_V_WallLR", 1.0, "SM_V_Shell_LR")
	if probe:
		extent = probe.get_bounds().box_extent * 2.0
		longest = max(extent.x, extent.y, extent.z)
		if longest < 80.0:
			scale = 100.0
		elif longest > 8000.0:
			scale = 0.01
	if scale != 1.0:
		log("rescaling imports to %s" % scale)

	# Asset names carry the tokens the preview uses to turn collision on.
	renames = {
		"SM_V_Ceil": "SM_V_Ceiling",
		"SM_V_WallLR": "SM_V_Shell_LR",
		"SM_V_WallRight": "SM_V_Shell_Right",
		"SM_V_WallFB": "SM_V_Shell_FB",
		"SM_V_WallFront": "SM_V_Shell_Front",
		"SM_V_Pod": "SM_V_Shell_Pod",
		"SM_V_PodBand": "SM_V_Shell_PodBand",
		"SM_V_CargoCrate": "SM_V_Shell_Crate",
		"SM_V_EngConsole": "SM_V_Shell_Console",
	}
	files = [
		"SM_V_Floor", "SM_V_Ceil",
		"SM_V_WallLR", "SM_V_WallRight", "SM_V_FrameLR",
		"SM_V_WallFB", "SM_V_WallFront", "SM_V_FrameFB",
		"SM_Reactor_Machine_TV2",
		"SM_V_CargoCrate", "SM_V_EngConsole",
		"SM_V_Pod", "SM_V_PodBand",
	]
	bases = {}
	for name in files:
		asset_name = renames.get(name, name)
		bases[asset_name] = import_fbx(name, scale, asset_name)

	textures = {}
	for name in (
		"T_Hull", "T_Corridor", "T_Cargo", "T_Airlock",
		"T_Engineering", "T_ReactorShield",
	):
		textures[name] = import_texture(name)

	hull = make_material("M_Hull", textures["T_Hull"])
	interiors = {
		"Reactor": make_material("M_ReactorShield", textures["T_ReactorShield"]),
		"Engineering": make_material("M_Engineering", textures["T_Engineering"]),
		"Corridor": make_material("M_Corridor", textures["T_Corridor"]),
		"Cargo": make_material("M_Cargo", textures["T_Cargo"]),
		"Airlock": make_material("M_Airlock", textures["T_Airlock"]),
	}
	paint(bases["SM_Reactor_Machine_TV2"], interiors["Reactor"], interiors["Reactor"])
	box_collision(bases["SM_Reactor_Machine_TV2"])

	def kit_for(suffix, interior):
		return {
			"floor": variant("SM_V_Floor", suffix, hull, interior, False),
			"ceil": variant("SM_V_Ceiling", suffix, hull, interior, False),
			"wallLR": variant("SM_V_Shell_LR", suffix, hull, interior, False),
			"wallRight": variant("SM_V_Shell_Right", suffix, hull, interior, False),
			"frameLR": variant("SM_V_FrameLR", suffix, hull, interior, True),
			"wallFB": variant("SM_V_Shell_FB", suffix, hull, interior, False),
			"wallFront": variant("SM_V_Shell_Front", suffix, hull, interior, False),
			"frameFB": variant("SM_V_FrameFB", suffix, hull, interior, True),
		}

	kits = {key: kit_for(key, mat) for key, mat in interiors.items()}
	door = unreal.EditorAssetLibrary.load_blueprint_class("/Game/Blueprints/Doors/BP_SlidingDoor")
	if not door:
		log("BP_SlidingDoor missing")

	def wall(kit, kind, loc, yaw, socket=None):
		mesh = kit[kind]
		opening = mesh if socket and kind.startswith("frame") else None
		return make_part(mesh, loc, yaw, socket, opening, door if socket else None)

	def box_room(key, door_faces, prop=None):
		k = kits[key]
		parts = [
			make_part(k["floor"], (0.0, 0.0, -192.0)),
			make_part(k["ceil"], (0.0, 0.0, 191.0)),
		]
		# door_faces: set of left/right/front/back that are passages.
		spec = {
			"left": ("frameLR", "wallLR", (0.0, -390.0, 0.0), 0.0, "Left_X0_Y0_Z0"),
			"right": ("frameLR", "wallRight", (0.0, 390.0, 0.0), 180.0, "Right_X0_Y0_Z0"),
			"back": ("frameFB", "wallFB", (-391.0, 0.0, 0.0), 0.0, "Back_X0_Y0_Z0"),
			"front": ("frameFB", "wallFront", (391.0, 0.0, 0.0), 180.0, "Front_X0_Y0_Z0"),
		}
		for face, (frame_k, wall_k, loc, yaw, socket) in spec.items():
			if face in door_faces:
				parts.append(wall(k, frame_k, loc, yaw, socket))
			else:
				parts.append(wall(k, wall_k, loc, yaw, None))
		if prop:
			parts.append(prop)
		return parts

	types = unreal.ShipModuleType
	# Every new room is 1×1. Doors match the bridge passage, 240×260, centered.
	# The reactor itself is the previous hall, Reactor_Training_01: real machine
	# and the mode panel on that machine's screen. It is placed, not rebuilt.
	# Junction: aft to cargo, forward to the bow, port to engineering, starboard to the reactor.
	author("Corridor_Vessel_01", "Коридор", types.CORRIDOR, (1, 1, 1), box_room(
		"Corridor", {"left", "right", "front", "back"},
	))
	author("BowCorridor_Vessel_01", "Носовой коридор", types.CORRIDOR, (1, 1, 1), box_room(
		"Corridor", {"front", "back"},
	))
	author("CargoHold_Vessel_01", "Грузовой", types.CARGO_HOLD, (1, 1, 1), box_room(
		"Cargo", {"front", "back"},
		# Starboard corner, clear of the port breach and the fore/aft doors.
		make_part(bases["SM_V_Shell_Crate"], (-200.0, 240.0, -112.0)),
	))
	paint(bases["SM_V_Shell_Crate"], interiors["Cargo"], interiors["Cargo"])
	box_collision(bases["SM_V_Shell_Crate"])
	# Hatch is the stern face. Forward door leads into cargo, then the spine.
	author("Airlock_Vessel_01", "Шлюз", types.AIRLOCK, (1, 1, 1), box_room(
		"Airlock", {"front", "back"},
	), forced=unreal.ShipModuleOpeningSide.BACK)
	paint(bases["SM_V_Shell_Console"], interiors["Engineering"], interiors["Engineering"])
	box_collision(bases["SM_V_Shell_Console"])
	# The reactor machine is complex-only. Instanced walls use the simple box.
	reactor_machine = unreal.EditorAssetLibrary.load_asset("/Game/Meshes/Reactor/SM_Reactor_Machine")
	if reactor_machine:
		box_collision(reactor_machine)
		log("reactor machine simple collision")
	else:
		log("SM_Reactor_Machine missing, box collision skipped")
	author("Engineering_Vessel_01", "Инженерный отсек", types.CORRIDOR, (1, 1, 1), box_room(
		"Engineering", {"right"},
		make_part(bases["SM_V_Shell_Console"], (160.0, -320.0, -88.0)),
	))
	place_engineering_panels()

	band_colors = {
		"Fuel": (0.72, 0.45, 0.12),
		"Engine": (0.35, 0.22, 0.16),
		"Oxygen": (0.45, 0.75, 0.82),
	}
	pod_types = {
		"Fuel": (types.FUEL_TANK, "Топливо"),
		"Engine": (types.ENGINE, "Двигатель"),
		"Oxygen": (types.OXYGEN_TANK, "Бак кислорода"),
	}
	for key, (module_type, title) in pod_types.items():
		color = make_material("M_Band_" + key, color=band_colors[key])
		body = variant("SM_V_Shell_Pod", key, hull, hull, False)
		band = variant("SM_V_Shell_PodBand", key, color, color, False)
		author(
			key + "_Vessel_01",
			title,
			module_type,
			(1, 1, 1),
			[
				make_part(body, (0.0, 0.0, -10.0)),
				make_part(band, (0.0, 0.0, 2.0)),
			],
			interior=False,
			oxygen_capacity=3600.0 if key == "Oxygen" else 0.0,
		)

	ship = {
		"SchemaVersion": 2,
		"ShipId": "TrainingVessel",
		"DisplayName": "Учебный корабль",
		"CachedCreditCost": 0,
		"ModuleLayout": {
			"ModuleIds": [
				"Airlock_Vessel_01", "CargoHold_Vessel_01", "Corridor_Vessel_01",
				"BowCorridor_Vessel_01", "Bridge_Training_01",
				"Engineering_Vessel_01", "Reactor_Training_01",
				"Engine_Vessel_01", "Fuel_Vessel_01", "Oxygen_Vessel_01",
			],
			"PlacedModules": [
				{"InstanceId": "TV_Airlock", "ModuleId": "Airlock_Vessel_01", "GridPos": {"X": 0, "Y": 0, "Z": 0}, "YawStep": 0},
				{"InstanceId": "TV_Cargo", "ModuleId": "CargoHold_Vessel_01", "GridPos": {"X": 1, "Y": 0, "Z": 0}, "YawStep": 0},
				{"InstanceId": "TV_Hall", "ModuleId": "Corridor_Vessel_01", "GridPos": {"X": 2, "Y": 0, "Z": 0}, "YawStep": 0},
				{"InstanceId": "TV_Bow", "ModuleId": "BowCorridor_Vessel_01", "GridPos": {"X": 3, "Y": 0, "Z": 0}, "YawStep": 0},
				{"InstanceId": "TV_Bridge", "ModuleId": "Bridge_Training_01", "GridPos": {"X": 4, "Y": 0, "Z": 0}, "YawStep": 0},
				{"InstanceId": "TV_Engineering", "ModuleId": "Engineering_Vessel_01", "GridPos": {"X": 2, "Y": -1, "Z": 0}, "YawStep": 0},
				{"InstanceId": "TV_Reactor", "ModuleId": "Reactor_Training_01", "GridPos": {"X": 2, "Y": 1, "Z": 0}, "YawStep": 2},
				{"InstanceId": "TV_Engine", "ModuleId": "Engine_Vessel_01", "GridPos": {"X": 1, "Y": -1, "Z": 0}, "YawStep": 0},
				{"InstanceId": "TV_Fuel", "ModuleId": "Fuel_Vessel_01", "GridPos": {"X": 1, "Y": 1, "Z": 0}, "YawStep": 0},
				{"InstanceId": "TV_Oxygen", "ModuleId": "Oxygen_Vessel_01", "GridPos": {"X": 3, "Y": -1, "Z": 0}, "YawStep": 0},
			],
			"Connections": [
				{"ModuleAInstanceId": "TV_Airlock", "ModuleASocketName": "Front_X0_Y0_Z0", "ModuleBInstanceId": "TV_Cargo", "ModuleBSocketName": "Back_X0_Y0_Z0"},
				{"ModuleAInstanceId": "TV_Cargo", "ModuleASocketName": "Front_X0_Y0_Z0", "ModuleBInstanceId": "TV_Hall", "ModuleBSocketName": "Back_X0_Y0_Z0"},
				{"ModuleAInstanceId": "TV_Hall", "ModuleASocketName": "Front_X0_Y0_Z0", "ModuleBInstanceId": "TV_Bow", "ModuleBSocketName": "Back_X0_Y0_Z0"},
				{"ModuleAInstanceId": "TV_Bow", "ModuleASocketName": "Front_X0_Y0_Z0", "ModuleBInstanceId": "TV_Bridge", "ModuleBSocketName": "Back_X0_Y0_Z0"},
				{"ModuleAInstanceId": "TV_Hall", "ModuleASocketName": "Left_X0_Y0_Z0", "ModuleBInstanceId": "TV_Engineering", "ModuleBSocketName": "Right_X0_Y0_Z0"},
				{"ModuleAInstanceId": "TV_Hall", "ModuleASocketName": "Right_X0_Y0_Z0", "ModuleBInstanceId": "TV_Reactor", "ModuleBSocketName": "Right_X0_Y0_Z0"},
				{"ModuleAInstanceId": "TV_Fuel", "ModuleASocketName": "Front_X0_Y0_Z0", "ModuleBInstanceId": "TV_Reactor", "ModuleBSocketName": "Front_X0_Y0_Z0"},
				{"ModuleAInstanceId": "TV_Engine", "ModuleASocketName": "Front_X0_Y0_Z0", "ModuleBInstanceId": "TV_Engineering", "ModuleBSocketName": "Back_X0_Y0_Z0"},
				{"ModuleAInstanceId": "TV_Oxygen", "ModuleASocketName": "Right_X0_Y0_Z0", "ModuleBInstanceId": "TV_Bow", "ModuleBSocketName": "Left_X0_Y0_Z0"},
			],
		},
		"InteriorPlacements": [],
	}
	os.makedirs(os.path.dirname(SHIP_JSON), exist_ok=True)
	with open(SHIP_JSON, "w", encoding="utf-8") as handle:
		json.dump(ship, handle, ensure_ascii=False, indent="\t")
		handle.write("\n")
	log("wrote " + SHIP_JSON)
	log("=== author_vessel_hull done ===")


if __name__ == "__main__":
	main()
