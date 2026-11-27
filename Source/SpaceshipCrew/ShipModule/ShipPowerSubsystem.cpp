#include "ShipPowerSubsystem.h"

#include "ModuleDoor.h"
#include "ShipBuilder/ShipBuilderDomainGlue.h"
#include "ShipBuilder/ShipBuilderDraftTypes.h"
#include "ShipBuilder/ShipBuilderGridConstants.h"
#include "ShipModuleCatalog.h"
#include "ShipModuleDefinition.h"
#include "ShipModuleVisualOverride.h"
#include "UsableEquipment.h"
#include "Crew/ModuleDamage.h"
#include "Components/PointLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/PointLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace ShipPowerPrivate
{
	const FLinearColor MainLightColor(1.0f, 0.95f, 0.88f);
	const FLinearColor EmergencyLightColor(1.0f, 0.42f, 0.08f);
	constexpr float MainIntensity = 12000.0f;
	constexpr float EmergencyIntensity = 380.0f;
	constexpr float EmergencyRadius = 420.0f;

	static bool IsSamePair(const FName A0, const FName B0, const FName A1, const FName B1)
	{
		return (A0 == A1 && B0 == B1) || (A0 == B1 && B0 == A1);
	}

	static void AppendEquipmentDraws(
		const UShipModuleDefinition& Definition,
		TArray<FPowerGridSimulation::FEquipmentDraw>& OutDraws)
	{
		const UShipModuleVisualOverride* Visual = Definition.GetVisualOverride();
		if (!Visual)
		{
			return;
		}

		for (const FShipModuleEquipmentPlacement& Placement : Visual->EquipmentPlacements)
		{
			UClass* EquipmentClass = Placement.EquipmentClass.IsNull()
				? nullptr
				: Placement.EquipmentClass.LoadSynchronous();
			const AUsableEquipment* Defaults = EquipmentClass
				? Cast<AUsableEquipment>(EquipmentClass->GetDefaultObject())
				: nullptr;
			if (!Defaults)
			{
				continue;
			}

			FPowerGridSimulation::FEquipmentDraw Draw;
			Draw.Units = Defaults->PowerDraw;
			OutDraws.Add(Draw);
		}
	}

	static void ApplyLamp(APointLight* Lamp, const bool bOn, const float Intensity, const float Radius, const FLinearColor& Color)
	{
		if (!Lamp)
		{
			return;
		}
		UPointLightComponent* Comp = Lamp->PointLightComponent;
		if (!Comp)
		{
			return;
		}
		Comp->SetVisibility(bOn);
		Comp->SetIntensity(bOn ? Intensity : 0.0f);
		Comp->SetAttenuationRadius(Radius);
		Comp->SetLightColor(Color);
	}

	static APointLight* SpawnLamp(
		UWorld* World,
		AActor* Hull,
		const FVector& Location,
		const float Intensity,
		const float Radius,
		const FLinearColor& Color)
	{
		if (!World)
		{
			return nullptr;
		}

		FActorSpawnParameters Params;
		Params.Owner = Hull;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APointLight* Lamp = World->SpawnActor<APointLight>(Location, FRotator::ZeroRotator, Params);
		if (!Lamp)
		{
			return nullptr;
		}

		if (UPointLightComponent* Comp = Lamp->PointLightComponent)
		{
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->SetCastShadows(false);
			Comp->SetIntensity(Intensity);
			Comp->SetAttenuationRadius(Radius);
			Comp->SetLightColor(Color);
		}
		if (Hull)
		{
			Lamp->AttachToActor(Hull, FAttachmentTransformRules::KeepWorldTransform);
		}
		return Lamp;
	}
}

void UShipPowerSubsystem::BindShip(
	const FShipBuilderDraftConfig& Draft,
	const UShipModuleCatalog& Catalog,
	AActor* Hull)
{
	UnbindDoors();
	DestroyCompartmentLamps();
	Modules.Reset();
	bBound = false;
	bHasReactor = false;

	TArray<AModuleDoor*> HullDoors;
	if (Hull)
	{
		TArray<AActor*> Attached;
		Hull->GetAttachedActors(Attached, true, true);
		for (AActor* Actor : Attached)
		{
			if (AModuleDoor* Door = Cast<AModuleDoor>(Actor))
			{
				if (Door->HasOxygenConnection())
				{
					HullDoors.Add(Door);
				}
			}
		}
	}

	TArray<FPowerGridSimulation::FModule> SimModules;
	TSet<FName> Seen;
	for (const FShipBuilderPlacedModule& Placed : Draft.PlacedModules)
	{
		const UShipModuleDefinition* Definition = Catalog.FindModuleById(Placed.ModuleId);
		if (!Definition || Placed.InstanceId.IsNone() || Seen.Contains(Placed.InstanceId))
		{
			continue;
		}
		Seen.Add(Placed.InstanceId);

		FPowerGridSimulation::FModule Module;
		Module.Id = Placed.InstanceId;
		Module.Type = Definition->ModuleType;
		Module.BaseDraw = Definition->PowerBaseDraw;
		ShipPowerPrivate::AppendEquipmentDraws(*Definition, Module.Equipment);
		SimModules.Add(Module);

		FTrackedModule Tracked;
		Tracked.InstanceId = Placed.InstanceId;
		Tracked.DisplayName = Definition->DisplayName;
		Tracked.GridPos = Placed.GridPos;
		Tracked.CellSize = Definition->GetEffectiveCellSize();
		Tracked.Type = Definition->ModuleType;
		Tracked.bHasInterior = Definition->bHasInterior;
		Modules.Add(Tracked);

		bHasReactor |= Definition->ModuleType == EShipModuleType::Reactor;

		if (!Definition->bHasInterior)
		{
			continue;
		}

		const FShipBuilderModuleWorldPlacement Placement = SpaceshipCrew_BuildModuleWorldPlacement(
			Placed,
			*Definition,
			ShipBuilderGrid::PanelUnitXY,
			ShipBuilderGrid::PanelUnitZ);
		const float Span = FMath::Max(Placement.HalfExtent.X, Placement.HalfExtent.Y);
		const float MainRadius = FMath::Clamp(Span * 3.0f, 1000.0f, 2000.0f);
		const FVector LampLocation = Placement.Center + FVector(0.0f, 0.0f, 60.0f);

		FCompartmentLamp Lamp;
		Lamp.InstanceId = Placed.InstanceId;
		Lamp.MainRadius = MainRadius;
		Lamp.Main = ShipPowerPrivate::SpawnLamp(
			GetWorld(),
			Hull,
			LampLocation,
			ShipPowerPrivate::MainIntensity,
			MainRadius,
			ShipPowerPrivate::MainLightColor);
		Lamp.Emergency = ShipPowerPrivate::SpawnLamp(
			GetWorld(),
			Hull,
			LampLocation + FVector(0.0f, 0.0f, -30.0f),
			0.0f,
			ShipPowerPrivate::EmergencyRadius,
			ShipPowerPrivate::EmergencyLightColor);
		Lamps.Add(Lamp);
	}

	TArray<FPowerGridSimulation::FLink> SimLinks;
	for (const FShipBuilderDraftConnection& Connection : Draft.Connections)
	{
		if (!Seen.Contains(Connection.ModuleAInstanceId) || !Seen.Contains(Connection.ModuleBInstanceId))
		{
			continue;
		}

		AModuleDoor* Door = nullptr;
		for (AModuleDoor* Candidate : HullDoors)
		{
			if (ShipPowerPrivate::IsSamePair(
				Candidate->GetOxygenModuleA(),
				Candidate->GetOxygenModuleB(),
				Connection.ModuleAInstanceId,
				Connection.ModuleBInstanceId))
			{
				Door = Candidate;
				break;
			}
		}

		FPowerGridSimulation::FLink Link;
		Link.ModuleA = Connection.ModuleAInstanceId;
		Link.ModuleB = Connection.ModuleBInstanceId;
		Link.bDoorClosed = Door ? !Door->IsOxygenLinkOpen() : false;
		SimLinks.Add(Link);

		if (Door && !Doors.ContainsByPredicate(
			[Door](const FTrackedDoor& Tracked)
			{
				return Tracked.Door.Get() == Door;
			}))
		{
			Door->OnDoorStateChanged.AddDynamic(this, &UShipPowerSubsystem::HandleDoorStateChanged);
			FTrackedDoor Tracked;
			Tracked.Door = Door;
			Tracked.ModuleA = Connection.ModuleAInstanceId;
			Tracked.ModuleB = Connection.ModuleBInstanceId;
			Doors.Add(Tracked);
		}
	}

	const int32 LinkCount = SimLinks.Num();
	Sim.Initialize(MoveTemp(SimModules));
	Sim.SetLinks(MoveTemp(SimLinks));
	bBound = Modules.Num() > 0;
	RefreshCompartmentLights();

	UE_LOG(LogTemp, Log, TEXT("Power: bound %d modules, reactor %d, %d links, %d doors, %d lamps"),
		Modules.Num(), bHasReactor ? 1 : 0, LinkCount, Doors.Num(), Lamps.Num());
}

float UShipPowerSubsystem::GetReactorOutput() const
{
	return bBound && bHasReactor ? Sim.GetReactorOutput() : 0.0f;
}

float UShipPowerSubsystem::GetCombatPool() const
{
	return bBound && bHasReactor ? Sim.GetCombatPool() : 0.0f;
}

float UShipPowerSubsystem::GetHeat() const
{
	return bBound && bHasReactor ? Sim.GetHeat() : 0.0f;
}

float UShipPowerSubsystem::GetBreakdownPercent() const
{
	return bBound && bHasReactor ? Sim.GetBreakdownPercent() : 0.0f;
}

FPowerGridSimulation::EMode UShipPowerSubsystem::GetMode() const
{
	return bBound && bHasReactor ? Sim.GetMode() : FPowerGridSimulation::EMode::Nominal;
}

bool UShipPowerSubsystem::IsReactorOnFire() const
{
	return bBound && bHasReactor && Sim.IsReactorOnFire();
}

bool UShipPowerSubsystem::IsReactorScrammed() const
{
	return bBound && bHasReactor && Sim.IsScrammed();
}

float UShipPowerSubsystem::GetModuleConsumption(const FName ModuleInstanceId) const
{
	return bBound ? Sim.GetModuleConsumption(ModuleInstanceId) : 0.0f;
}

void UShipPowerSubsystem::GetModules(TArray<FShipPowerModuleView>& OutModules) const
{
	OutModules.Reset();
	if (!bBound)
	{
		return;
	}

	TSet<FName> Breaches;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AHullBreach> It(World); It; ++It)
		{
			if (It->GetSeverity() > 0 && !It->GetModuleInstanceId().IsNone())
			{
				Breaches.Add(It->GetModuleInstanceId());
			}
		}
	}

	OutModules.Reserve(Modules.Num());
	for (const FTrackedModule& Tracked : Modules)
	{
		FShipPowerModuleView View;
		View.InstanceId = Tracked.InstanceId;
		View.DisplayName = Tracked.DisplayName;
		View.GridPos = Tracked.GridPos;
		View.CellSize = Tracked.CellSize;
		View.Type = Tracked.Type;
		View.bHasInterior = Tracked.bHasInterior;
		View.Consumption = Sim.GetModuleConsumption(Tracked.InstanceId);
		View.bPowered = Sim.IsModulePowered(Tracked.InstanceId);
		View.bReached = Sim.IsModuleReached(Tracked.InstanceId);
		View.bSupplied = Sim.IsModuleSupplied(Tracked.InstanceId);
		View.bCanToggle = Tracked.Type != EShipModuleType::Bridge && Tracked.Type != EShipModuleType::Reactor;
		View.bWiringBroken = Sim.IsWiringBroken(Tracked.InstanceId);
		View.bSparking = Sim.IsSparking(Tracked.InstanceId);
		View.bOnFire = Sim.IsModuleOnFire(Tracked.InstanceId)
			|| (Tracked.Type == EShipModuleType::Reactor && Sim.IsReactorOnFire());
		View.bHullBreach = Breaches.Contains(Tracked.InstanceId);
		View.EquipmentIntegrity = Sim.GetEquipmentIntegrity(Tracked.InstanceId);

		FPowerGridSimulation::EChannel Channel = FPowerGridSimulation::EChannel::Shields;
		const bool bCombat = Tracked.Type == EShipModuleType::ShieldGenerator
			|| Tracked.Type == EShipModuleType::Turret
			|| Tracked.Type == EShipModuleType::Engine;
		if (bCombat)
		{
			switch (Tracked.Type)
			{
			case EShipModuleType::ShieldGenerator:
				Channel = FPowerGridSimulation::EChannel::Shields;
				break;
			case EShipModuleType::Turret:
				Channel = FPowerGridSimulation::EChannel::Weapons;
				break;
			default:
				Channel = FPowerGridSimulation::EChannel::Engines;
				break;
			}
		}
		View.bUnderfed = bCombat && View.bSupplied && Sim.GetChannelDeficit(Channel) > 0.02f;
		OutModules.Add(View);
	}
}

bool UShipPowerSubsystem::PreviewTogglePool(const FName ModuleInstanceId, float& OutPool) const
{
	return bBound && Sim.PreviewTogglePool(ModuleInstanceId, OutPool);
}

float UShipPowerSubsystem::GetChannelDeficit(const FPowerGridSimulation::EChannel Channel) const
{
	return bBound && bHasReactor ? Sim.GetChannelDeficit(Channel) : 0.0f;
}

bool UShipPowerSubsystem::IsModuleSupplied(const FName ModuleInstanceId) const
{
	return bBound && Sim.IsModuleSupplied(ModuleInstanceId);
}

bool UShipPowerSubsystem::CanModuleRunLocalSystems(const FName ModuleInstanceId) const
{
	if (!bBound || ModuleInstanceId.IsNone())
	{
		return true;
	}
	return Sim.IsModuleSupplied(ModuleInstanceId);
}

bool UShipPowerSubsystem::GetCompartmentLighting(
	const FName ModuleInstanceId,
	bool& bOutMainOn,
	bool& bOutEmergencyOn) const
{
	bOutMainOn = false;
	bOutEmergencyOn = false;
	const FCompartmentLamp* Lamp = Lamps.FindByPredicate(
		[ModuleInstanceId](const FCompartmentLamp& Candidate)
		{
			return Candidate.InstanceId == ModuleInstanceId;
		});
	if (!Lamp)
	{
		return false;
	}

	const auto IsOn = [](const APointLight* Light)
	{
		const UPointLightComponent* Comp = Light ? Light->PointLightComponent : nullptr;
		return Comp && Comp->IsVisible() && Comp->Intensity > 1.0f;
	};
	bOutMainOn = IsOn(Lamp->Main.Get());
	bOutEmergencyOn = IsOn(Lamp->Emergency.Get());
	return true;
}

bool UShipPowerSubsystem::TryToggleModulePower(const FName ModuleInstanceId)
{
	const bool bToggled = bBound && Sim.TryToggleModulePower(ModuleInstanceId);
	if (bToggled)
	{
		RefreshCompartmentLights();
	}
	return bToggled;
}

bool UShipPowerSubsystem::TrySetCaptainShares(const float Shields, const float Weapons, const float Engines)
{
	return bBound && bHasReactor && Sim.TrySetCaptainShares(Shields, Weapons, Engines);
}

bool UShipPowerSubsystem::PreviewMode(const FPowerGridSimulation::EMode InMode, FPowerGridSimulation::FModePreview& Out) const
{
	if (!bBound || !bHasReactor)
	{
		return false;
	}
	Sim.PreviewMode(InMode, Out);
	return true;
}

void UShipPowerSubsystem::SetMode(const FPowerGridSimulation::EMode InMode)
{
	if (bBound && bHasReactor)
	{
		Sim.SetMode(InMode);
		RefreshCompartmentLights();
	}
}

void UShipPowerSubsystem::SetReactorIntegrity(const float InIntegrity)
{
	if (bBound && bHasReactor)
	{
		Sim.SetReactorIntegrity(InIntegrity);
		RefreshCompartmentLights();
	}
}

bool UShipPowerSubsystem::SetWiringBroken(const FName ModuleInstanceId, const bool bBroken)
{
	const bool bChanged = bBound && Sim.SetWiringBroken(ModuleInstanceId, bBroken);
	if (bChanged)
	{
		RefreshCompartmentLights();
	}
	return bChanged;
}

bool UShipPowerSubsystem::IsWiringBroken(const FName ModuleInstanceId) const
{
	return bBound && Sim.IsWiringBroken(ModuleInstanceId);
}

bool UShipPowerSubsystem::IsSparking(const FName ModuleInstanceId) const
{
	return bBound && Sim.IsSparking(ModuleInstanceId);
}

bool UShipPowerSubsystem::IsModuleOnFire(const FName ModuleInstanceId) const
{
	return bBound && Sim.IsModuleOnFire(ModuleInstanceId);
}

float UShipPowerSubsystem::GetEquipmentIntegrity(const FName ModuleInstanceId) const
{
	return bBound ? Sim.GetEquipmentIntegrity(ModuleInstanceId) : 0.0f;
}

float UShipPowerSubsystem::GetReactorIntegrity() const
{
	return bBound && bHasReactor ? Sim.GetReactorIntegrity() : 0.0f;
}

bool UShipPowerSubsystem::ApplyExtinguish(const FName ModuleInstanceId, const float DeltaSeconds)
{
	return bBound && Sim.ApplyExtinguish(ModuleInstanceId, DeltaSeconds);
}

bool UShipPowerSubsystem::ApplyServiceRepair(
	const FName ModuleInstanceId,
	const float DeltaSeconds,
	const float RateScale)
{
	const bool bRepaired = bBound && Sim.ApplyServiceRepair(ModuleInstanceId, DeltaSeconds, RateScale);
	if (bRepaired)
	{
		RefreshCompartmentLights();
	}
	return bRepaired;
}

void UShipPowerSubsystem::Tick(const float DeltaTime)
{
	if (!bBound)
	{
		return;
	}
	Sim.Tick(DeltaTime);
	RefreshCompartmentLights();
}

TStatId UShipPowerSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShipPowerSubsystem, STATGROUP_Tickables);
}

bool UShipPowerSubsystem::IsTickable() const
{
	const UWorld* World = GetWorld();
	return bBound && World && World->IsGameWorld();
}

void UShipPowerSubsystem::Deinitialize()
{
	UnbindDoors();
	DestroyCompartmentLamps();
	bBound = false;
	bHasReactor = false;
	Super::Deinitialize();
}

void UShipPowerSubsystem::HandleDoorStateChanged(const bool bIsOpen)
{
	(void)bIsOpen;
	RefreshDoorLinks();
}

void UShipPowerSubsystem::UnbindDoors()
{
	for (const FTrackedDoor& Tracked : Doors)
	{
		if (AModuleDoor* Door = Tracked.Door.Get())
		{
			Door->OnDoorStateChanged.RemoveDynamic(this, &UShipPowerSubsystem::HandleDoorStateChanged);
		}
	}
	Doors.Reset();
}

void UShipPowerSubsystem::DestroyCompartmentLamps()
{
	UWorld* World = GetWorld();
	const bool bCanDestroy = World && GEngine && GEngine->GetWorldContextFromWorld(World);

	const auto Release = [bCanDestroy](APointLight* Light)
	{
		if (!Light)
		{
			return;
		}
		if (bCanDestroy)
		{
			Light->Destroy();
			return;
		}

		// Тестовый мир без контекста: DestroyActor только пишет предупреждение и лампу не снимает.
		Light->SetActorHiddenInGame(true);
		if (UPointLightComponent* Comp = Light->PointLightComponent)
		{
			Comp->SetVisibility(false);
			Comp->SetIntensity(0.0f);
		}
	};

	for (const FCompartmentLamp& Lamp : Lamps)
	{
		Release(Lamp.Main.Get());
		Release(Lamp.Emergency.Get());
	}
	Lamps.Reset();
}

void UShipPowerSubsystem::RefreshCompartmentLights()
{
	for (const FCompartmentLamp& Lamp : Lamps)
	{
		const bool bSupplied = bBound && Sim.IsModuleSupplied(Lamp.InstanceId);
		ShipPowerPrivate::ApplyLamp(
			Lamp.Main.Get(),
			bSupplied,
			ShipPowerPrivate::MainIntensity,
			Lamp.MainRadius,
			ShipPowerPrivate::MainLightColor);
		ShipPowerPrivate::ApplyLamp(
			Lamp.Emergency.Get(),
			!bSupplied,
			ShipPowerPrivate::EmergencyIntensity,
			ShipPowerPrivate::EmergencyRadius,
			ShipPowerPrivate::EmergencyLightColor);
	}
}

void UShipPowerSubsystem::RefreshDoorLinks()
{
	for (const FTrackedDoor& Tracked : Doors)
	{
		const AModuleDoor* Door = Tracked.Door.Get();
		if (!Door)
		{
			continue;
		}
		Sim.SetDoorClosed(Tracked.ModuleA, Tracked.ModuleB, !Door->IsOxygenLinkOpen());
	}
}
