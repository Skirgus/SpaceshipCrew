#include "SpaceshipCrewTrainingGameMode.h"

#include "EquippableItem.h"
#include "FireExtinguisher.h"
#include "ModuleDamage.h"
#include "ReactorMachine.h"
#include "ReactorModePanel.h"
#include "ElectricityPanel.h"
#include "OxygenReadoutPanel.h"
#include "ServiceTool.h"
#include "StorageFurniture.h"
#include "WiringFault.h"
#include "ShipBuilder/ShipBlueprintRegistry.h"
#include "ShipBuilder/ShipBlueprintTypes.h"
#include "ShipBuilder/ShipBuilderDomainGlue.h"
#include "ShipBuilder/ShipBuilderGridConstants.h"
#include "ShipBuilder/ShipBuilderModulePreviewActor.h"
#include "ShipModule/ShipModuleCatalog.h"
#include "ShipModule/ShipModuleDefinition.h"
#include "ShipModule/ShipOxygenSubsystem.h"
#include "ShipModule/ShipPowerSubsystem.h"
#include "ShipModule/ShipWiringRun.h"
#include "Scenario/EngineerTrainingScenario.h"
#include "Scenario/ScenarioDefinition.h"
#include "Scenario/ScenarioDirector.h"
#include "SpaceshipCrewCharacter.h"
#include "SpaceshipCrewTrainingPlayerController.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/GameInstance.h"
#include "Engine/PointLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float FloorTopLocalZ = -184.0f;
	constexpr float CapsuleHalfHeight = 96.0f;

	template <typename T>
	T* FindOrNull(UWorld* World)
	{
		return World ? Cast<T>(UGameplayStatics::GetActorOfClass(World, T::StaticClass())) : nullptr;
	}

	void SpawnPointLamp(UWorld* World, const FVector& Location, float Intensity, float Attenuation)
	{
		APointLight* Lamp = World->SpawnActor<APointLight>(Location, FRotator::ZeroRotator);
		if (!Lamp)
		{
			return;
		}
		if (UPointLightComponent* Comp = Lamp->PointLightComponent)
		{
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->SetIntensity(Intensity);
			Comp->SetAttenuationRadius(Attenuation);
			Comp->SetCastShadows(false);
		}
	}

	/** Убрать ad-hoc hull, tech-bay, станции инженера и декоративный груз. */
	void DestroyLegacyTrainingGeometry(UWorld* World)
	{
		auto DestroyByTag = [World](FName Tag)
		{
			TArray<AActor*> Actors;
			UGameplayStatics::GetAllActorsWithTag(World, Tag, Actors);
			for (AActor* Actor : Actors)
			{
				if (Actor)
				{
					Actor->Destroy();
				}
			}
		};
		DestroyByTag(FName(TEXT("ET_TrainingHull")));
		DestroyByTag(FName(TEXT("ET_CollisionFloor")));

		TArray<UStaticMesh*> PropMeshes;
		auto Collect = [&PropMeshes](const TCHAR* Dir, const TCHAR* Name)
		{
			const FString Path = FString::Printf(TEXT("%s/%s.%s"), Dir, Name, Name);
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path))
			{
				PropMeshes.Add(Mesh);
			}
		};
		Collect(TEXT("/Game/Meshes/EngineerTraining"), TEXT("SM_TechBay_Interior_1x1x1"));
		Collect(TEXT("/Game/Meshes/EngineerTraining"), TEXT("SM_EnergyConsole"));
		Collect(TEXT("/Game/Meshes/EngineerTraining"), TEXT("SM_HullPanel_Damaged"));
		Collect(TEXT("/Game/Meshes/EngineerTraining"), TEXT("SM_HullPanel_Intact"));
		Collect(TEXT("/Game/Meshes/EngineerTraining"), TEXT("SM_RepairTorch"));
		Collect(TEXT("/Game/Meshes/TrainingShip"), TEXT("SM_Cargo_Pad"));
		for (int32 i = 0; i < 5; ++i)
		{
			Collect(TEXT("/Game/Meshes/TrainingShip"), *FString::Printf(TEXT("SM_Cargo_Crate_%d"), i));
		}

		TArray<AActor*> MeshActors;
		UGameplayStatics::GetAllActorsOfClass(World, AStaticMeshActor::StaticClass(), MeshActors);
		for (AActor* Actor : MeshActors)
		{
			AStaticMeshActor* SMA = Cast<AStaticMeshActor>(Actor);
			if (!SMA || !SMA->GetStaticMeshComponent())
			{
				continue;
			}
			UStaticMesh* Mesh = SMA->GetStaticMeshComponent()->GetStaticMesh();
			if (Mesh && PropMeshes.Contains(Mesh))
			{
				SMA->Destroy();
			}
		}
	}
}

ASpaceshipCrewTrainingGameMode::ASpaceshipCrewTrainingGameMode()
{
	DefaultPawnClass = ASpaceshipCrewCharacter::StaticClass();
	PlayerControllerClass = ASpaceshipCrewTrainingPlayerController::StaticClass();
	DemoPickupItemClass = TSoftClassPtr<AEquippableItem>(
		FSoftObjectPath(TEXT("/Game/Blueprints/Items/BP_RepairTorch.BP_RepairTorch_C")));
	TrainingBreachClass = TSoftClassPtr<AModuleDamage>(
		FSoftObjectPath(TEXT("/Game/Blueprints/Damage/BP_HullBreach.BP_HullBreach_C")));
}

void ASpaceshipCrewTrainingGameMode::InitGame(
	const FString& MapName,
	const FString& Options,
	FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	EnsureTrainingLayout();
}

AActor* ASpaceshipCrewTrainingGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (IsValid(TrainingPlayerStart))
	{
		return TrainingPlayerStart;
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

void ASpaceshipCrewTrainingGameMode::RestartPlayer(AController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);

	if (!NewPlayer)
	{
		return;
	}
	if (APawn* Pawn = NewPlayer->GetPawn())
	{
		const FTransform& Xform = TrainingSpawnTransform;
		Pawn->SetActorTransform(Xform, false, nullptr, ETeleportType::ResetPhysics);
		if (AController* C = Pawn->GetController())
		{
			C->SetControlRotation(Xform.Rotator());
		}
		UE_LOG(LogTemp, Log, TEXT("EngineerTraining: pawn on TrainingVessel at %s"),
			*Xform.GetLocation().ToString());
	}
}

void ASpaceshipCrewTrainingGameMode::SpawnDemoPickupNearStart()
{
	if (bDemoPickupSpawned)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	auto SpawnPickup = [this, World](UClass* ItemClass, const FVector& LocalOffset)
	{
		if (!ItemClass)
		{
			return;
		}
		const FVector SpawnLoc = TrainingSpawnTransform.GetLocation()
			+ TrainingSpawnTransform.GetRotation().RotateVector(LocalOffset);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AEquippableItem* Item = World->SpawnActor<AEquippableItem>(
				ItemClass, SpawnLoc, TrainingSpawnTransform.Rotator(), Params))
		{
			UE_LOG(LogTemp, Log, TEXT("EngineerTraining: spawned pickup %s at %s"),
				*Item->GetName(), *SpawnLoc.ToString());
		}
	};

	UClass* TorchClass = DemoPickupItemClass.LoadSynchronous();
	if (!TorchClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("EngineerTraining: demo pickup class missing (%s)"),
			*DemoPickupItemClass.ToString());
	}
	else if (AEquippableItem* Defaults = Cast<AEquippableItem>(TorchClass->GetDefaultObject()))
	{
		Defaults->ConfigureAsHeldRepairTool();
	}

	SpawnPickup(TorchClass, FVector(120.0f, 40.0f, 20.0f));
	UClass* ExtinguisherClass = LoadClass<AEquippableItem>(
		nullptr,
		TEXT("/Game/Blueprints/Items/BP_FireExtinguisher.BP_FireExtinguisher_C"));
	if (!ExtinguisherClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("EngineerTraining: BP_FireExtinguisher missing, using cylinder"));
		ExtinguisherClass = AFireExtinguisher::StaticClass();
	}
	SpawnPickup(ExtinguisherClass, FVector(70.0f, -80.0f, 40.0f));
	UClass* ServiceClass = LoadClass<AEquippableItem>(
		nullptr,
		TEXT("/Game/Blueprints/Items/BP_ServiceTool.BP_ServiceTool_C"));
	if (!ServiceClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("EngineerTraining: BP_ServiceTool missing, using cylinder"));
		ServiceClass = AServiceTool::StaticClass();
	}
	SpawnPickup(ServiceClass, FVector(70.0f, 90.0f, 40.0f));
	bDemoPickupSpawned = true;
}

bool ASpaceshipCrewTrainingGameMode::SpawnTrainingShipHull()
{
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	if (!GI)
	{
		UE_LOG(LogTemp, Error, TEXT("EngineerTraining: no GameInstance"));
		return false;
	}

	UShipBlueprintRegistry* Registry = GI->GetSubsystem<UShipBlueprintRegistry>();
	UShipModuleCatalog* Catalog = GI->GetSubsystem<UShipModuleCatalog>();
	if (!Registry || !Catalog)
	{
		UE_LOG(LogTemp, Error, TEXT("EngineerTraining: Registry/Catalog missing"));
		return false;
	}

	Registry->EnsureProjectCatalogFresh();

	FShipBlueprintDocument Document;
	FString LoadError;
	if (!Registry->LoadDocument(EShipBlueprintSource::Project, TrainingShipId, Document, LoadError))
	{
		UE_LOG(LogTemp, Error, TEXT("EngineerTraining: failed to load ship '%s': %s"),
			*TrainingShipId.ToString(), *LoadError);
		return false;
	}

	// Пока EngineeringBay_01 не импортирован — подмена на коридор 1×1 в той же ячейке.
	for (FShipBuilderPlacedModule& Placed : Document.ModuleLayout.PlacedModules)
	{
		if (Catalog->FindModuleById(Placed.ModuleId))
		{
			continue;
		}
		UE_LOG(LogTemp, Warning,
			TEXT("EngineerTraining: module '%s' missing — fallback Corridor_CustomPanels_01"),
			*Placed.ModuleId.ToString());
		Placed.ModuleId = FName(TEXT("Corridor_CustomPanels_01"));
	}
	for (FName& ModuleId : Document.ModuleLayout.ModuleIds)
	{
		if (!Catalog->FindModuleById(ModuleId))
		{
			ModuleId = FName(TEXT("Corridor_CustomPanels_01"));
		}
	}

	auto Resolve = [Catalog](FName ModuleId) -> const UShipModuleDefinition*
	{
		return Catalog->FindModuleById(ModuleId);
	};

	if (Document.ModuleLayout.Connections.Num() == 0 && Document.ModuleLayout.PlacedModules.Num() >= 2)
	{
		SpaceshipCrew_RebuildDraftConnectionsFromAdjacency(
			Document.ModuleLayout,
			Resolve,
			ShipBuilderGrid::PanelUnitXY,
			ShipBuilderGrid::PanelUnitZ);
	}

	TrainingHull = World->SpawnActor<AShipBuilderModulePreviewActor>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TrainingHull)
	{
		UE_LOG(LogTemp, Error, TEXT("EngineerTraining: failed to spawn hull actor"));
		return false;
	}

	TrainingHull->SetPreviewDamageEnabled(false);
	TrainingHull->RebuildFromDraft(Document.ModuleLayout, *Catalog);

	if (UShipOxygenSubsystem* Oxygen = World->GetSubsystem<UShipOxygenSubsystem>())
	{
		Oxygen->BindShip(Document.ModuleLayout, *Catalog, TrainingHull);
	}

	if (UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>())
	{
		Power->BindShip(Document.ModuleLayout, *Catalog, TrainingHull);
	}

	EngineeringModuleCenter = FVector(200.0f, 200.0f, 150.0f);
	EngineeringHalfExtent = FVector(400.0f, 400.0f, 200.0f);
	for (const FShipBuilderPlacedModule& Placed : Document.ModuleLayout.PlacedModules)
	{
		if (Placed.InstanceId != EngineeringModuleInstanceId)
		{
			continue;
		}
		if (const UShipModuleDefinition* Def = Catalog->FindModuleById(Placed.ModuleId))
		{
			const FShipBuilderModuleWorldPlacement Placement = SpaceshipCrew_BuildModuleWorldPlacement(
				Placed,
				*Def,
				ShipBuilderGrid::PanelUnitXY,
				ShipBuilderGrid::PanelUnitZ);
			EngineeringModuleCenter = Placement.Center;
			EngineeringHalfExtent = Placement.HalfExtent;
			const FRotator ModuleYaw(0.0f, static_cast<float>(Placement.YawStep) * 90.0f, 0.0f);
			EngineeringModuleTransform = FTransform(ModuleYaw, Placement.Center);
		}
		break;
	}

	// Пробоину и жгут ставит сценарий, не загрузка корпуса.
	SpawnReactorMachine(Document.ModuleLayout, *Catalog);
	SpawnReactorModePanel(Document.ModuleLayout, *Catalog);

	const float FloorWorldZ = EngineeringModuleCenter.Z + FloorTopLocalZ;
	TrainingSpawnTransform = FTransform(
		FRotator(0.0f, 180.0f, 0.0f),
		FVector(EngineeringModuleCenter.X, EngineeringModuleCenter.Y, FloorWorldZ + CapsuleHalfHeight));

	StartTrainingScenario(Document.ModuleLayout, *Catalog);

	UE_LOG(LogTemp, Log,
		TEXT("EngineerTraining: TrainingVessel spawned (%d modules), engineering center %s"),
		Document.ModuleLayout.PlacedModules.Num(),
		*EngineeringModuleCenter.ToString());
	return true;
}

void ASpaceshipCrewTrainingGameMode::StartTrainingScenario(
	const FShipBuilderDraftConfig& Draft,
	const UShipModuleCatalog& Catalog)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Урок живёт в коде. Сохранённый ассет не должен оставлять старые реплики.
	UScenarioDefinition* Scenario = NewObject<UScenarioDefinition>(this);
	UEngineerTrainingScenario::FillEngineerTraining(Scenario);
	UE_LOG(LogTemp, Log, TEXT("EngineerTraining: playing the built-in lesson"));

	if (UScenarioDirector* Director = World->GetSubsystem<UScenarioDirector>())
	{
		Director->Start(Scenario, Draft, Catalog, TrainingHull);
	}
}

void ASpaceshipCrewTrainingGameMode::SpawnReactorMachine(
	const FShipBuilderDraftConfig& Draft,
	const UShipModuleCatalog& Catalog)
{
	UWorld* World = GetWorld();
	if (!World || !TrainingHull)
	{
		return;
	}

	FName ReactorId = NAME_None;
	FTransform MachineTransform = FTransform::Identity;
	for (const FShipBuilderPlacedModule& Placed : Draft.PlacedModules)
	{
		const UShipModuleDefinition* Definition = Catalog.FindModuleById(Placed.ModuleId);
		if (!Definition || Definition->ModuleType != EShipModuleType::Reactor)
		{
			continue;
		}

		ReactorId = Placed.InstanceId;
		const FShipBuilderModuleWorldPlacement Placement = SpaceshipCrew_BuildModuleWorldPlacement(
			Placed,
			*Definition,
			ShipBuilderGrid::PanelUnitXY,
			ShipBuilderGrid::PanelUnitZ);
		const FRotator ModuleYaw(0.0f, static_cast<float>(Placement.YawStep) * 90.0f, 0.0f);
		const FTransform ModuleTransform(ModuleYaw, Placement.Center);
		// Совпадает с SM_Reactor_Machine в part_placements.json: машина у левой стены, не в центре.
		const FVector MachineLocal(30.0f, -221.0f, -59.5f);
		MachineTransform = FTransform(ModuleYaw, ModuleTransform.TransformPosition(MachineLocal));
		break;
	}
	if (ReactorId.IsNone())
	{
		return;
	}

	UInstancedStaticMeshComponent* MachineMesh = nullptr;
	if (TrainingHull)
	{
		TArray<UInstancedStaticMeshComponent*> Meshes;
		TrainingHull->GetComponents(Meshes);
		for (UInstancedStaticMeshComponent* Mesh : Meshes)
		{
			const UStaticMesh* StaticMesh = Mesh ? Mesh->GetStaticMesh() : nullptr;
			if (!StaticMesh || !StaticMesh->GetName().Contains(TEXT("Reactor_Machine")) || Mesh->GetInstanceCount() < 1)
			{
				continue;
			}
			FTransform InstanceTransform;
			Mesh->GetInstanceTransform(0, InstanceTransform, true);
			MachineTransform = InstanceTransform;
			MachineMesh = Mesh;
			break;
		}
	}

	FActorSpawnParameters Params;
	Params.Owner = TrainingHull;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AReactorMachine* Machine = World->SpawnActorDeferred<AReactorMachine>(
		AReactorMachine::StaticClass(),
		MachineTransform,
		TrainingHull,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Machine)
	{
		UE_LOG(LogTemp, Warning, TEXT("EngineerTraining: failed to spawn reactor machine markers"));
		return;
	}

	Machine->Configure(ReactorId, MachineMesh);
	UGameplayStatics::FinishSpawningActor(Machine, MachineTransform);
	Machine->AttachToActor(TrainingHull, FAttachmentTransformRules::KeepWorldTransform);
	UE_LOG(LogTemp, Log, TEXT("EngineerTraining: reactor machine markers at %s in %s"),
		*MachineTransform.GetLocation().ToString(),
		*ReactorId.ToString());
}

void ASpaceshipCrewTrainingGameMode::SpawnReactorModePanel(
	const FShipBuilderDraftConfig& Draft,
	const UShipModuleCatalog& Catalog)
{
	UWorld* World = GetWorld();
	if (!World || !TrainingHull)
	{
		return;
	}

	FTransform ModuleTransform = FTransform::Identity;
	bool bFound = false;
	for (const FShipBuilderPlacedModule& Placed : Draft.PlacedModules)
	{
		const UShipModuleDefinition* Definition = Catalog.FindModuleById(Placed.ModuleId);
		if (!Definition || Definition->ModuleType != EShipModuleType::Reactor)
		{
			continue;
		}

		const FShipBuilderModuleWorldPlacement Placement = SpaceshipCrew_BuildModuleWorldPlacement(
			Placed,
			*Definition,
			ShipBuilderGrid::PanelUnitXY,
			ShipBuilderGrid::PanelUnitZ);
		const FRotator ModuleYaw(0.0f, static_cast<float>(Placement.YawStep) * 90.0f, 0.0f);
		ModuleTransform = FTransform(ModuleYaw, Placement.Center);
		bFound = true;
		break;
	}
	if (!bFound)
	{
		return;
	}

	// Экран на консоли машины: центр штатной пластины, лицом в проход.
	const FTransform LocalPanel(FRotator(0.0f, 180.0f, 0.0f), FVector(30.0f, -106.5f, -100.0f));
	const FTransform WorldPanel = LocalPanel * ModuleTransform;

	for (TActorIterator<AReactorModePanel> It(World); It; ++It)
	{
		const FVector Local = ModuleTransform.InverseTransformPosition(It->GetActorLocation());
		if (FMath::Abs(Local.X) < 450.0f && FMath::Abs(Local.Y) < 450.0f && FMath::Abs(Local.Z) < 250.0f)
		{
			It->SetActorTransform(WorldPanel);
			return;
		}
	}

	FActorSpawnParameters Params;
	Params.Owner = TrainingHull;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AReactorModePanel* Panel = World->SpawnActor<AReactorModePanel>(
		AReactorModePanel::StaticClass(),
		WorldPanel,
		Params);
	if (!Panel)
	{
		UE_LOG(LogTemp, Warning, TEXT("EngineerTraining: failed to spawn reactor mode panel"));
		return;
	}

	Panel->AttachToActor(TrainingHull, FAttachmentTransformRules::KeepWorldTransform);
	UE_LOG(LogTemp, Log, TEXT("EngineerTraining: reactor mode panel at %s"),
		*WorldPanel.GetLocation().ToString());
}

void ASpaceshipCrewTrainingGameMode::SpawnTrainingBreach(
	const FVector& ModuleCenter,
	const FVector& ModuleHalfExtent)
{
	UWorld* World = GetWorld();
	if (!World || !TrainingHull)
	{
		return;
	}

	UClass* BreachClass = TrainingBreachClass.LoadSynchronous();
	if (!BreachClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("EngineerTraining: hull breach blueprint missing (%s), using AHullBreach"),
			*TrainingBreachClass.ToString());
		BreachClass = AHullBreach::StaticClass();
	}

	// Правая стена коридора глухая (двери на Front/Back). Пластина 20 см, центр на 10 см от края клетки.
	// Дыра на внутренней грани, на 3 см в комнату, примерно на уровне груди.
	const float InnerFaceY = ModuleHalfExtent.Y - 20.0f;
	const FVector Location(
		ModuleCenter.X - 90.0f,
		ModuleCenter.Y + InnerFaceY - 3.0f,
		ModuleCenter.Z - 30.0f);
	const FTransform SpawnTransform(FRotator::ZeroRotator, Location);

	FActorSpawnParameters Params;
	Params.Owner = TrainingHull;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AModuleDamage* Breach = World->SpawnActorDeferred<AModuleDamage>(
		BreachClass,
		SpawnTransform,
		TrainingHull,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Breach)
	{
		UE_LOG(LogTemp, Warning, TEXT("EngineerTraining: failed to spawn hull breach"));
		return;
	}

	Breach->Configure(EngineeringModuleInstanceId, 5);
	UGameplayStatics::FinishSpawningActor(Breach, SpawnTransform);
	Breach->AttachToActor(TrainingHull, FAttachmentTransformRules::KeepWorldTransform);
	UE_LOG(LogTemp, Log, TEXT("EngineerTraining: hull breach severity 5 at %s in %s"),
		*Location.ToString(),
		*EngineeringModuleInstanceId.ToString());
}

void ASpaceshipCrewTrainingGameMode::SpawnTrainingWiringFault(
	const FVector& ModuleCenter,
	const FVector& ModuleHalfExtent)
{
	UWorld* World = GetWorld();
	if (!World || !TrainingHull)
	{
		return;
	}

	// Левая стена — дверь в реактор. Высота общая для всех модулей: горизонталь над дверью.
	const FTransform SpawnTransform = ShipWiringRun::MakeRunOnFace(
		ModuleCenter,
		ModuleHalfExtent,
		ShipWiringRun::EFace::Left);

	FActorSpawnParameters Params;
	Params.Owner = TrainingHull;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWiringFault* Fault = World->SpawnActorDeferred<AWiringFault>(
		AWiringFault::StaticClass(),
		SpawnTransform,
		TrainingHull,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Fault)
	{
		UE_LOG(LogTemp, Warning, TEXT("EngineerTraining: failed to spawn wiring fault"));
		return;
	}

	Fault->Configure(EngineeringModuleInstanceId);

	// Обесточить до первого кадра жгута: метка остаётся, искры не зажигаются.
	if (UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>())
	{
		Power->TryToggleModulePower(EngineeringModuleInstanceId);
	}

	UGameplayStatics::FinishSpawningActor(Fault, SpawnTransform);
	Fault->AttachToActor(TrainingHull, FAttachmentTransformRules::KeepWorldTransform);

	if (UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>())
	{
		Power->SetWiringBroken(EngineeringModuleInstanceId, true);
	}

	UE_LOG(LogTemp, Log, TEXT("EngineerTraining: torn harness at %s in %s, compartment unpowered"),
		*SpawnTransform.GetLocation().ToString(),
		*EngineeringModuleInstanceId.ToString());
}

void ASpaceshipCrewTrainingGameMode::MoveEngineeringConsoleToWall()
{
	UWorld* World = GetWorld();
	if (!World || !TrainingHull)
	{
		return;
	}

	// Авторский пульт стоит в комнате (центр Y=-180). Левая стена глухая, внутренняя грань Y=-380.
	// Корпус пульта 120 см в глубину, так что сдвиг на 140 см ставит заднюю грань к стене.
	const FVector LocalDelta(0.0f, -140.0f, 0.0f);
	const FVector WorldDelta = EngineeringModuleTransform.TransformVector(LocalDelta);

	TArray<UInstancedStaticMeshComponent*> Meshes;
	TrainingHull->GetComponents(Meshes);
	for (UInstancedStaticMeshComponent* Mesh : Meshes)
	{
		const UStaticMesh* StaticMesh = Mesh ? Mesh->GetStaticMesh() : nullptr;
		if (!StaticMesh || !StaticMesh->GetName().Contains(TEXT("Console")))
		{
			continue;
		}
		for (int32 Index = 0; Index < Mesh->GetInstanceCount(); ++Index)
		{
			FTransform InstanceTransform;
			if (!Mesh->GetInstanceTransform(Index, InstanceTransform, true))
			{
				continue;
			}
			const FVector Local = EngineeringModuleTransform.InverseTransformPosition(
				InstanceTransform.GetLocation());
			if (FMath::Abs(Local.X - 160.0f) > 80.0f || FMath::Abs(Local.Y + 180.0f) > 40.0f)
			{
				continue;
			}
			InstanceTransform.AddToTranslation(WorldDelta);
			Mesh->UpdateInstanceTransform(Index, InstanceTransform, true, true, true);
		}
	}

	auto ShiftScreen = [this, WorldDelta](AActor* Actor)
	{
		const FVector Local = EngineeringModuleTransform.InverseTransformPosition(Actor->GetActorLocation());
		if (FMath::Abs(Local.Y + 112.0f) > 40.0f || FMath::Abs(Local.X) > 450.0f)
		{
			return;
		}
		Actor->AddActorWorldOffset(WorldDelta);
	};

	for (TActorIterator<AElectricityPanel> It(World); It; ++It)
	{
		ShiftScreen(*It);
	}
	for (TActorIterator<AOxygenReadoutPanel> It(World); It; ++It)
	{
		ShiftScreen(*It);
	}
}

void ASpaceshipCrewTrainingGameMode::SpawnStorageCabinet()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Передняя стена глухая (дверь в коридор — справа). Створка смотрит в комнату.
	// Зад корпуса на −24 см. При yaw 180 он смотрит в стену, поэтому центр чуть отступает.
	const FVector Local(348.0f, 160.0f, FloorTopLocalZ);
	const FVector Location = EngineeringModuleTransform.TransformPosition(Local);
	const FRotator Rotation = (EngineeringModuleTransform.Rotator() + FRotator(0.0f, 180.0f, 0.0f));

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AStorageFurniture* Cabinet = World->SpawnActor<AStorageFurniture>(Location, Rotation, Params))
	{
		UE_LOG(LogTemp, Log, TEXT("EngineerTraining: storage cabinet at %s"), *Location.ToString());
	}
}

void ASpaceshipCrewTrainingGameMode::PlaceTrainingPropsAround(const FVector& EngineeringCenter)
{
	UE_LOG(LogTemp, Log,
		TEXT("EngineerTraining: equipment comes from module placements (center=%s)"),
		*EngineeringCenter.ToString());
}

void ASpaceshipCrewTrainingGameMode::EnsureTrainingLayout()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	DestroyLegacyTrainingGeometry(World);

	if (!FindOrNull<ASkyAtmosphere>(World))
	{
		World->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
	}

	ADirectionalLight* Sun = FindOrNull<ADirectionalLight>(World);
	if (!Sun)
	{
		Sun = World->SpawnActor<ADirectionalLight>(
			FVector(0.0f, 0.0f, 800.0f), FRotator(-40.0f, 30.0f, 0.0f));
	}
	if (Sun)
	{
		if (UDirectionalLightComponent* SunComp = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			SunComp->SetMobility(EComponentMobility::Movable);
			SunComp->SetIntensity(12.0f);
			SunComp->SetCastShadows(false);
		}
	}

	ASkyLight* Sky = FindOrNull<ASkyLight>(World);
	if (!Sky)
	{
		Sky = World->SpawnActor<ASkyLight>(FVector(0.0f, 0.0f, 600.0f), FRotator::ZeroRotator);
	}
	if (Sky)
	{
		if (USkyLightComponent* SkyComp = Cast<USkyLightComponent>(Sky->GetLightComponent()))
		{
			SkyComp->SetMobility(EComponentMobility::Movable);
			SkyComp->SetIntensity(1.2f);
			SkyComp->SetRealTimeCaptureEnabled(true);
		}
	}

	const bool bShipOk = SpawnTrainingShipHull();
	if (!bShipOk)
	{
		UE_LOG(LogTemp, Error, TEXT("EngineerTraining: TrainingVessel unavailable — check Content/Data/Ships and Corridor_CustomPanels_01"));
		TrainingSpawnTransform = FTransform(FRotator(0.0f, 180.0f, 0.0f), FVector(200.0f, 200.0f, 100.0f));
		EngineeringModuleCenter = FVector(200.0f, 200.0f, 150.0f);
		EngineeringModuleTransform = FTransform(EngineeringModuleCenter);
	}
	else
	{
		MoveEngineeringConsoleToWall();
	}

	SpawnStorageCabinet();

	if (!bShipOk && !FindOrNull<APointLight>(World))
	{
		SpawnPointLamp(World, EngineeringModuleCenter + FVector(0.0f, 0.0f, 40.0f), 16000.0f, 1400.0f);
		SpawnPointLamp(World, EngineeringModuleCenter + FVector(-200.0f, 0.0f, 20.0f), 10000.0f, 1200.0f);
	}

	{
		TArray<AActor*> ExistingStarts;
		UGameplayStatics::GetAllActorsOfClass(World, APlayerStart::StaticClass(), ExistingStarts);
		APlayerStart* Chosen = nullptr;
		for (AActor* StartActor : ExistingStarts)
		{
			if (APlayerStart* PS = Cast<APlayerStart>(StartActor))
			{
				if (!Chosen)
				{
					Chosen = PS;
				}
				PS->SetActorTransform(TrainingSpawnTransform, false, nullptr, ETeleportType::ResetPhysics);
			}
		}
		if (!Chosen)
		{
			Chosen = World->SpawnActor<APlayerStart>(
				TrainingSpawnTransform.GetLocation(),
				TrainingSpawnTransform.Rotator());
		}
		TrainingPlayerStart = Chosen;
	}

	PlaceTrainingPropsAround(EngineeringModuleCenter);
}
