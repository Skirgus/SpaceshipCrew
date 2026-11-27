# Force-reimport corridor door meshes and rebuild collision (fixes NaN bounds).
import unreal
import os

MESH_DIR = "/Game/Meshes/CorridorPanels"
FBX_DIR = unreal.Paths.project_content_dir() + "Meshes/CorridorPanels/"
NAMES = ["SM_Wall_Door_400x300", "SM_Wall_Door_FB_400x300"]


def import_mesh(mesh_name: str):
	path = f"{MESH_DIR}/{mesh_name}"
	fbx_path = FBX_DIR + mesh_name + ".fbx"
	if unreal.EditorAssetLibrary.does_asset_exist(path):
		unreal.EditorAssetLibrary.delete_asset(path)
		unreal.log("deleted old %s" % path)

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
	options.static_mesh_import_data.set_editor_property("auto_generate_collision", True)
	options.static_mesh_import_data.set_editor_property("import_uniform_scale", 1.0)
	options.static_mesh_import_data.set_editor_property("convert_scene", True)
	task.options = options

	unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
	mesh = unreal.EditorAssetLibrary.load_asset(path)
	if mesh:
		b = mesh.get_bounds()
		e = b.box_extent * 2.0
		unreal.log(
			"door %s origin=(%.1f,%.1f,%.1f) size=(%.1f,%.1f,%.1f)"
			% (mesh_name, b.origin.x, b.origin.y, b.origin.z, e.x, e.y, e.z)
		)
		unreal.EditorAssetLibrary.save_asset(mesh.get_path_name(), only_if_is_dirty=False)
	else:
		unreal.log_error("failed import %s" % mesh_name)
	return mesh


def main():
	unreal.log("=== reimport_corridor_doors start ===")
	for n in NAMES:
		import_mesh(n)
	# Re-point corridor VO OpeningMesh refs
	unreal.log("=== reimport_corridor_doors done ===")


main()
