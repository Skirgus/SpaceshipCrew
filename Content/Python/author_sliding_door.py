# Import sliding-door meshes, create door/panel blueprints, assign them on the training ship.
# Output Log: py "H:/Projects/SpaceshipCrew/Content/Python/author_sliding_door.py"
# Cmd requires the editor to be closed.

from __future__ import annotations

import os

import unreal

MESH_DIR = "/Game/Meshes/Doors"
BP_DIR = "/Game/Blueprints/Doors"
MAT_DIR = "/Game/Meshes/CorridorPanels/Materials"
DOOR_MAT_DIR = "/Game/Meshes/Doors/Materials"
HULL_MAT = f"{MAT_DIR}/M_CorridorHull_PBR"
TRIM_MAT = f"{MAT_DIR}/M_CorridorTrim_PBR"
DOOR_TEX_DIR = "/Game/Meshes/Doors/Textures"
DOOR_TEX_SRC = os.path.join(unreal.Paths.project_content_dir(), "Meshes", "Doors", "Textures", "Source")
LEAF_MAT = f"{DOOR_MAT_DIR}/M_DoorLeaf_PBR"
FBX_DIR = os.path.join(unreal.Paths.project_content_dir(), "Meshes", "Doors")

PANEL_BP = f"{BP_DIR}/BP_DoorControlPanel"
NARROW_BP = f"{BP_DIR}/BP_SlidingDoor"
STERN_BP = f"{BP_DIR}/BP_AirlockSternDoor"

NARROW_LEAF = "SM_SlidingDoor_Leaf"
STERN_LEAF = "SM_AirlockSternDoor_Leaf"
STERN_FRAME = "SM_AirlockSternDoor_Frame_FB"
PANEL_MESH = "SM_DoorControlPanel"

# socket -> (blueprint path, optional opening mesh name)
ASSIGNMENTS = {
	"/Game/Data/ShipModules/Corridor_CustomPanels_01_VisualOverride": {
		"Left_X0_Y0_Z0": (NARROW_BP, None),
		"Right_X0_Y0_Z0": (NARROW_BP, None),
		"Front_X0_Y0_Z0": (NARROW_BP, None),
		"Back_X0_Y0_Z0": (NARROW_BP, None),
	},
	"/Game/Data/ShipModules/Airlock_Training_01_VisualOverride": {
		"Front_X0_Y0_Z0": (NARROW_BP, None),
		"Back_X0_Y0_Z0": (STERN_BP, STERN_FRAME),
	},
	"/Game/Data/ShipModules/CargoHold_Training_01_VisualOverride": {
		"Back_X0_Y0_Z0": (NARROW_BP, None),
		"Front_X1_Y0_Z0": (NARROW_BP, None),
	},
	"/Game/Data/ShipModules/Bridge_Training_01_VisualOverride": {
		"Back_X0_Y0_Z0": (NARROW_BP, None),
	},
}


def log(msg: str) -> None:
	unreal.log(f"[SlidingDoor] {msg}")


def import_mesh(mesh_name: str, uniform_scale: float, import_materials: bool = False):
	fbx = os.path.join(FBX_DIR, mesh_name + ".fbx")
	if not os.path.isfile(fbx):
		unreal.log_error(f"[SlidingDoor] FBX missing: {fbx}")
		return None
	unreal.EditorAssetLibrary.make_directory(MESH_DIR)
	task = unreal.AssetImportTask()
	task.filename = fbx
	task.destination_path = MESH_DIR
	task.destination_name = mesh_name
	task.replace_existing = True
	task.automated = True
	task.save = True
	options = unreal.FbxImportUI()
	options.import_mesh = True
	options.import_as_skeletal = False
	options.import_materials = import_materials
	options.import_textures = False
	options.automated_import_should_detect_type = False
	options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
	options.static_mesh_import_data.set_editor_property("combine_meshes", True)
	options.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
	options.static_mesh_import_data.set_editor_property("import_uniform_scale", uniform_scale)
	options.static_mesh_import_data.set_editor_property("convert_scene", True)
	task.options = options
	unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
	mesh = unreal.EditorAssetLibrary.load_asset(f"{MESH_DIR}/{mesh_name}")
	if not mesh:
		unreal.log_error(f"[SlidingDoor] import failed: {mesh_name}")
		return None
	extent = mesh.get_bounds().box_extent * 2.0
	log(f"imported {mesh_name} scale={uniform_scale} size=({extent.x:.1f},{extent.y:.1f},{extent.z:.1f})")
	return mesh


def import_expected(mesh_name: str, axis: str, expected: float, tolerance: float, import_materials: bool = False):
	for scale in (1.0, 0.01, 100.0):
		mesh = import_mesh(mesh_name, scale, import_materials)
		if not mesh:
			return None
		extent = mesh.get_bounds().box_extent * 2.0
		value = {"x": extent.x, "y": extent.y, "z": extent.z}[axis]
		if abs(value - expected) <= tolerance:
			return mesh
	unreal.log_error(
		f"[SlidingDoor] {mesh_name} {axis} is not near {expected}; last size kept only if a later check passes"
	)
	return None


def _expr(mat, cls, x, y):
	return unreal.MaterialEditingLibrary.create_material_expression(mat, cls, x, y)


def _const(mat, value, x, y):
	node = _expr(mat, unreal.MaterialExpressionConstant, x, y)
	node.set_editor_property("r", float(value))
	return node


def _rebuild_material(asset_name: str, folder: str):
	unreal.EditorAssetLibrary.make_directory(folder)
	path = f"{folder}/{asset_name}"
	if unreal.EditorAssetLibrary.does_asset_exist(path):
		unreal.EditorAssetLibrary.delete_asset(path)
	mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
		asset_name, folder, unreal.Material, unreal.MaterialFactoryNew()
	)
	if not mat:
		unreal.log_error(f"[SlidingDoor] could not create {asset_name}")
		return None
	unreal.MaterialEditingLibrary.delete_all_material_expressions(mat)
	return mat


def ensure_screen_material():
	mat = _rebuild_material("M_DoorPanel_Screen", DOOR_MAT_DIR)
	if not mat:
		return None
	color = _expr(mat, unreal.MaterialExpressionConstant3Vector, -300, 0)
	color.set_editor_property("constant", unreal.LinearColor(0.02, 0.045, 0.07, 1.0))
	glow = _expr(mat, unreal.MaterialExpressionConstant3Vector, -300, 180)
	glow.set_editor_property("constant", unreal.LinearColor(0.01, 0.04, 0.08, 1.0))
	unreal.MaterialEditingLibrary.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
	unreal.MaterialEditingLibrary.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	unreal.MaterialEditingLibrary.connect_material_property(
		_const(mat, 0.35, -300, 320), "", unreal.MaterialProperty.MP_METALLIC
	)
	unreal.MaterialEditingLibrary.connect_material_property(
		_const(mat, 0.18, -300, 400), "", unreal.MaterialProperty.MP_ROUGHNESS
	)
	unreal.MaterialEditingLibrary.recompile_material(mat)
	unreal.EditorAssetLibrary.save_loaded_asset(mat)
	log(f"material {mat.get_path_name()}")
	return mat


def ensure_lamp_material():
	mat = _rebuild_material("M_DoorPanel_Lamp", DOOR_MAT_DIR)
	if not mat:
		return None
	try:
		mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
	except Exception as exc:
		unreal.log_warning(f"[SlidingDoor] lamp unlit: {exc}")
	color = _expr(mat, unreal.MaterialExpressionVectorParameter, -420, 0)
	color.set_editor_property("parameter_name", "LampColor")
	color.set_editor_property("default_value", unreal.LinearColor(0.0, 0.92, 1.0, 1.0))
	strength = _expr(mat, unreal.MaterialExpressionScalarParameter, -420, 220)
	strength.set_editor_property("parameter_name", "EmissiveStrength")
	strength.set_editor_property("default_value", 2.2)
	glow = _expr(mat, unreal.MaterialExpressionMultiply, -120, 80)
	unreal.MaterialEditingLibrary.connect_material_expressions(color, "RGB", glow, "A")
	unreal.MaterialEditingLibrary.connect_material_expressions(strength, "", glow, "B")
	unreal.MaterialEditingLibrary.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	unreal.MaterialEditingLibrary.recompile_material(mat)
	unreal.EditorAssetLibrary.save_loaded_asset(mat)
	log(f"material {mat.get_path_name()}")
	return mat


def assign_panel_materials(mesh) -> None:
	hull = unreal.EditorAssetLibrary.load_asset(HULL_MAT)
	trim = unreal.EditorAssetLibrary.load_asset(TRIM_MAT)
	screen = ensure_screen_material()
	lamp = ensure_lamp_material()
	if not mesh or not hull or not trim or not screen or not lamp:
		unreal.log_error("[SlidingDoor] panel materials missing")
		return
	slots = list(mesh.get_editor_property("static_materials") or [])
	names = [str(slot.get_editor_property("material_slot_name")) for slot in slots]
	log(f"panel slots: {names}")
	by_token = (
		("Body", hull),
		("Trim", trim),
		("Screen", screen),
		("DoorLamp", lamp),
		("StatusLamp", lamp),
	)
	for index, name in enumerate(names):
		for token, mat in by_token:
			if token in name:
				mesh.set_material(index, mat)
				break
		else:
			unreal.log_warning(f"[SlidingDoor] unmapped panel slot {index} {name}")
	unreal.EditorAssetLibrary.save_loaded_asset(mesh)


def assign_material(mesh) -> None:
	mat = unreal.EditorAssetLibrary.load_asset(HULL_MAT)
	if not mesh or not mat:
		unreal.log_warning(f"[SlidingDoor] material missing for {mesh}")
		return
	try:
		mat.set_editor_property("used_with_instanced_static_meshes", True)
		unreal.MaterialEditingLibrary.recompile_material(mat)
	except Exception as exc:
		unreal.log_warning(f"[SlidingDoor] ISM flag: {exc}")
	mesh.set_material(0, mat)
	unreal.EditorAssetLibrary.save_loaded_asset(mesh)


def import_door_texture(name: str, kind: str):
	unreal.EditorAssetLibrary.make_directory(DOOR_TEX_DIR)
	png = os.path.join(DOOR_TEX_SRC, name + ".png")
	if not os.path.isfile(png):
		unreal.log_error(f"[SlidingDoor] missing texture {png}")
		return None
	task = unreal.AssetImportTask()
	task.filename = png
	task.destination_path = DOOR_TEX_DIR
	task.destination_name = name
	task.replace_existing = True
	task.automated = True
	task.save = True
	unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
	tex = unreal.EditorAssetLibrary.load_asset(f"{DOOR_TEX_DIR}/{name}")
	if not tex:
		unreal.log_error(f"[SlidingDoor] texture import failed: {name}")
		return None
	if kind == "Normal":
		tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
		tex.set_editor_property("srgb", False)
	elif kind == "Masks":
		tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
		tex.set_editor_property("srgb", False)
	else:
		tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
		tex.set_editor_property("srgb", True)
	tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
	unreal.EditorAssetLibrary.save_loaded_asset(tex)
	log(f"texture {tex.get_path_name()}")
	return tex


def _tex_sample(mat, tex, x, y, sampler=None):
	node = _expr(mat, unreal.MaterialExpressionTextureSample, x, y)
	node.texture = tex
	if sampler is not None:
		node.set_editor_property("sampler_type", sampler)
	return node


def ensure_door_leaf_material():
	textures = {
		"T_DoorLeaf_D": import_door_texture("T_DoorLeaf_D", "Color"),
		"T_DoorLeaf_N": import_door_texture("T_DoorLeaf_N", "Normal"),
		"T_DoorLeaf_ORM": import_door_texture("T_DoorLeaf_ORM", "Masks"),
		"T_DoorLeaf_E": import_door_texture("T_DoorLeaf_E", "Color"),
	}
	if not all(textures.values()):
		return None
	mat = _rebuild_material("M_DoorLeaf_PBR", DOOR_MAT_DIR)
	if not mat:
		return None
	albedo = _tex_sample(mat, textures["T_DoorLeaf_D"], -500, -200)
	normal = _tex_sample(
		mat, textures["T_DoorLeaf_N"], -500, 40, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
	)
	orm = _tex_sample(
		mat, textures["T_DoorLeaf_ORM"], -500, 280, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
	)
	emissive = _tex_sample(mat, textures["T_DoorLeaf_E"], -500, 520)
	glow = _expr(mat, unreal.MaterialExpressionMultiply, -180, 520)
	unreal.MaterialEditingLibrary.connect_material_expressions(emissive, "RGB", glow, "A")
	unreal.MaterialEditingLibrary.connect_material_expressions(_const(mat, 6.0, -360, 600), "", glow, "B")
	unreal.MaterialEditingLibrary.connect_material_property(albedo, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
	unreal.MaterialEditingLibrary.connect_material_property(normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
	unreal.MaterialEditingLibrary.connect_material_property(orm, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
	unreal.MaterialEditingLibrary.connect_material_property(orm, "G", unreal.MaterialProperty.MP_ROUGHNESS)
	unreal.MaterialEditingLibrary.connect_material_property(orm, "B", unreal.MaterialProperty.MP_METALLIC)
	unreal.MaterialEditingLibrary.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
	unreal.MaterialEditingLibrary.recompile_material(mat)
	unreal.EditorAssetLibrary.save_loaded_asset(mat)
	log(f"material {mat.get_path_name()}")
	return mat


def assign_leaf_material(mesh, mat) -> None:
	if not mesh or not mat:
		unreal.log_error("[SlidingDoor] leaf material missing")
		return
	slots = list(mesh.get_editor_property("static_materials") or [])
	count = max(len(slots), 1)
	for index in range(count):
		mesh.set_material(index, mat)
	unreal.EditorAssetLibrary.save_loaded_asset(mesh)


def ensure_blueprint(asset_name: str, parent_class):
	path = f"{BP_DIR}/{asset_name}"
	if not unreal.EditorAssetLibrary.does_asset_exist(path):
		unreal.EditorAssetLibrary.make_directory(BP_DIR)
		factory = unreal.BlueprintFactory()
		factory.set_editor_property("parent_class", parent_class)
		blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
			asset_name, BP_DIR, unreal.Blueprint, factory
		)
	else:
		blueprint = unreal.EditorAssetLibrary.load_asset(path)
	if not blueprint:
		unreal.log_error(f"[SlidingDoor] blueprint missing: {asset_name}")
		return None, None
	unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
	generated = unreal.EditorAssetLibrary.load_blueprint_class(path)
	if not generated:
		unreal.log_error(f"[SlidingDoor] generated class missing: {asset_name}")
		return blueprint, None
	return blueprint, generated


def set_leaf(cdo, component_name: str, mesh, mirror_x: bool) -> None:
	component = cdo.get_editor_property(component_name)
	if not component or not mesh:
		unreal.log_error(f"[SlidingDoor] {component_name} was not set")
		return
	component.set_static_mesh(mesh)
	try:
		component.set_editor_property("override_materials", [])
	except Exception as exc:
		unreal.log_warning(f"[SlidingDoor] clear leaf overrides: {exc}")
	scale_x = -1.0 if mirror_x else 1.0
	component.set_editor_property("relative_scale3d", unreal.Vector(scale_x, 1.0, 1.0))


def configure_door(blueprint, generated, leaf, panel_class, values: dict) -> None:
	cdo = unreal.get_default_object(generated)
	set_leaf(cdo, "left_leaf", leaf, False)
	set_leaf(cdo, "right_leaf", leaf, True)
	cdo.set_editor_property("panel_class", panel_class)
	cdo.set_editor_property("start_open", True)
	for key, value in values.items():
		cdo.set_editor_property(key, value)
	blocker = cdo.get_editor_property("passage_blocker")
	if blocker:
		blocker.set_editor_property("box_extent", values["passage_half_extent"])
	unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
	unreal.EditorAssetLibrary.save_loaded_asset(blueprint)
	log(f"configured {blueprint.get_name()}")


def assign_modules(meshes: dict) -> None:
	kind = unreal.ShipModuleWallOpeningKind.SLIDING_DOOR
	classes = {}
	for path in (NARROW_BP, STERN_BP):
		classes[path] = unreal.EditorAssetLibrary.load_blueprint_class(path)
		if not classes[path]:
			unreal.log_error(f"[SlidingDoor] class not loaded: {path}")
			return

	for vo_path, sockets in ASSIGNMENTS.items():
		override = unreal.EditorAssetLibrary.load_asset(vo_path)
		if not override:
			unreal.log_error(f"[SlidingDoor] missing {vo_path}")
			continue
		parts = list(override.get_editor_property("visual_parts") or [])
		found = set()
		updated = []
		for part in parts:
			socket = str(part.get_editor_property("wall_socket_name"))
			spec = sockets.get(socket)
			if spec:
				bp_path, frame_name = spec
				part.set_editor_property("opening_kind", kind)
				part.set_editor_property("opening_actor_class", classes[bp_path])
				if frame_name:
					part.set_editor_property("opening_mesh", meshes[frame_name])
				found.add(socket)
				log(f"{override.get_name()} {socket} -> {bp_path}")
			updated.append(part)
		missing = set(sockets) - found
		if missing:
			unreal.log_error(f"[SlidingDoor] {vo_path} missing sockets: {sorted(missing)}")
		override.set_editor_property("visual_parts", updated)
		unreal.EditorAssetLibrary.save_loaded_asset(override)


def main() -> None:
	log("start")
	panel_parent = unreal.load_class(None, "/Script/SpaceshipCrew.DoorControlPanel")
	door_parent = unreal.load_class(None, "/Script/SpaceshipCrew.ModuleDoor")
	if not panel_parent or not door_parent:
		unreal.log_error("[SlidingDoor] C++ door classes are missing. Compile SpaceshipCrew first.")
		return

	meshes = {
		NARROW_LEAF: import_expected(NARROW_LEAF, "x", 122.0, 20.0),
		STERN_LEAF: import_expected(STERN_LEAF, "x", 202.0, 20.0),
		STERN_FRAME: import_expected(STERN_FRAME, "y", 800.0, 40.0),
		PANEL_MESH: import_expected(PANEL_MESH, "z", 52.0, 16.0, import_materials=True),
	}
	if not all(meshes.values()):
		unreal.log_error("[SlidingDoor] mesh import failed")
		return
	leaf_mat = ensure_door_leaf_material()
	for name, mesh in meshes.items():
		if name == PANEL_MESH:
			assign_panel_materials(mesh)
		elif name in (NARROW_LEAF, STERN_LEAF):
			assign_leaf_material(mesh, leaf_mat)
		else:
			assign_material(mesh)

	panel_bp, panel_class = ensure_blueprint("BP_DoorControlPanel", panel_parent)
	if not panel_class:
		return
	panel_cdo = unreal.get_default_object(panel_class)
	display = panel_cdo.get_editor_property("display_mesh")
	if display:
		display.set_static_mesh(meshes[PANEL_MESH])
		try:
			display.set_editor_property("override_materials", [])
		except Exception as exc:
			unreal.log_warning(f"[SlidingDoor] clear panel overrides: {exc}")
	volume = panel_cdo.get_editor_property("interaction_volume")
	if volume:
		volume.set_editor_property("relative_location", unreal.Vector(40.0, 0.0, 0.0))
		volume.set_editor_property("box_extent", unreal.Vector(36.0, 28.0, 40.0))
	panel_cdo.set_editor_property("display_name", "Панель двери")
	panel_cdo.set_editor_property("use_mode", unreal.UsableEquipmentUseMode.INTERACT)
	unreal.BlueprintEditorLibrary.compile_blueprint(panel_bp)
	unreal.EditorAssetLibrary.save_loaded_asset(panel_bp)
	panel_class = unreal.EditorAssetLibrary.load_blueprint_class(PANEL_BP)

	narrow_bp, narrow_class = ensure_blueprint("BP_SlidingDoor", door_parent)
	stern_bp, stern_class = ensure_blueprint("BP_AirlockSternDoor", door_parent)
	if not narrow_class or not stern_class:
		return

	configure_door(
		narrow_bp,
		narrow_class,
		meshes[NARROW_LEAF],
		panel_class,
		{
			"opening_center_offset": unreal.Vector(0.0, 0.0, -54.0),
			"passage_half_extent": unreal.Vector(120.0, 12.0, 130.0),
			"leaf_closed_offset": 59.0,
			"leaf_slide_distance": 120.0,
			"panel_inward_offset": 16.0,
			"panel_lateral_offset": 146.0,
			"panel_local_z": -20.0,
		},
	)
	configure_door(
		stern_bp,
		stern_class,
		meshes[STERN_LEAF],
		panel_class,
		{
			"opening_center_offset": unreal.Vector(0.0, 0.0, -4.0),
			"passage_half_extent": unreal.Vector(200.0, 12.0, 180.0),
			"leaf_closed_offset": 99.0,
			"leaf_slide_distance": 200.0,
			"panel_inward_offset": 16.0,
			"panel_lateral_offset": 226.0,
			"panel_local_z": -70.0,
		},
	)
	assign_modules(meshes)
	log("done")


if __name__ == "__main__":
	main()
