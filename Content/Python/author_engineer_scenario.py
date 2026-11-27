import unreal

ASSET_PATH = "/Game/Data/Scenarios"
ASSET_NAME = "DA_EngineerTraining"
ASSET_REF = ASSET_PATH + "/" + ASSET_NAME


def main():
	tools = unreal.AssetToolsHelpers.get_asset_tools()
	if unreal.EditorAssetLibrary.does_asset_exist(ASSET_REF):
		asset = unreal.EditorAssetLibrary.load_asset(ASSET_REF)
	else:
		unreal.EditorAssetLibrary.make_directory(ASSET_PATH)
		factory = unreal.DataAssetFactory()
		factory.set_editor_property("data_asset_class", unreal.ScenarioDefinition.static_class())
		asset = tools.create_asset(ASSET_NAME, ASSET_PATH, unreal.ScenarioDefinition, factory)
	if not asset:
		raise RuntimeError("failed to create " + ASSET_REF)
	unreal.EngineerTrainingScenario.fill_engineer_training(asset)
	unreal.EditorAssetLibrary.save_loaded_asset(asset)
	unreal.log("Engineer training scenario saved: " + ASSET_REF)


if __name__ == "__main__":
	main()
