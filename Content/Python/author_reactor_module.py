# Import the reactor compartment and machine, author Reactor_Training_01,
# and dock it on the left of TV_Engineering in TrainingVessel.json.
# The corridor's right wall keeps the training hull breach.
# Editor must be closed:
#   UnrealEditor-Cmd -ExecutePythonScript=.../author_reactor_module.py

from __future__ import annotations

import json
import math
import os
import sys

import unreal

sys.path.insert(0, unreal.Paths.project_content_dir() + "Python")
from ship_builder_grid import FACE_OFFSET, FLOOR_REL_Z, PANEL_XY, PANEL_Z, WALL_OFFSET, CEILING_REL_Z

MESH_DIR = "/Game/Meshes/Reactor"
FBX_DIR = os.path.join(unreal.Paths.project_content_dir(), "Meshes", "Reactor")
PLACEMENTS_PATH = os.path.join(FBX_DIR, "part_placements.json")
MODULE_DIR = "/Game/Data/ShipModules"
MODULE_ID = "Reactor_Training_01"
OVERRIDE_NAME = MODULE_ID + "_VisualOverride"
SHIP_JSON = os.path.join(unreal.Paths.project_content_dir(), "Data", "Ships", "TrainingVessel.json")
CORRIDOR_DOOR = "/Game/Meshes/CorridorPanels/SM_Wall_Door_400x300"
TEX_DIR = "/Game/Meshes/Reactor/Textures"
TEX_SRC = os.path.join(FBX_DIR, "Textures", "Source")
SLIDING_DOOR = "/Game/Blueprints/Doors/BP_SlidingDoor"
MAT_DIR = "/Game/Materials/Reactor"

SHELL_MESHES = [
	"SM_Reactor_Floor",
	"SM_Reactor_Ceiling",
	"SM_Reactor_Shell_Left",
	"SM_Reactor_Shell_Front",
	"SM_Reactor_Shell_Back",
	"SM_Reactor_Wall_Right",
]
MACHINE_MESH = "SM_Reactor_Machine"


def load_placements():
	with open(PLACEMENTS_PATH, "r", encoding="utf-8") as handle:
		raw = json.load(handle)
	return {key: tuple(value) for key, value in raw.items()}


def import_mesh(mesh_name, uniform_scale):
	fbx_path = os.path.join(FBX_DIR, mesh_name + ".fbx")
	if not os.path.isfile(fbx_path):
		unreal.log_error("[Reactor] FBX missing: %s" % fbx_path)
		return None
	if not unreal.EditorAssetLibrary.does_directory_exist(MESH_DIR):
		unreal.EditorAssetLibrary.make_directory(MESH_DIR)

	task = unreal.AssetImportTask()
	task.filename = fbx_path
	task.destination_path = MESH_DIR
	task.destination_name = mesh_name
	task.replace_existing = True
	task.automated = True
	task.save = True

	options = unreal.FbxImportUI()
	options.import_mesh = True
	options.import_as_skeletal = False
	options.import_materials = False
	options.import_textures = False
	options.automated_import_should_detect_type = False
	options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
	options.static_mesh_import_data.set_editor_property("combine_meshes", True)
	options.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
	options.static_mesh_import_data.set_editor_property("import_uniform_scale", float(uniform_scale))
	options.static_mesh_import_data.set_editor_property("convert_scene", True)
	task.options = options

	unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
	mesh = unreal.EditorAssetLibrary.load_asset("%s/%s" % (MESH_DIR, mesh_name))
	if not mesh:
		unreal.log_error("[Reactor] import failed: %s" % mesh_name)
		return None
	extent = mesh.get_bounds().box_extent * 2.0
	origin = mesh.get_bounds().origin
	unreal.log(
		"[Reactor] %s size=(%.1f,%.1f,%.1f) origin=(%.1f,%.1f,%.1f)"
		% (mesh_name, extent.x, extent.y, extent.z, origin.x, origin.y, origin.z)
	)
	if abs(origin.x) > 2.0 or abs(origin.y) > 2.0 or abs(origin.z) > 2.0:
		unreal.log_error("[Reactor] %s is not local-centered" % mesh_name)
		return None
	return mesh


def enable_ism(mat):
	if mat:
		mat.set_editor_property("used_with_instanced_static_meshes", True)


def _expr(mat, cls, x, y):
	return unreal.MaterialEditingLibrary.create_material_expression(mat, cls, x, y)


def _const(mat, value, x, y):
	node = _expr(mat, unreal.MaterialExpressionConstant, x, y)
	node.set_editor_property("r", float(value))
	return node


def _open_material(name):
	if not unreal.EditorAssetLibrary.does_directory_exist(MAT_DIR):
		unreal.EditorAssetLibrary.make_directory(MAT_DIR)
	path = "%s/%s" % (MAT_DIR, name)
	mat = unreal.EditorAssetLibrary.load_asset(path)
	if not mat:
		mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
			name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew()
		)
	unreal.MaterialEditingLibrary.delete_all_material_expressions(mat)
	return mat


def _finish(mat, two_sided=False):
	enable_ism(mat)
	try:
		mat.set_editor_property("two_sided", bool(two_sided))
	except Exception:
		pass
	unreal.MaterialEditingLibrary.layout_material_expressions(mat)
	unreal.MaterialEditingLibrary.recompile_material(mat)
	unreal.EditorAssetLibrary.save_loaded_asset(mat)
	return mat


def import_texture(name, kind):
	png = os.path.join(TEX_SRC, name + ".png")
	if not os.path.isfile(png):
		unreal.log_error("[Reactor] texture missing: %s" % png)
		return None
	if not unreal.EditorAssetLibrary.does_directory_exist(TEX_DIR):
		unreal.EditorAssetLibrary.make_directory(TEX_DIR)
	dest = "%s/%s" % (TEX_DIR, name)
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
	tex = unreal.EditorAssetLibrary.load_asset(dest)
	if not tex:
		unreal.log_error("[Reactor] texture import failed: %s" % name)
		return None
	if kind == "Normal":
		tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
		tex.set_editor_property("srgb", False)
	else:
		tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
		tex.set_editor_property("srgb", True)
	tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
	try:
		tex.set_editor_property("never_stream", True)
	except Exception:
		pass
	unreal.EditorAssetLibrary.save_loaded_asset(tex)
	unreal.log("[Reactor] %s %dx%d" % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
	return tex


def _tiled_sample(mat, tex, y, tile, sampler):
	coord = _expr(mat, unreal.MaterialExpressionTextureCoordinate, -720, y)
	mul = _expr(mat, unreal.MaterialExpressionMultiply, -500, y)
	unreal.MaterialEditingLibrary.connect_material_expressions(coord, "", mul, "A")
	unreal.MaterialEditingLibrary.connect_material_expressions(_const(mat, tile, -720, y + 80), "", mul, "B")
	sample = _expr(mat, unreal.MaterialExpressionTextureSample, -280, y)
	sample.set_editor_property("texture", tex)
	sample.set_editor_property("sampler_type", sampler)
	unreal.MaterialEditingLibrary.connect_material_expressions(mul, "", sample, "UVs")
	return sample


def make_metal(name, albedo, normal, metallic, roughness, tile):
	mat = _open_material(name)
	color = _tiled_sample(mat, albedo, -80, tile, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
	unreal.MaterialEditingLibrary.connect_material_property(color, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
	if normal:
		nrm = _tiled_sample(mat, normal, 160, tile, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
		unreal.MaterialEditingLibrary.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
	unreal.MaterialEditingLibrary.connect_material_property(_const(mat, metallic, -40, 300), "", unreal.MaterialProperty.MP_METALLIC)
	unreal.MaterialEditingLibrary.connect_material_property(_const(mat, roughness, -40, 360), "", unreal.MaterialProperty.MP_ROUGHNESS)
	return _finish(mat)


def make_core(name):
	mat = _open_material(name)
	color = _expr(mat, unreal.MaterialExpressionConstant3Vector, -360, 0)
	color.set_editor_property("constant", unreal.LinearColor(0.05, 0.22, 0.26, 1.0))
	unreal.MaterialEditingLibrary.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
	fresnel = _expr(mat, unreal.MaterialExpressionFresnel, -360, 160)
	try:
		fresnel.set_editor_property("exponent", 2.4)
	except Exception:
		pass
	glow = _expr(mat, unreal.MaterialExpressionConstant3Vector, -360, 280)
	glow.set_editor_property("constant", unreal.LinearColor(0.45, 3.2, 3.6, 1.0))
	mul = _expr(mat, unreal.MaterialExpressionMultiply, -120, 220)
	unreal.MaterialEditingLibrary.connect_material_expressions(glow, "", mul, "A")
	unreal.MaterialEditingLibrary.connect_material_expressions(fresnel, "", mul, "B")
	unreal.MaterialEditingLibrary.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	unreal.MaterialEditingLibrary.connect_material_property(_const(mat, 0.35, -40, 360), "", unreal.MaterialProperty.MP_METALLIC)
	unreal.MaterialEditingLibrary.connect_material_property(_const(mat, 0.18, -40, 420), "", unreal.MaterialProperty.MP_ROUGHNESS)
	return _finish(mat)


def make_screen(name, emissive_tex):
	mat = _open_material(name)
	sample = _expr(mat, unreal.MaterialExpressionTextureSample, -320, 0)
	sample.set_editor_property("texture", emissive_tex)
	sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
	unreal.MaterialEditingLibrary.connect_material_property(sample, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
	strength = _const(mat, 2.6, -200, 180)
	mul = _expr(mat, unreal.MaterialExpressionMultiply, -40, 160)
	unreal.MaterialEditingLibrary.connect_material_expressions(sample, "RGB", mul, "A")
	unreal.MaterialEditingLibrary.connect_material_expressions(strength, "", mul, "B")
	unreal.MaterialEditingLibrary.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	unreal.MaterialEditingLibrary.connect_material_property(_const(mat, 0.05, -40, 280), "", unreal.MaterialProperty.MP_METALLIC)
	unreal.MaterialEditingLibrary.connect_material_property(_const(mat, 0.35, -40, 340), "", unreal.MaterialProperty.MP_ROUGHNESS)
	return _finish(mat)


def make_glow(name, glow_tex):
	mat = _open_material(name)
	mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
	mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	sample = _expr(mat, unreal.MaterialExpressionTextureSample, -320, 0)
	sample.set_editor_property("texture", glow_tex)
	sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
	strength = _const(mat, 6.0, -200, 160)
	mul = _expr(mat, unreal.MaterialExpressionMultiply, -40, 140)
	unreal.MaterialEditingLibrary.connect_material_expressions(sample, "RGB", mul, "A")
	unreal.MaterialEditingLibrary.connect_material_expressions(strength, "", mul, "B")
	unreal.MaterialEditingLibrary.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	return _finish(mat, two_sided=True)


def make_light(name, light_tex):
	mat = _open_material(name)
	sample = _expr(mat, unreal.MaterialExpressionTextureSample, -320, 0)
	sample.set_editor_property("texture", light_tex)
	sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
	unreal.MaterialEditingLibrary.connect_material_property(sample, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
	strength = _const(mat, 3.0, -200, 160)
	mul = _expr(mat, unreal.MaterialExpressionMultiply, -40, 140)
	unreal.MaterialEditingLibrary.connect_material_expressions(sample, "RGB", mul, "A")
	unreal.MaterialEditingLibrary.connect_material_expressions(strength, "", mul, "B")
	unreal.MaterialEditingLibrary.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	unreal.MaterialEditingLibrary.connect_material_property(_const(mat, 0.0, -40, 260), "", unreal.MaterialProperty.MP_METALLIC)
	unreal.MaterialEditingLibrary.connect_material_property(_const(mat, 0.4, -40, 320), "", unreal.MaterialProperty.MP_ROUGHNESS)
	return _finish(mat)


def build_materials():
	needed = {
		"T_ReactorHull_D": "Color",
		"T_ReactorHull_N": "Normal",
		"T_ReactorDark_D": "Color",
		"T_ReactorDark_N": "Normal",
		"T_ReactorFloor_D": "Color",
		"T_ReactorFloor_N": "Normal",
		"T_ReactorPanel_E": "Color",
		"T_ReactorGlow_E": "Color",
		"T_ReactorLight_E": "Color",
	}
	tex = {}
	for name, kind in needed.items():
		loaded = import_texture(name, kind)
		if not loaded or loaded.blueprint_get_size_x() < 256:
			unreal.log_error("[Reactor] texture %s is missing or too small" % name)
			return None
		tex[name] = loaded
	return {
		"hull": make_metal("M_Reactor_Hull", tex["T_ReactorHull_D"], tex["T_ReactorHull_N"], 0.62, 0.42, 4.0),
		"dark": make_metal("M_Reactor_Dark", tex["T_ReactorDark_D"], tex["T_ReactorDark_N"], 0.78, 0.34, 3.0),
		"floor": make_metal("M_Reactor_Floor", tex["T_ReactorFloor_D"], tex["T_ReactorFloor_N"], 0.28, 0.62, 3.0),
		"core": make_core("M_Reactor_Core"),
		"panel": make_screen("M_Reactor_Panel", tex["T_ReactorPanel_E"]),
		"glow": make_glow("M_Reactor_Glow", tex["T_ReactorGlow_E"]),
		"light": make_light("M_Reactor_Light", tex["T_ReactorLight_E"]),
	}


def set_box_collision(mesh):
	unreal.EditorStaticMeshLibrary.remove_collisions(mesh)
	unreal.EditorStaticMeshLibrary.add_simple_collisions(mesh, unreal.ScriptingCollisionShapeType.BOX)
	body = mesh.get_editor_property("body_setup")
	if body:
		body.set_editor_property(
			"collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX
		)


def set_complex_collision(mesh):
	unreal.EditorStaticMeshLibrary.remove_collisions(mesh)
	body = mesh.get_editor_property("body_setup")
	if body:
		body.set_editor_property(
			"collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
		)


def paint_shell(mesh, materials):
	slot0 = materials["floor"] if mesh.get_name() == "SM_Reactor_Floor" else materials["hull"]
	mesh.set_material(0, slot0)
	if mesh.get_name() == "SM_Reactor_Ceiling":
		mesh.set_material(1, materials["light"])


def paint_machine(mesh, materials):
	mesh.set_material(0, materials["dark"])
	mesh.set_material(1, materials["hull"])
	mesh.set_material(2, materials["core"])
	mesh.set_material(3, materials["panel"])
	mesh.set_material(4, materials["glow"])


def make_tr(location, yaw_deg=0.0):
	transform = unreal.Transform()
	transform.translation = unreal.Vector(float(location[0]), float(location[1]), float(location[2]))
	yaw_rad = math.radians(float(yaw_deg))
	transform.rotation = unreal.Quat(0.0, 0.0, math.sin(yaw_rad * 0.5), math.cos(yaw_rad * 0.5))
	transform.scale3d = unreal.Vector(1.0, 1.0, 1.0)
	return transform


def make_part(mesh, location, yaw_deg=0.0, wall_socket=None, opening_mesh=None, door_class=None):
	part = unreal.ShipModuleVisualPart()
	if mesh:
		part.set_editor_property("mesh", mesh)
	part.set_editor_property("relative_transform", make_tr(location, yaw_deg))
	if wall_socket:
		part.set_editor_property("wall_socket_name", unreal.Name(wall_socket))
		part.set_editor_property("opening_kind", unreal.ShipModuleWallOpeningKind.SLIDING_DOOR)
		if opening_mesh:
			part.set_editor_property("opening_mesh", opening_mesh)
		if door_class:
			part.set_editor_property("opening_actor_class", door_class)
		part.set_editor_property("airtight_when_closed", True)
		part.set_editor_property("affects_oxygen_volume", True)
	return part


def make_contacts():
	half = unreal.Vector(PANEL_XY * 0.5, PANEL_XY * 0.5, PANEL_Z * 0.5)
	points = []

	def add(face, ix, iy, iz, horizontal):
		point = unreal.ShipModuleContactPoint()
		point.set_editor_property("socket_name", unreal.Name("%s_X%d_Y%d_Z%d" % (face, ix, iy, iz)))
		if face == "Back":
			loc = unreal.Vector(-half.x, 0.0, 0.0)
		elif face == "Front":
			loc = unreal.Vector(half.x, 0.0, 0.0)
		elif face == "Left":
			loc = unreal.Vector(0.0, -half.y, 0.0)
		elif face == "Right":
			loc = unreal.Vector(0.0, half.y, 0.0)
		elif face == "Bottom":
			loc = unreal.Vector(0.0, 0.0, -half.z)
		else:
			loc = unreal.Vector(0.0, 0.0, half.z)
		point.set_editor_property("relative_location", loc)
		socket_type = (
			unreal.ShipModuleSocketType.HORIZONTAL if horizontal else unreal.ShipModuleSocketType.VERTICAL
		)
		point.set_editor_property("socket_type", socket_type)
		points.append(point)

	add("Back", 0, 0, 0, True)
	add("Front", 0, 0, 0, True)
	add("Left", 0, 0, 0, True)
	add("Right", 0, 0, 0, True)
	add("Bottom", 0, 0, 0, False)
	add("Top", 0, 0, 0, False)
	return points


def create_or_load(asset_name, asset_class, factory_name):
	full = "%s/%s" % (MODULE_DIR, asset_name)
	existing = unreal.EditorAssetLibrary.load_asset(full)
	if existing:
		return existing
	factory_cls = getattr(unreal, factory_name, None)
	factory = factory_cls() if factory_cls else unreal.DataAssetFactory()
	created = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
		asset_name, MODULE_DIR, asset_class, factory
	)
	if created:
		return created
	src = {
		"ShipModuleDefinition": "/Game/Data/ShipModules/Corridor_CustomPanels_01",
		"ShipModuleVisualOverride": "/Game/Data/ShipModules/Corridor_CustomPanels_01_VisualOverride",
	}.get(asset_class.__name__)
	if src and unreal.EditorAssetLibrary.does_asset_exist(src):
		return unreal.EditorAssetLibrary.duplicate_asset(src, full)
	return None


def update_ship_json():
	with open(SHIP_JSON, "r", encoding="utf-8") as handle:
		document = json.load(handle)
	layout = document.setdefault("ModuleLayout", {})
	module_ids = layout.setdefault("ModuleIds", [])
	if MODULE_ID not in module_ids:
		module_ids.append(MODULE_ID)
	placed = [item for item in layout.get("PlacedModules", []) if item.get("InstanceId") != "TV_Reactor"]
	placed.append(
		{
			"InstanceId": "TV_Reactor",
			"ModuleId": MODULE_ID,
			"GridPos": {"X": 3, "Y": -1, "Z": 0},
			"YawStep": 0,
		}
	)
	layout["PlacedModules"] = placed
	connections = [
		item
		for item in layout.get("Connections", [])
		if item.get("ModuleAInstanceId") != "TV_Reactor" and item.get("ModuleBInstanceId") != "TV_Reactor"
	]
	connections.append(
		{
			"ModuleAInstanceId": "TV_Engineering",
			"ModuleASocketName": "Left_X0_Y0_Z0",
			"ModuleBInstanceId": "TV_Reactor",
			"ModuleBSocketName": "Right_X0_Y0_Z0",
		}
	)
	layout["Connections"] = connections
	with open(SHIP_JSON, "w", encoding="utf-8", newline="\n") as handle:
		json.dump(document, handle, ensure_ascii=False, indent="\t")
		handle.write("\n")
	unreal.log("[Reactor] TrainingVessel docks TV_Reactor on the left of TV_Engineering")


def main():
	unreal.log("=== author_reactor_module start ===")
	placements = load_placements()
	scale = 1.0
	for candidate in (1.0, 100.0, 0.01):
		probe = import_mesh("SM_Reactor_Floor", candidate)
		if not probe:
			continue
		probe_size = probe.get_bounds().box_extent * 2.0
		if 760.0 < probe_size.x < 840.0 and 760.0 < probe_size.y < 840.0:
			scale = candidate
			break
	unreal.log("[Reactor] import scale=%s" % scale)

	meshes = {}
	for name in SHELL_MESHES + [MACHINE_MESH]:
		mesh = import_mesh(name, scale)
		if not mesh:
			unreal.log_error("=== author_reactor_module failed ===")
			return
		meshes[name] = mesh

	floor = meshes["SM_Reactor_Floor"]
	floor_size = floor.get_bounds().box_extent * 2.0
	if not (760.0 < floor_size.x < 840.0 and 760.0 < floor_size.y < 840.0 and 10.0 < floor_size.z < 24.0):
		unreal.log_error(
			"[Reactor] floor extent (%.1f, %.1f, %.1f) is not 800x800x16" % (floor_size.x, floor_size.y, floor_size.z)
		)
		return

	materials = build_materials()
	if not materials:
		unreal.log_error("=== author_reactor_module failed ===")
		return
	for name in SHELL_MESHES:
		paint_shell(meshes[name], materials)
		set_box_collision(meshes[name])
		unreal.EditorAssetLibrary.save_loaded_asset(meshes[name])
	paint_machine(meshes[MACHINE_MESH], materials)
	set_complex_collision(meshes[MACHINE_MESH])
	unreal.EditorAssetLibrary.save_loaded_asset(meshes[MACHINE_MESH])

	door = unreal.EditorAssetLibrary.load_asset(CORRIDOR_DOOR)
	door_class = unreal.EditorAssetLibrary.load_blueprint_class(SLIDING_DOOR) if unreal.EditorAssetLibrary.does_asset_exist(SLIDING_DOOR) else None
	if not door or not door_class:
		unreal.log_error("[Reactor] corridor door mesh or BP_SlidingDoor missing")
		return

	definition = create_or_load(MODULE_ID, unreal.ShipModuleDefinition, "ShipModuleDefinitionFactory")
	override = create_or_load(OVERRIDE_NAME, unreal.ShipModuleVisualOverride, "ShipModuleVisualOverrideFactory")
	if not definition or not override:
		unreal.log_error("[Reactor] failed to create definition")
		return

	machine_loc = placements.get(MACHINE_MESH)
	if not machine_loc or abs(machine_loc[0]) < 5.0 and abs(machine_loc[1]) < 5.0:
		unreal.log_error("[Reactor] machine placement is missing or at module center: %s" % (machine_loc,))
		return

	right_loc = placements.get("SM_Reactor_Wall_Right", (0.0, WALL_OFFSET, 0.0))
	parts = [
		make_part(floor, placements.get("SM_Reactor_Floor", (0.0, 0.0, FLOOR_REL_Z))),
		make_part(meshes["SM_Reactor_Ceiling"], placements.get("SM_Reactor_Ceiling", (0.0, 0.0, CEILING_REL_Z))),
		make_part(meshes["SM_Reactor_Shell_Left"], placements.get("SM_Reactor_Shell_Left", (0.0, -WALL_OFFSET, 0.0))),
		make_part(meshes["SM_Reactor_Shell_Front"], placements.get("SM_Reactor_Shell_Front", (FACE_OFFSET, 0.0, 0.0))),
		make_part(meshes["SM_Reactor_Shell_Back"], placements.get("SM_Reactor_Shell_Back", (-FACE_OFFSET, 0.0, 0.0))),
		make_part(meshes["SM_Reactor_Wall_Right"], right_loc, 180.0, "Right_X0_Y0_Z0", door, door_class),
		make_part(meshes[MACHINE_MESH], machine_loc),
	]
	if abs(right_loc[0]) < 1.0 and abs(right_loc[1]) < 1.0:
		unreal.log_error("[Reactor] dock wall RelativeTransform is identity")
		return

	kept_equipment = []
	for item in override.get_editor_property("equipment_placements") or []:
		item_class = item.get_editor_property("equipment_class")
		class_name = item_class.get_name() if item_class else ""
		if "ReactorModePanel" in class_name:
			kept_equipment.append(item)
	override.set_editor_property("equipment_placements", kept_equipment)
	override.set_editor_property("visual_parts", parts)
	override.set_editor_property("override_contact_points", False)

	definition.set_editor_property("module_id", unreal.Name(MODULE_ID))
	definition.set_editor_property("display_name", unreal.Text("Реакторный отсек"))
	definition.set_editor_property(
		"description",
		unreal.Text("Герметичный отсек с машиной реактора. Стыкуется сбоку от инженерного коридора."),
	)
	definition.set_editor_property("module_type", unreal.ShipModuleType.REACTOR)
	definition.set_editor_property("cell_size", unreal.IntVector(1, 1, 1))
	definition.set_editor_property("has_interior", True)
	definition.set_editor_property("mass", 900.0)
	definition.set_editor_property("credit_cost", 600)
	definition.set_editor_property("visual_override", override)
	definition.set_editor_property("contact_points", make_contacts())
	try:
		definition.set_editor_property("forced_opening_side", unreal.ShipModuleOpeningSide.NONE)
	except Exception:
		pass

	unreal.EditorAssetLibrary.save_loaded_asset(override)
	unreal.EditorAssetLibrary.save_loaded_asset(definition)

	for index, part in enumerate(override.get_editor_property("visual_parts") or []):
		transform = part.get_editor_property("relative_transform")
		translation = transform.translation
		socket = part.get_editor_property("wall_socket_name")
		yaw = transform.rotation.rotator().yaw
		unreal.log(
			"Reactor_Training_01[%d] loc=(%.0f,%.0f,%.0f) yaw=%.0f sock=%s"
			% (index, translation.x, translation.y, translation.z, yaw, socket)
		)
		if socket and str(socket) not in ("None", "") and abs(translation.x) < 1.0 and abs(translation.y) < 1.0:
			unreal.log_error("[Reactor] dock part %d is at the origin" % index)
			return

	contacts = definition.get_editor_property("contact_points") or []
	unreal.log("Reactor_Training_01: parts=%d cell=(1, 1, 1) contacts=%d" % (len(parts), len(contacts)))
	update_ship_json()
	unreal.log("=== author_reactor_module done ===")


if __name__ == "__main__":
	main()
