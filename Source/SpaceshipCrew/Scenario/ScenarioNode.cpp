#include "ScenarioNode.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ShipBuilder/ShipBlueprintRegistry.h"
#include "ShipModule/ShipModuleDefinition.h"

TArray<FPropertyTextFName> UScenarioNode::GetModuleOptions() const
{
	static TArray<FPropertyTextFName> Cached;
	if (Cached.Num() > 0)
	{
		return Cached;
	}

	const FString Path = FPaths::Combine(
		UShipBlueprintRegistry::GetBundledProjectJsonDirectory(),
		TEXT("TrainingVessel.json"));
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		return Cached;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return Cached;
	}

	const TSharedPtr<FJsonObject>* Layout = nullptr;
	if (!Root->TryGetObjectField(TEXT("ModuleLayout"), Layout) || !Layout || !Layout->IsValid())
	{
		return Cached;
	}

	const TArray<TSharedPtr<FJsonValue>>* Placed = nullptr;
	if (!(*Layout)->TryGetArrayField(TEXT("PlacedModules"), Placed))
	{
		return Cached;
	}

	for (const TSharedPtr<FJsonValue>& Value : *Placed)
	{
		const TSharedPtr<FJsonObject> Item = Value.IsValid() ? Value->AsObject() : nullptr;
		if (!Item.IsValid())
		{
			continue;
		}
		FString InstanceId;
		FString ModuleId;
		if (!Item->TryGetStringField(TEXT("InstanceId"), InstanceId) || InstanceId.IsEmpty())
		{
			continue;
		}
		Item->TryGetStringField(TEXT("ModuleId"), ModuleId);

		FText Label;
		if (!ModuleId.IsEmpty())
		{
			const FString AssetPath = FString::Printf(
				TEXT("/Game/Data/ShipModules/%s.%s"),
				*ModuleId,
				*ModuleId);
			if (const UShipModuleDefinition* Def = LoadObject<UShipModuleDefinition>(nullptr, *AssetPath))
			{
				Label = Def->DisplayName;
			}
		}
		if (Label.IsEmpty())
		{
			Label = FText::FromString(InstanceId);
		}

		FPropertyTextFName Option;
		Option.ValueString = FName(*InstanceId);
		Option.DisplayName = Label;
		Cached.Add(Option);
	}
	return Cached;
}
