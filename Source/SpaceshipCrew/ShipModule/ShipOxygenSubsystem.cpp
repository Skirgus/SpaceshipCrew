#include "ShipOxygenSubsystem.h"

#include "Crew/SpaceshipCrewCharacter.h"
#include "ShipPowerSubsystem.h"
#include "EngineUtils.h"
#include "ModuleDoor.h"
#include "ShipBuilder/ShipBuilderDomainGlue.h"
#include "ShipBuilder/ShipBuilderDraftTypes.h"
#include "ShipBuilder/ShipBuilderGridConstants.h"
#include "ShipModuleCatalog.h"
#include "ShipModuleDefinition.h"
#include "ShipModuleTypes.h"
#include "ShipModuleVisualOverride.h"

namespace ShipOxygenPrivate
{
	static bool SocketAffectsOxygen(const UShipModuleDefinition& Definition, const FName SocketName)
	{
		const UShipModuleVisualOverride* Visual = Definition.GetVisualOverride();
		if (!Visual)
		{
			return true;
		}

		bool bSawPart = false;
		bool bAnyAffects = false;
		for (const FShipModuleVisualPart& Part : Visual->VisualParts)
		{
			if (Part.WallSocketName.IsNone()
				|| !SpaceshipCrew_DoPanelSocketsMatch(Part.WallSocketName, SocketName))
			{
				continue;
			}
			bSawPart = true;
			bAnyAffects |= Part.bAffectsOxygenVolume;
		}
		return !bSawPart || bAnyAffects;
	}

	static bool IsSamePair(const FName A0, const FName B0, const FName A1, const FName B1)
	{
		return (A0 == A1 && B0 == B1) || (A0 == B1 && B0 == A1);
	}
}

void UShipOxygenSubsystem::BindShip(
	const FShipBuilderDraftConfig& Draft,
	const UShipModuleCatalog& Catalog,
	AActor* Hull)
{
	UnbindDoors();
	Rooms.Reset();
	Tanks.Reset();
	bBound = false;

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

	TArray<FOxygenAtmosphereSimulation::FRoom> SimRooms;
	TArray<FOxygenAtmosphereSimulation::FLink> SimLinks;
	TSet<FName> CountedTanks;
	float TankCapacity = 0.0f;

	for (const FShipBuilderPlacedModule& Placed : Draft.PlacedModules)
	{
		const UShipModuleDefinition* Definition = Catalog.FindModuleById(Placed.ModuleId);
		if (!Definition || !Definition->bHasInterior)
		{
			continue;
		}

		const FShipBuilderModuleWorldPlacement Placement = SpaceshipCrew_BuildModuleWorldPlacement(
			Placed,
			*Definition,
			ShipBuilderGrid::PanelUnitXY,
			ShipBuilderGrid::PanelUnitZ);
		const FIntVector Cells = Definition->GetEffectiveCellSize();

		FTrackedRoom Tracked;
		Tracked.InstanceId = Placed.InstanceId;
		Tracked.DisplayName = Definition->DisplayName;
		Tracked.GridPos = Placed.GridPos;
		Tracked.CellSize = Cells;
		Tracked.Bounds = FBox::BuildAABB(Placement.Center, Placement.HalfExtent).ExpandBy(50.0f);
		Rooms.Add(Tracked);

		FOxygenAtmosphereSimulation::FRoom Room;
		Room.Id = Placed.InstanceId;
		Room.Volume = static_cast<float>(FMath::Max(1, Cells.X * Cells.Y * Cells.Z));
		SimRooms.Add(Room);
	}

	for (const FShipBuilderDraftConnection& Connection : Draft.Connections)
	{
		const FShipBuilderPlacedModule* PlacedA = Draft.PlacedModules.FindByPredicate(
			[&Connection](const FShipBuilderPlacedModule& Placed)
			{
				return Placed.InstanceId == Connection.ModuleAInstanceId;
			});
		const FShipBuilderPlacedModule* PlacedB = Draft.PlacedModules.FindByPredicate(
			[&Connection](const FShipBuilderPlacedModule& Placed)
			{
				return Placed.InstanceId == Connection.ModuleBInstanceId;
			});
		if (!PlacedA || !PlacedB)
		{
			continue;
		}

		const UShipModuleDefinition* DefA = Catalog.FindModuleById(PlacedA->ModuleId);
		const UShipModuleDefinition* DefB = Catalog.FindModuleById(PlacedB->ModuleId);
		if (!DefA || !DefB)
		{
			continue;
		}

		const UShipModuleDefinition* TankDef = nullptr;
		const FShipBuilderPlacedModule* TankPlaced = nullptr;
		const UShipModuleDefinition* InteriorDef = nullptr;
		if (DefA->ModuleType == EShipModuleType::OxygenTank && DefB->bHasInterior)
		{
			TankDef = DefA;
			TankPlaced = PlacedA;
			InteriorDef = DefB;
		}
		else if (DefB->ModuleType == EShipModuleType::OxygenTank && DefA->bHasInterior)
		{
			TankDef = DefB;
			TankPlaced = PlacedB;
			InteriorDef = DefA;
		}

		if (TankDef && TankPlaced && InteriorDef && !CountedTanks.Contains(TankPlaced->InstanceId))
		{
			CountedTanks.Add(TankPlaced->InstanceId);
			TankCapacity += FMath::Max(0.0f, TankDef->OxygenCapacity);

			FTrackedTank TrackedTank;
			TrackedTank.InstanceId = TankPlaced->InstanceId;
			TrackedTank.DisplayName = TankDef->DisplayName;
			TrackedTank.GridPos = TankPlaced->GridPos;
			TrackedTank.CellSize = TankDef->GetEffectiveCellSize();
			TrackedTank.Capacity = FMath::Max(0.0f, TankDef->OxygenCapacity);
			Tanks.Add(TrackedTank);
			continue;
		}

		if (!DefA->bHasInterior || !DefB->bHasInterior)
		{
			continue;
		}
		if (!ShipOxygenPrivate::SocketAffectsOxygen(*DefA, Connection.ModuleASocketName)
			|| !ShipOxygenPrivate::SocketAffectsOxygen(*DefB, Connection.ModuleBSocketName))
		{
			continue;
		}

		AModuleDoor* Door = nullptr;
		for (AModuleDoor* Candidate : HullDoors)
		{
			if (ShipOxygenPrivate::IsSamePair(
				Candidate->GetOxygenModuleA(),
				Candidate->GetOxygenModuleB(),
				Connection.ModuleAInstanceId,
				Connection.ModuleBInstanceId))
			{
				Door = Candidate;
				break;
			}
		}

		FOxygenAtmosphereSimulation::FLink Link;
		Link.ModuleA = Connection.ModuleAInstanceId;
		Link.ModuleB = Connection.ModuleBInstanceId;
		Link.bOpen = Door ? Door->IsOxygenLinkOpen() : true;
		SimLinks.Add(Link);

		if (Door && !Doors.ContainsByPredicate(
			[Door](const FTrackedDoor& Tracked)
			{
				return Tracked.Door.Get() == Door;
			}))
		{
			Door->OnDoorStateChanged.AddDynamic(this, &UShipOxygenSubsystem::HandleDoorStateChanged);
			FTrackedDoor Tracked;
			Tracked.Door = Door;
			Tracked.ModuleA = Connection.ModuleAInstanceId;
			Tracked.ModuleB = Connection.ModuleBInstanceId;
			Doors.Add(Tracked);
		}
	}

	// 3600 ед. — час дыхания одного человека. Бак без числа в ассете
	// оставляет корабль пустым, и откачку в уроке нечем начинать.
	if (Tanks.Num() > 0 && TankCapacity <= KINDA_SMALL_NUMBER)
	{
		constexpr float DefaultTankCapacity = 3600.0f;
		UE_LOG(LogTemp, Warning, TEXT("Oxygen: tank has no capacity, using %.0f"), DefaultTankCapacity);
		TankCapacity = DefaultTankCapacity;
		for (FTrackedTank& Tank : Tanks)
		{
			Tank.Capacity = DefaultTankCapacity;
		}
	}

	Sim.Initialize(MoveTemp(SimRooms), MoveTemp(SimLinks), TankCapacity, 1.0f);
	bBound = Rooms.Num() > 0;
	UE_LOG(LogTemp, Log, TEXT("Oxygen: bound %d rooms, %d doors, tank %.0f"),
		Rooms.Num(), Doors.Num(), TankCapacity);
}

FShipOxygenZoneStatus UShipOxygenSubsystem::GetZoneAtLocation(const FVector& WorldLocation) const
{
	FShipOxygenZoneStatus Status;
	Status.TankStored = Sim.GetTankStored();
	Status.TankCapacity = Sim.GetTankCapacity();
	if (!bBound)
	{
		return Status;
	}

	const int32 RoomIndex = FindRoomIndexAtLocation(WorldLocation);
	if (RoomIndex == INDEX_NONE)
	{
		return Status;
	}

	Status.bInsideModule = true;
	Sim.GetZone(
		Rooms[RoomIndex].InstanceId,
		Status.Oxygen,
		Status.ConsumptionPerSecond,
		Status.CrewCount,
		Status.Nominal);
	Status.SecondsRemaining = Sim.GetSecondsRemaining(Rooms[RoomIndex].InstanceId);
	return Status;
}

bool UShipOxygenSubsystem::GetDeckZAtLocation(const FVector& WorldLocation, int32& OutDeckZ) const
{
	const int32 RoomIndex = FindRoomIndexAtLocation(WorldLocation);
	if (RoomIndex == INDEX_NONE)
	{
		return false;
	}

	const FTrackedRoom& Room = Rooms[RoomIndex];
	const int32 CellsZ = FMath::Max(1, Room.CellSize.Z);
	OutDeckZ = Room.GridPos.Z;
	if (CellsZ == 1)
	{
		return true;
	}

	const FBox Core = Room.Bounds.ExpandBy(-50.0f);
	const float Height = Core.Max.Z - Core.Min.Z;
	if (Height <= 1.0f)
	{
		return true;
	}

	const float Along = FMath::Clamp((WorldLocation.Z - Core.Min.Z) / Height, 0.0f, 0.999f);
	OutDeckZ = Room.GridPos.Z + FMath::Clamp(FMath::FloorToInt(Along * static_cast<float>(CellsZ)), 0, CellsZ - 1);
	return true;
}

void UShipOxygenSubsystem::GetSchematic(TArray<FShipOxygenModuleView>& OutModules) const
{
	OutModules.Reset();
	if (!bBound)
	{
		return;
	}

	const float TankCapacity = Sim.GetTankCapacity();
	const float TankStored = Sim.GetTankStored();
	for (const FTrackedRoom& Tracked : Rooms)
	{
		const FOxygenAtmosphereSimulation::FRoom* Room = Sim.FindRoom(Tracked.InstanceId);
		if (!Room)
		{
			continue;
		}

		FShipOxygenModuleView View;
		View.InstanceId = Tracked.InstanceId;
		View.DisplayName = Tracked.DisplayName;
		View.GridPos = Tracked.GridPos;
		View.CellSize = Tracked.CellSize;
		View.Oxygen = Room->Oxygen;
		View.Nominal = Sim.GetNominal(Tracked.InstanceId);
		View.Fill = View.Nominal > KINDA_SMALL_NUMBER
			? FMath::Clamp(View.Oxygen / View.Nominal, 0.0f, 1.0f)
			: 0.0f;
		View.bIsolated = Sim.IsIsolated(Tracked.InstanceId);
		View.bPumpedOut = Room->bPumpedOut;
		OutModules.Add(View);
	}

	for (const FTrackedTank& Tracked : Tanks)
	{
		FShipOxygenModuleView View;
		View.InstanceId = Tracked.InstanceId;
		View.DisplayName = Tracked.DisplayName.IsEmpty()
			? NSLOCTEXT("SpaceshipCrew", "OxygenTank_Label", "Бак")
			: Tracked.DisplayName;
		View.GridPos = Tracked.GridPos;
		View.CellSize = Tracked.CellSize;
		View.bTank = true;
		View.Oxygen = TankStored;
		View.Nominal = TankCapacity;
		View.Fill = TankCapacity > KINDA_SMALL_NUMBER ? FMath::Clamp(TankStored / TankCapacity, 0.0f, 1.0f) : 0.0f;
		OutModules.Add(View);
	}
}

bool UShipOxygenSubsystem::IsModulePumpedOut(const FName ModuleInstanceId) const
{
	if (!bBound)
	{
		return false;
	}

	const FOxygenAtmosphereSimulation::FRoom* Room = Sim.FindRoom(ModuleInstanceId);
	return Room && Room->bPumpedOut;
}

bool UShipOxygenSubsystem::TryTogglePump(const FName ModuleInstanceId)
{
	if (!bBound)
	{
		return false;
	}

	if (const UWorld* World = GetWorld())
	{
		if (const UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>())
		{
			if (!Power->CanModuleRunLocalSystems(ModuleInstanceId))
			{
				return false;
			}
		}
	}

	return Sim.TryTogglePump(ModuleInstanceId);
}

void UShipOxygenSubsystem::SetBreachDrain(const FName ModuleInstanceId, const float UnitsPerSecond)
{
	if (bBound)
	{
		Sim.SetBreachDrain(ModuleInstanceId, UnitsPerSecond);
	}
}

void UShipOxygenSubsystem::SetExtraDrain(const FName ModuleInstanceId, const float UnitsPerSecond)
{
	if (bBound)
	{
		Sim.SetExtraDrain(ModuleInstanceId, UnitsPerSecond);
	}
}

void UShipOxygenSubsystem::Tick(const float DeltaTime)
{
	if (!bBound)
	{
		return;
	}
	RecountCrew();
	Sim.Tick(DeltaTime);
}

TStatId UShipOxygenSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShipOxygenSubsystem, STATGROUP_Tickables);
}

bool UShipOxygenSubsystem::IsTickable() const
{
	const UWorld* World = GetWorld();
	return bBound && World && World->IsGameWorld();
}

void UShipOxygenSubsystem::Deinitialize()
{
	UnbindDoors();
	bBound = false;
	Super::Deinitialize();
}

void UShipOxygenSubsystem::HandleDoorStateChanged(const bool bIsOpen)
{
	(void)bIsOpen;
	RefreshDoorLinks();
}

void UShipOxygenSubsystem::UnbindDoors()
{
	for (const FTrackedDoor& Tracked : Doors)
	{
		if (AModuleDoor* Door = Tracked.Door.Get())
		{
			Door->OnDoorStateChanged.RemoveDynamic(this, &UShipOxygenSubsystem::HandleDoorStateChanged);
		}
	}
	Doors.Reset();
}

void UShipOxygenSubsystem::RecountCrew()
{
	for (const FTrackedRoom& Tracked : Rooms)
	{
		Sim.SetCrewCount(Tracked.InstanceId, 0);
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<ASpaceshipCrewCharacter> It(World); It; ++It)
	{
		const ASpaceshipCrewCharacter* Character = *It;
		if (!IsValid(Character))
		{
			continue;
		}
		const int32 RoomIndex = FindRoomIndexAtLocation(Character->GetActorLocation());
		if (RoomIndex == INDEX_NONE)
		{
			continue;
		}
		const FOxygenAtmosphereSimulation::FRoom* Room = Sim.FindRoom(Rooms[RoomIndex].InstanceId);
		const int32 Count = Room ? Room->CrewCount + 1 : 1;
		Sim.SetCrewCount(Rooms[RoomIndex].InstanceId, Count);
	}
}

void UShipOxygenSubsystem::RefreshDoorLinks()
{
	for (const FTrackedDoor& Tracked : Doors)
	{
		const AModuleDoor* Door = Tracked.Door.Get();
		if (!Door)
		{
			continue;
		}
		Sim.SetLinkOpen(Tracked.ModuleA, Tracked.ModuleB, Door->IsOxygenLinkOpen());
	}
}

int32 UShipOxygenSubsystem::FindRoomIndexAtLocation(const FVector& WorldLocation) const
{
	int32 BestIndex = INDEX_NONE;
	float BestDistanceSq = TNumericLimits<float>::Max();
	for (int32 Index = 0; Index < Rooms.Num(); ++Index)
	{
		if (!Rooms[Index].Bounds.IsInsideOrOn(WorldLocation))
		{
			continue;
		}
		const float DistanceSq = FVector::DistSquared(WorldLocation, Rooms[Index].Bounds.GetCenter());
		if (DistanceSq < BestDistanceSq)
		{
			BestDistanceSq = DistanceSq;
			BestIndex = Index;
		}
	}
	return BestIndex;
}
