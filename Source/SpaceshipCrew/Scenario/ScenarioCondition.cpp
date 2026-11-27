#include "ScenarioCondition.h"

#include "EngineUtils.h"
#include "EquippableItem.h"
#include "FireExtinguisher.h"
#include "GameFramework/PlayerController.h"
#include "InventoryComponent.h"
#include "ModuleDamage.h"
#include "ModuleDoor.h"
#include "ScenarioDirector.h"
#include "ServiceTool.h"
#include "ShipModule/ShipOxygenSubsystem.h"
#include "ShipModule/ShipPowerSubsystem.h"
#include "SpaceshipCrewCharacter.h"

namespace
{
	FPowerGridSimulation::EMode ToSim(const EScenarioReactorMode Mode)
	{
		switch (Mode)
		{
		case EScenarioReactorMode::Idle:
			return FPowerGridSimulation::EMode::Idle;
		case EScenarioReactorMode::Boost:
			return FPowerGridSimulation::EMode::Boost;
		case EScenarioReactorMode::Overload:
			return FPowerGridSimulation::EMode::Overload;
		case EScenarioReactorMode::Shutdown:
			return FPowerGridSimulation::EMode::Shutdown;
		case EScenarioReactorMode::Nominal:
		default:
			return FPowerGridSimulation::EMode::Nominal;
		}
	}

	const TCHAR* ModeName(const EScenarioReactorMode Mode)
	{
		switch (Mode)
		{
		case EScenarioReactorMode::Idle:
			return TEXT("холостой");
		case EScenarioReactorMode::Boost:
			return TEXT("форсаж");
		case EScenarioReactorMode::Overload:
			return TEXT("перегрузка");
		case EScenarioReactorMode::Shutdown:
			return TEXT("останов");
		case EScenarioReactorMode::Nominal:
		default:
			return TEXT("номинал");
		}
	}

	bool FindPowered(UShipPowerSubsystem* Power, const FName ModuleId, bool& bOutPowered)
	{
		if (!Power)
		{
			return false;
		}
		TArray<FShipPowerModuleView> Modules;
		Power->GetModules(Modules);
		for (const FShipPowerModuleView& Module : Modules)
		{
			if (Module.InstanceId == ModuleId)
			{
				bOutPowered = Module.bPowered;
				return true;
			}
		}
		return false;
	}

	APawn* PlayerPawn(UWorld* World)
	{
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		return Controller ? Controller->GetPawn() : nullptr;
	}

	bool PawnUses(UWorld* World, const TSubclassOf<AUsableEquipment> EquipmentClass)
	{
		const APawn* Pawn = PlayerPawn(World);
		if (!World || !Pawn || !EquipmentClass)
		{
			return false;
		}
		for (TActorIterator<AUsableEquipment> It(World); It; ++It)
		{
			if (It->IsInUseBy(Pawn) && It->IsA(EquipmentClass))
			{
				return true;
			}
		}
		return false;
	}

	bool DoorOpenBetween(UWorld* World, const FName ModuleA, const FName ModuleB)
	{
		if (!World || ModuleA.IsNone() || ModuleB.IsNone())
		{
			return false;
		}
		for (TActorIterator<AModuleDoor> It(World); It; ++It)
		{
			const FName A = It->GetOxygenModuleA();
			const FName B = It->GetOxygenModuleB();
			const bool bPair = (A == ModuleA && B == ModuleB) || (A == ModuleB && B == ModuleA);
			if (bPair)
			{
				return It->IsOxygenLinkOpen();
			}
		}
		return false;
	}

	bool InventoryHasTools(const UInventoryComponent* Inventory)
	{
		if (!Inventory)
		{
			return false;
		}
		bool bTorch = false;
		bool bExtinguisher = false;
		bool bService = false;
		for (const FInventoryEntry& Entry : Inventory->GetSlots())
		{
			UClass* ItemClass = Entry.ItemClass.Get();
			if (!ItemClass)
			{
				continue;
			}
			if (ItemClass->IsChildOf(AFireExtinguisher::StaticClass()))
			{
				bExtinguisher = true;
			}
			if (ItemClass->IsChildOf(AServiceTool::StaticClass()))
			{
				bService = true;
			}
			if (const AEquippableItem* Defaults = Cast<AEquippableItem>(ItemClass->GetDefaultObject()))
			{
				bTorch |= Defaults->bRepairsModuleDamage;
			}
		}
		return bTorch && bExtinguisher && bService;
	}

	FString ModuleLabel(UWorld* World, const FName ModuleId)
	{
		if (UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr)
		{
			TArray<FShipPowerModuleView> Modules;
			Power->GetModules(Modules);
			for (const FShipPowerModuleView& Module : Modules)
			{
				if (Module.InstanceId == ModuleId && !Module.DisplayName.IsEmpty())
				{
					return Module.DisplayName.ToString();
				}
			}
		}
		return TEXT("отсек");
	}

	FString EquipmentLabel(const TSubclassOf<AUsableEquipment> EquipmentClass)
	{
		if (const AUsableEquipment* Defaults = EquipmentClass ? EquipmentClass->GetDefaultObject<AUsableEquipment>() : nullptr)
		{
			if (!Defaults->DisplayName.IsEmpty())
			{
				return Defaults->DisplayName.ToString();
			}
		}
		return TEXT("пульт");
	}
}

bool UScenarioCondition::IsTrue(UWorld* World)
{
	(void)World;
	return false;
}

FText UScenarioCondition::GetStatus(UWorld* World) const
{
	(void)World;
	return FText::GetEmpty();
}

bool UScenarioCondition_Confirm::IsTrue(UWorld* World)
{
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	return Controller && Controller->WasInputKeyJustPressed(EKeys::Enter);
}

FText UScenarioCondition_Confirm::GetStatus(UWorld* World) const
{
	(void)World;
	return NSLOCTEXT("SpaceshipCrew", "ScenarioConfirm", "Enter — дальше");
}

bool UScenarioCondition_UsingEquipment::IsTrue(UWorld* World)
{
	return PawnUses(World, EquipmentClass);
}

FText UScenarioCondition_UsingEquipment::GetStatus(UWorld* World) const
{
	(void)World;
	const FString Name = EquipmentLabel(EquipmentClass);
	return FText::FromString(FString::Printf(TEXT("Займи «%s»"), *Name));
}

bool UScenarioCondition_InsideModule::IsTrue(UWorld* World)
{
	const APawn* Pawn = PlayerPawn(World);
	const UScenarioDirector* Director = World ? World->GetSubsystem<UScenarioDirector>() : nullptr;
	FShipBuilderModuleWorldPlacement Placement;
	if (!Pawn || !Director || !Director->GetPlacement(ModuleId, Placement))
	{
		return false;
	}
	const FVector Delta = (Pawn->GetActorLocation() - Placement.Center).GetAbs();
	return Delta.X <= Placement.HalfExtent.X
		&& Delta.Y <= Placement.HalfExtent.Y
		&& Delta.Z <= Placement.HalfExtent.Z + 50.0f;
}

FText UScenarioCondition_InsideModule::GetStatus(UWorld* World) const
{
	return FText::FromString(FString::Printf(TEXT("Дойди до «%s»"), *ModuleLabel(World, ModuleId)));
}

bool UScenarioCondition_PowerCycled::IsTrue(UWorld* World)
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	bool bPowered = false;
	if (!FindPowered(Power, ModuleId, bPowered))
	{
		return false;
	}
	if (!bPowered)
	{
		bSawOff = true;
	}
	return bSawOff && bPowered;
}

FText UScenarioCondition_PowerCycled::GetStatus(UWorld* World) const
{
	const FString Name = ModuleLabel(World, ModuleId);
	return bSawOff
		? FText::FromString(FString::Printf(TEXT("Включи отсек «%s»"), *Name))
		: FText::FromString(FString::Printf(TEXT("Сними питание отсека «%s»"), *Name));
}

bool UScenarioCondition_ReactorMode::IsTrue(UWorld* World)
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound())
	{
		return false;
	}
	const FPowerGridSimulation::EMode Mode = Power->GetMode();
	if (bRequirePrior && Mode == ToSim(Prior))
	{
		bSawPrior = true;
	}
	if (bRejectWhileReactorOnFire && Power->IsReactorOnFire())
	{
		return false;
	}
	return (!bRequirePrior || bSawPrior) && Mode == ToSim(Target);
}

FText UScenarioCondition_ReactorMode::GetStatus(UWorld* World) const
{
	(void)World;
	if (bRequirePrior && !bSawPrior)
	{
		return FText::FromString(FString::Printf(TEXT("Включи %s"), ModeName(Prior)));
	}
	return FText::FromString(FString::Printf(TEXT("Верни %s"), ModeName(Target)));
}

bool UScenarioCondition_EngineerTools::IsTrue(UWorld* World)
{
	const ASpaceshipCrewCharacter* Crew = Cast<ASpaceshipCrewCharacter>(PlayerPawn(World));
	return Crew && InventoryHasTools(Crew->GetInventory());
}

FText UScenarioCondition_EngineerTools::GetStatus(UWorld* World) const
{
	(void)World;
	return NSLOCTEXT("SpaceshipCrew", "ScenarioTools", "Забери из шкафа горелку, огнетушитель и сервисный инструмент");
}

bool UScenarioCondition_ModuleIsolated::IsTrue(UWorld* World)
{
	UShipOxygenSubsystem* Oxygen = World ? World->GetSubsystem<UShipOxygenSubsystem>() : nullptr;
	if (!Oxygen || !Oxygen->IsBound() || ModuleId.IsNone())
	{
		return false;
	}

	TArray<FShipOxygenModuleView> Modules;
	Oxygen->GetSchematic(Modules);
	for (const FShipOxygenModuleView& Module : Modules)
	{
		if (Module.InstanceId == ModuleId)
		{
			return Module.bIsolated;
		}
	}
	return false;
}

FText UScenarioCondition_ModuleIsolated::GetStatus(UWorld* World) const
{
	return FText::FromString(FString::Printf(
		TEXT("Закрой двери «%s»"),
		*ModuleLabel(World, ModuleId)));
}

bool UScenarioCondition_BreachSeverity::IsTrue(UWorld* World)
{
	if (!World || ModuleId.IsNone())
	{
		return false;
	}
	int32 Worst = 0;
	bool bFound = false;
	for (TActorIterator<AModuleDamage> It(World); It; ++It)
	{
		if (It->GetModuleInstanceId() != ModuleId)
		{
			continue;
		}
		bFound = true;
		Worst = FMath::Max(Worst, It->GetSeverity());
	}
	return !bFound || Worst <= MaxSeverity;
}

FText UScenarioCondition_BreachSeverity::GetStatus(UWorld* World) const
{
	const FString Name = ModuleLabel(World, ModuleId);
	if (MaxSeverity <= 0)
	{
		return FText::FromString(FString::Printf(TEXT("Заделай пробоину в «%s»"), *Name));
	}
	return FText::FromString(FString::Printf(
		TEXT("Заделай пробоину в «%s» до ступени %d"),
		*Name,
		MaxSeverity));
}

bool UScenarioCondition_WiringQuieted::IsTrue(UWorld* World)
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	bool bPowered = true;
	if (!Power || !FindPowered(Power, ModuleId, bPowered))
	{
		return false;
	}
	return Power->IsWiringBroken(ModuleId)
		&& !Power->IsSparking(ModuleId)
		&& !Power->IsModuleOnFire(ModuleId)
		&& !bPowered;
}

FText UScenarioCondition_WiringQuieted::GetStatus(UWorld* World) const
{
	return FText::FromString(FString::Printf(
		TEXT("Сними питание отсека «%s», пока жгут искрит"),
		*ModuleLabel(World, ModuleId)));
}

bool UScenarioCondition_ModuleOnFire::IsTrue(UWorld* World)
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	return Power && Power->IsModuleOnFire(ModuleId);
}

FText UScenarioCondition_ModuleOnFire::GetStatus(UWorld* World) const
{
	return FText::FromString(FString::Printf(TEXT("Пожар в «%s»"), *ModuleLabel(World, ModuleId)));
}

bool UScenarioCondition_ModuleFireOut::IsTrue(UWorld* World)
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power)
	{
		return false;
	}
	if (Power->IsModuleOnFire(ModuleId))
	{
		bSawFire = true;
	}
	return bSawFire && !Power->IsModuleOnFire(ModuleId) && Power->IsWiringBroken(ModuleId);
}

FText UScenarioCondition_ModuleFireOut::GetStatus(UWorld* World) const
{
	(void)World;
	return bSawFire
		? NSLOCTEXT("SpaceshipCrew", "ScenarioExtinguishHarness", "Потуши жгут")
		: NSLOCTEXT("SpaceshipCrew", "ScenarioWaitHarnessFire", "Дождись огня на жгуте");
}

bool UScenarioCondition_WiringIntact::IsTrue(UWorld* World)
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	return Power && Power->IsBound() && !Power->IsWiringBroken(ModuleId);
}

FText UScenarioCondition_WiringIntact::GetStatus(UWorld* World) const
{
	return FText::FromString(FString::Printf(TEXT("Почини жгут в «%s»"), *ModuleLabel(World, ModuleId)));
}

bool UScenarioCondition_OxygenRestored::IsTrue(UWorld* World)
{
	UShipOxygenSubsystem* Oxygen = World ? World->GetSubsystem<UShipOxygenSubsystem>() : nullptr;
	if (!Oxygen || !Oxygen->IsBound())
	{
		return false;
	}
	TArray<FShipOxygenModuleView> Modules;
	Oxygen->GetSchematic(Modules);
	const FShipOxygenModuleView* Room = nullptr;
	for (const FShipOxygenModuleView& Module : Modules)
	{
		if (Module.InstanceId == ModuleId)
		{
			Room = &Module;
			break;
		}
	}
	if (!Room)
	{
		return false;
	}
	if (Room->bPumpedOut)
	{
		bSawPumped = true;
	}
	const bool bRefilled = bSawPumped && !Room->bPumpedOut && Room->Fill >= 0.8f;
	return bRefilled && DoorOpenBetween(World, ModuleId, DoorNeighborId);
}

FText UScenarioCondition_OxygenRestored::GetStatus(UWorld* World) const
{
	const FString Name = ModuleLabel(World, ModuleId);
	if (!bSawPumped)
	{
		return FText::FromString(FString::Printf(TEXT("Откачай «%s» в бак"), *Name));
	}
	return FText::FromString(FString::Printf(TEXT("Закачай воздух в «%s» и открой дверь"), *Name));
}

bool UScenarioCondition_ReactorInspected::IsTrue(UWorld* World)
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound() || Power->GetMode() != FPowerGridSimulation::EMode::Nominal)
	{
		return false;
	}
	const float Breakdown = Power->GetBreakdownPercent();
	return Breakdown >= MinBreakdown
		&& Breakdown <= MaxBreakdown
		&& PawnUses(World, EquipmentClass);
}

FText UScenarioCondition_ReactorInspected::GetStatus(UWorld* World) const
{
	(void)World;
	return NSLOCTEXT("SpaceshipCrew", "ScenarioInspectReactor", "На номинале займи пульт реактора и прочитай поломку");
}

bool UScenarioCondition_ReactorFireOut::IsTrue(UWorld* World)
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound())
	{
		return false;
	}
	if (Power->IsReactorOnFire())
	{
		bSawFire = true;
	}
	return bSawFire
		&& !Power->IsReactorOnFire()
		&& Power->GetBreakdownPercent() >= MinBreakdownAfter;
}

FText UScenarioCondition_ReactorFireOut::GetStatus(UWorld* World) const
{
	(void)World;
	return bSawFire
		? NSLOCTEXT("SpaceshipCrew", "ScenarioExtinguishReactor", "Потуши машину")
		: NSLOCTEXT("SpaceshipCrew", "ScenarioOverload", "Включи перегрузку");
}

bool UScenarioCondition_BreakdownAtMost::IsTrue(UWorld* World)
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	return Power && Power->IsBound() && Power->GetBreakdownPercent() <= MaxBreakdown + 0.01f;
}

FText UScenarioCondition_BreakdownAtMost::GetStatus(UWorld* World) const
{
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	const float Breakdown = Power ? Power->GetBreakdownPercent() : 0.0f;
	return FText::FromString(FString::Printf(
		TEXT("Подними целостность: поломка %.0f, нужно не выше %.0f"),
		Breakdown,
		MaxBreakdown));
}

bool UScenarioCondition_Any::IsTrue(UWorld* World)
{
	for (const TObjectPtr<UScenarioCondition>& Child : Of)
	{
		if (Child && Child->IsTrue(World))
		{
			return true;
		}
	}
	return false;
}

FText UScenarioCondition_Any::GetStatus(UWorld* World) const
{
	for (const TObjectPtr<UScenarioCondition>& Child : Of)
	{
		if (Child)
		{
			const FText Status = Child->GetStatus(World);
			if (!Status.IsEmpty())
			{
				return Status;
			}
		}
	}
	return FText::GetEmpty();
}
