#include "ScenarioFact.h"

#include "EngineUtils.h"
#include "EquippableItem.h"
#include "FireExtinguisher.h"
#include "Kismet/GameplayStatics.h"
#include "ModuleDamage.h"
#include "ScenarioDirector.h"
#include "ServiceTool.h"
#include "StorageFurniture.h"
#include "ShipModule/ShipPowerSubsystem.h"
#include "ShipModule/ShipWiringRun.h"
#include "WiringFault.h"

namespace
{
	ShipWiringRun::EFace WorldFace(const EScenarioFace Face, const int32 YawStep)
	{
		FVector Local = FVector::ForwardVector;
		switch (Face)
		{
		case EScenarioFace::Back:
			Local = -FVector::ForwardVector;
			break;
		case EScenarioFace::Left:
			Local = -FVector::RightVector;
			break;
		case EScenarioFace::Right:
			Local = FVector::RightVector;
			break;
		case EScenarioFace::Front:
		default:
			break;
		}
		const FVector World = FRotator(0.0f, static_cast<float>(YawStep) * 90.0f, 0.0f).RotateVector(Local);
		if (FMath::Abs(World.X) >= FMath::Abs(World.Y))
		{
			return World.X >= 0.0f ? ShipWiringRun::EFace::Front : ShipWiringRun::EFace::Back;
		}
		return World.Y >= 0.0f ? ShipWiringRun::EFace::Right : ShipWiringRun::EFace::Left;
	}

	bool FindPlacement(UWorld* World, const FName ModuleId, FShipBuilderModuleWorldPlacement& OutPlacement)
	{
		const UScenarioDirector* Director = World ? World->GetSubsystem<UScenarioDirector>() : nullptr;
		return Director && Director->GetPlacement(ModuleId, OutPlacement);
	}

	bool ModuleHasBreach(UWorld* World, const FName ModuleId)
	{
		if (!World)
		{
			return false;
		}
		for (TActorIterator<AModuleDamage> It(World); It; ++It)
		{
			if (It->GetModuleInstanceId() == ModuleId && It->GetSeverity() > 0)
			{
				return true;
			}
		}
		return false;
	}
}

void UScenarioFact::TickFact(UWorld* World, const float DeltaSeconds)
{
	if (!bApplied)
	{
		Apply(World, DeltaSeconds);
	}
}

void UScenarioFact::Apply(UWorld* World, float DeltaSeconds)
{
	(void)World;
	(void)DeltaSeconds;
	bApplied = true;
}

void UScenarioFact_Breach::Apply(UWorld* World, float DeltaSeconds)
{
	(void)DeltaSeconds;
	if (!World || ModuleId.IsNone() || ModuleHasBreach(World, ModuleId))
	{
		if (ModuleHasBreach(World, ModuleId))
		{
			bApplied = true;
		}
		return;
	}

	UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>();
	if (bWaitForReactorShutdown && (!Power || Power->GetMode() != FPowerGridSimulation::EMode::Shutdown))
	{
		return;
	}

	FShipBuilderModuleWorldPlacement Placement;
	if (!FindPlacement(World, ModuleId, Placement))
	{
		return;
	}

	UScenarioDirector* Director = World->GetSubsystem<UScenarioDirector>();
	AActor* Hull = Director ? Director->GetHull() : nullptr;
	const FTransform Harness = ShipWiringRun::MakeRunOnFace(
		Placement.Center,
		Placement.HalfExtent,
		WorldFace(Face, Placement.YawStep));
	// Keep the harness yaw. Its local −Y points into the room, and the repair
	// volume sits on that side. Identity rotation puts the volume outside the
	// left wall, so the torch trace hits the plate and never the breach.
	const FVector Location(Harness.GetLocation().X, Harness.GetLocation().Y, Placement.Center.Z - 30.0f);
	const FTransform SpawnTransform(Harness.GetRotation(), Location);

	UClass* BreachClass = LoadClass<AModuleDamage>(
		nullptr,
		TEXT("/Game/Blueprints/Damage/BP_HullBreach.BP_HullBreach_C"));
	if (!BreachClass)
	{
		BreachClass = AHullBreach::StaticClass();
	}

	FActorSpawnParameters Params;
	Params.Owner = Hull;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AModuleDamage* Breach = World->SpawnActorDeferred<AModuleDamage>(
		BreachClass,
		SpawnTransform,
		Hull,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Breach)
	{
		return;
	}

	Breach->Configure(ModuleId, Severity);
	UGameplayStatics::FinishSpawningActor(Breach, SpawnTransform);
	if (Hull)
	{
		Breach->AttachToActor(Hull, FAttachmentTransformRules::KeepWorldTransform);
	}
	bApplied = true;
	UE_LOG(LogTemp, Log, TEXT("Scenario: breach %d on %s"), Severity, *ModuleId.ToString());
}

void UScenarioFact_WiringFault::Apply(UWorld* World, float DeltaSeconds)
{
	(void)DeltaSeconds;
	if (!World || ModuleId.IsNone())
	{
		return;
	}
	for (TActorIterator<AWiringFault> It(World); It; ++It)
	{
		if (It->GetModuleInstanceId() == ModuleId)
		{
			bApplied = true;
			return;
		}
	}

	FShipBuilderModuleWorldPlacement Placement;
	if (!FindPlacement(World, ModuleId, Placement))
	{
		return;
	}

	UScenarioDirector* Director = World->GetSubsystem<UScenarioDirector>();
	AActor* Hull = Director ? Director->GetHull() : nullptr;
	const FTransform SpawnTransform = ShipWiringRun::MakeRunOnFace(
		Placement.Center,
		Placement.HalfExtent,
		WorldFace(Face, Placement.YawStep));

	FActorSpawnParameters Params;
	Params.Owner = Hull;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWiringFault* Fault = World->SpawnActorDeferred<AWiringFault>(
		AWiringFault::StaticClass(),
		SpawnTransform,
		Hull,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Fault)
	{
		return;
	}

	Fault->Configure(ModuleId);
	UGameplayStatics::FinishSpawningActor(Fault, SpawnTransform);
	if (Hull)
	{
		Fault->AttachToActor(Hull, FAttachmentTransformRules::KeepWorldTransform);
	}
	bApplied = true;
	UE_LOG(LogTemp, Log, TEXT("Scenario: wiring fault in %s"), *ModuleId.ToString());
}

void UScenarioFact_ReactorIntegrity::Apply(UWorld* World, const float DeltaSeconds)
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound())
	{
		return;
	}

	if (!bHoldingZero)
	{
		bHoldingZero = true;
		if (HoldAtZeroSeconds > 0.0f)
		{
			Power->SetReactorIntegrity(0.0f);
			return;
		}
		Power->SetReactorIntegrity(Integrity);
		bApplied = true;
		return;
	}

	HeldSeconds += DeltaSeconds;
	if (HeldSeconds >= HoldAtZeroSeconds)
	{
		Power->SetReactorIntegrity(Integrity);
		bApplied = true;
	}
}

void UScenarioFact_ModulePower::Apply(UWorld* World, float DeltaSeconds)
{
	(void)DeltaSeconds;
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound() || ModuleId.IsNone())
	{
		return;
	}

	TArray<FShipPowerModuleView> Modules;
	Power->GetModules(Modules);
	for (const FShipPowerModuleView& Module : Modules)
	{
		if (Module.InstanceId != ModuleId)
		{
			continue;
		}
		if (Module.bPowered != bPowered)
		{
			Power->TryToggleModulePower(ModuleId);
		}
		bApplied = true;
		return;
	}
}

void UScenarioFact_EngineerTools::Apply(UWorld* World, float DeltaSeconds)
{
	(void)DeltaSeconds;
	if (!World)
	{
		return;
	}

	AStorageFurniture* Cabinet = nullptr;
	for (TActorIterator<AStorageFurniture> It(World); It; ++It)
	{
		Cabinet = *It;
		break;
	}
	if (!Cabinet)
	{
		return;
	}

	struct FToolStock
	{
		const TCHAR* Path;
		UClass* Fallback;
		bool bTorch = false;
	};
	const FToolStock Items[] = {
		{TEXT("/Game/Blueprints/Items/BP_RepairTorch.BP_RepairTorch_C"), nullptr, true},
		{TEXT("/Game/Blueprints/Items/BP_FireExtinguisher.BP_FireExtinguisher_C"), AFireExtinguisher::StaticClass(), false},
		{TEXT("/Game/Blueprints/Items/BP_ServiceTool.BP_ServiceTool_C"), AServiceTool::StaticClass(), false}
	};

	for (const FToolStock& Item : Items)
	{
		UClass* ItemClass = LoadClass<AEquippableItem>(nullptr, Item.Path);
		if (!ItemClass)
		{
			ItemClass = Item.Fallback;
		}
		if (!ItemClass || ItemClass->HasAnyClassFlags(CLASS_Abstract))
		{
			UE_LOG(LogTemp, Warning, TEXT("Scenario: tool class missing (%s)"), Item.Path);
			continue;
		}
		if (Item.bTorch)
		{
			if (AEquippableItem* Defaults = Cast<AEquippableItem>(ItemClass->GetDefaultObject()))
			{
				Defaults->ConfigureAsHeldRepairTool();
			}
		}
		if (!Cabinet->StoreItem(ItemClass))
		{
			UE_LOG(LogTemp, Warning, TEXT("Scenario: cabinet rejected %s"), *ItemClass->GetName());
		}
	}
	bApplied = true;
}
