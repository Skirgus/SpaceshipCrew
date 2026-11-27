#include "OxygenAtmosphere.h"

namespace OxygenAtmospherePrivate
{
	constexpr float Epsilon = 0.05f;

	static bool SamePair(const FName A0, const FName B0, const FName A1, const FName B1)
	{
		return (A0 == A1 && B0 == B1) || (A0 == B1 && B0 == A1);
	}
}

void FOxygenAtmosphereSimulation::Initialize(
	TArray<FRoom> InRooms,
	TArray<FLink> InLinks,
	const float InTankCapacity,
	const float InBreathPerCrewPerSecond)
{
	Rooms = MoveTemp(InRooms);
	Links = MoveTemp(InLinks);
	AtmosphereBudget = FMath::Max(0.0f, InTankCapacity);
	BreathPerCrewPerSecond = FMath::Max(0.0f, InBreathPerCrewPerSecond);

	const float VolumeSum = TotalVolume();
	float RoomOxygen = 0.0f;
	for (FRoom& Room : Rooms)
	{
		Room.Volume = FMath::Max(Room.Volume, 0.0f);
		Room.bPumpedOut = false;
		Room.Oxygen = VolumeSum > OxygenAtmospherePrivate::Epsilon
			? AtmosphereBudget * (Room.Volume / VolumeSum)
			: 0.0f;
		RoomOxygen += Room.Oxygen;
	}

	// Запас в баке равен воздуху отсеков: им восполняется дыхание.
	// Пустая половина вмещает откачку всего этого воздуха.
	TankStored = RoomOxygen;
	TankCapacity = RoomOxygen + RoomOxygen;
}

void FOxygenAtmosphereSimulation::SetLinkOpen(const FName ModuleA, const FName ModuleB, const bool bOpen)
{
	FLink* Link = FindLink(ModuleA, ModuleB);
	if (!Link || Link->bOpen == bOpen)
	{
		return;
	}

	Link->bOpen = bOpen;
	if (!bOpen)
	{
		return;
	}

	if (FRoom* RoomA = FindRoomMutable(ModuleA))
	{
		RoomA->bPumpedOut = false;
	}
	if (FRoom* RoomB = FindRoomMutable(ModuleB))
	{
		RoomB->bPumpedOut = false;
	}
	EqualizeConnectedRooms();
}

void FOxygenAtmosphereSimulation::SetCrewCount(const FName ModuleId, const int32 Count)
{
	if (FRoom* Room = FindRoomMutable(ModuleId))
	{
		Room->CrewCount = FMath::Max(0, Count);
	}
}

void FOxygenAtmosphereSimulation::SetExtraDrain(const FName ModuleId, const float UnitsPerSecond)
{
	if (FRoom* Room = FindRoomMutable(ModuleId))
	{
		Room->ExtraDrainPerSecond = FMath::Max(0.0f, UnitsPerSecond);
	}
}

void FOxygenAtmosphereSimulation::SetBreachDrain(const FName ModuleId, const float UnitsPerSecond)
{
	if (FRoom* Room = FindRoomMutable(ModuleId))
	{
		Room->BreachPerSecond = FMath::Max(0.0f, UnitsPerSecond);
	}
}

float FOxygenAtmosphereSimulation::TankPaidRate(const FRoom& Room) const
{
	if (Room.bPumpedOut)
	{
		return 0.0f;
	}

	float Rate = static_cast<float>(Room.CrewCount) * BreathPerCrewPerSecond + Room.ExtraDrainPerSecond;
	if (!IsIsolated(Room.Id))
	{
		Rate += Room.BreachPerSecond;
	}
	return Rate;
}

float FOxygenAtmosphereSimulation::LocalBreachRate(const FRoom& Room) const
{
	if (Room.bPumpedOut || Room.BreachPerSecond <= 0.0f || !IsIsolated(Room.Id))
	{
		return 0.0f;
	}
	return Room.BreachPerSecond;
}

void FOxygenAtmosphereSimulation::Tick(const float DeltaSeconds)
{
	if (DeltaSeconds <= 0.0f || Rooms.Num() == 0)
	{
		return;
	}

	EqualizeConnectedRooms();

	float Demand = 0.0f;
	for (const FRoom& Room : Rooms)
	{
		Demand += TankPaidRate(Room) * DeltaSeconds;
	}

	float UncoveredRatio = 1.0f;
	if (Demand > 0.0f && TankStored > 0.0f)
	{
		const float Covered = FMath::Min(TankStored, Demand);
		TankStored -= Covered;
		UncoveredRatio = (Demand - Covered) / Demand;
	}

	TArray<TArray<int32>> Components;
	BuildComponents(Components);
	for (const TArray<int32>& Component : Components)
	{
		float OxygenSum = 0.0f;
		float VolumeSum = 0.0f;
		float DrainAmount = 0.0f;
		for (const int32 Index : Component)
		{
			const FRoom& Room = Rooms[Index];
			OxygenSum += Room.Oxygen;
			VolumeSum += Room.Volume;
			float RoomDrain = TankPaidRate(Room) * DeltaSeconds;
			if (!Room.bPumpedOut)
			{
				RoomDrain *= UncoveredRatio;
			}
			// Дыра за закрытой дверью не входит в TankPaidRate и не масштабируется баком.
			RoomDrain += LocalBreachRate(Room) * DeltaSeconds;
			DrainAmount += RoomDrain;
		}

		const float Drain = FMath::Min(OxygenSum, FMath::Max(0.0f, DrainAmount));
		OxygenSum -= Drain;
		if (VolumeSum <= OxygenAtmospherePrivate::Epsilon)
		{
			if (Component.Num() > 0)
			{
				Rooms[Component[0]].Oxygen = OxygenSum;
			}
			continue;
		}

		for (const int32 Index : Component)
		{
			Rooms[Index].Oxygen = OxygenSum * (Rooms[Index].Volume / VolumeSum);
		}
	}

	// Кислород, ушедший из неоткачанного отсека, возвращается из бака до номинала.
	float Missing = 0.0f;
	for (const FRoom& Room : Rooms)
	{
		if (Room.bPumpedOut || LocalBreachRate(Room) > 0.0f)
		{
			continue;
		}
		Missing += FMath::Max(0.0f, GetNominal(Room.Id) - Room.Oxygen);
	}
	if (Missing > 0.0f && TankStored > 0.0f)
	{
		const float Give = FMath::Min(TankStored, Missing);
		TankStored -= Give;
		for (FRoom& Room : Rooms)
		{
			if (Room.bPumpedOut || LocalBreachRate(Room) > 0.0f)
			{
				continue;
			}
			const float Gap = FMath::Max(0.0f, GetNominal(Room.Id) - Room.Oxygen);
			if (Gap <= 0.0f)
			{
				continue;
			}
			Room.Oxygen += Give * (Gap / Missing);
		}
	}
}

bool FOxygenAtmosphereSimulation::TryTogglePump(const FName ModuleId)
{
	FRoom* Room = FindRoomMutable(ModuleId);
	if (!Room || !IsIsolated(ModuleId))
	{
		return false;
	}

	if (Room->bPumpedOut)
	{
		const float Space = FMath::Max(0.0f, GetNominal(ModuleId) - Room->Oxygen);
		const float Transfer = FMath::Min(Space, TankStored);
		if (Transfer <= OxygenAtmospherePrivate::Epsilon)
		{
			return false;
		}

		Room->Oxygen += Transfer;
		TankStored -= Transfer;
		Room->bPumpedOut = false;
		return true;
	}

	if (Room->Oxygen <= OxygenAtmospherePrivate::Epsilon)
	{
		return false;
	}

	const float Space = FMath::Max(0.0f, TankCapacity - TankStored);
	const float Transfer = FMath::Min(Room->Oxygen, Space);
	if (Transfer <= OxygenAtmospherePrivate::Epsilon)
	{
		return false;
	}

	Room->Oxygen -= Transfer;
	TankStored += Transfer;
	if (Room->Oxygen <= OxygenAtmospherePrivate::Epsilon)
	{
		Room->Oxygen = 0.0f;
		Room->bPumpedOut = true;
	}
	return true;
}

const FOxygenAtmosphereSimulation::FRoom* FOxygenAtmosphereSimulation::FindRoom(const FName ModuleId) const
{
	const int32 Index = FindRoomIndex(ModuleId);
	return Index == INDEX_NONE ? nullptr : &Rooms[Index];
}

bool FOxygenAtmosphereSimulation::IsIsolated(const FName ModuleId) const
{
	if (FindRoomIndex(ModuleId) == INDEX_NONE)
	{
		return false;
	}

	for (const FLink& Link : Links)
	{
		if (!Link.bOpen)
		{
			continue;
		}
		if (Link.ModuleA == ModuleId || Link.ModuleB == ModuleId)
		{
			return false;
		}
	}
	return true;
}

float FOxygenAtmosphereSimulation::GetNominal(const FName ModuleId) const
{
	const FRoom* Room = FindRoom(ModuleId);
	const float VolumeSum = TotalVolume();
	if (!Room || VolumeSum <= OxygenAtmospherePrivate::Epsilon)
	{
		return 0.0f;
	}
	return AtmosphereBudget * (Room->Volume / VolumeSum);
}

float FOxygenAtmosphereSimulation::GetSecondsRemaining(const FName ModuleId) const
{
	const int32 RoomIndex = FindRoomIndex(ModuleId);
	if (RoomIndex == INDEX_NONE)
	{
		return -1.0f;
	}

	TArray<TArray<int32>> Components;
	BuildComponents(Components);
	const TArray<int32>* Zone = nullptr;
	for (const TArray<int32>& Component : Components)
	{
		if (Component.Contains(RoomIndex))
		{
			Zone = &Component;
			break;
		}
	}
	if (!Zone)
	{
		return -1.0f;
	}

	float Oxygen = 0.0f;
	float ZoneRate = 0.0f;
	float ZoneReplenish = 0.0f;
	for (const int32 Index : *Zone)
	{
		const FRoom& Room = Rooms[Index];
		Oxygen += Room.Oxygen;
		ZoneRate += LocalBreachRate(Room);
		if (!Room.bPumpedOut)
		{
			ZoneReplenish += TankPaidRate(Room);
		}
	}
	ZoneRate += ZoneReplenish;

	if (ZoneRate <= OxygenAtmospherePrivate::Epsilon)
	{
		return -1.0f;
	}

	float ShipReplenish = 0.0f;
	for (const FRoom& Room : Rooms)
	{
		ShipReplenish += TankPaidRate(Room);
	}

	const float LocalRate = ZoneRate - ZoneReplenish;
	if (LocalRate <= OxygenAtmospherePrivate::Epsilon)
	{
		const float TankTime = ShipReplenish > OxygenAtmospherePrivate::Epsilon ? TankStored / ShipReplenish : 0.0f;
		return TankTime + Oxygen / ZoneReplenish;
	}

	const float HoleTime = Oxygen / LocalRate;
	if (ZoneReplenish <= OxygenAtmospherePrivate::Epsilon || ShipReplenish <= OxygenAtmospherePrivate::Epsilon)
	{
		return HoleTime;
	}

	const float TankTime = TankStored / ShipReplenish;
	if (HoleTime <= TankTime)
	{
		return HoleTime;
	}

	const float Left = FMath::Max(0.0f, Oxygen - LocalRate * TankTime);
	return TankTime + Left / (LocalRate + ZoneReplenish);
}

void FOxygenAtmosphereSimulation::GetZone(
	const FName ModuleId,
	float& OutOxygen,
	float& OutConsumptionPerSecond,
	int32& OutCrewCount,
	float& OutNominal) const
{
	OutOxygen = 0.0f;
	OutConsumptionPerSecond = 0.0f;
	OutCrewCount = 0;
	OutNominal = 0.0f;

	TArray<TArray<int32>> Components;
	BuildComponents(Components);
	const int32 RoomIndex = FindRoomIndex(ModuleId);
	if (RoomIndex == INDEX_NONE)
	{
		return;
	}

	for (const TArray<int32>& Component : Components)
	{
		if (!Component.Contains(RoomIndex))
		{
			continue;
		}

		for (const int32 Index : Component)
		{
			const FRoom& Room = Rooms[Index];
			OutOxygen += Room.Oxygen;
			OutNominal += GetNominal(Room.Id);
			OutCrewCount += Room.CrewCount;
			OutConsumptionPerSecond += static_cast<float>(Room.CrewCount) * BreathPerCrewPerSecond
				+ Room.ExtraDrainPerSecond
				+ Room.BreachPerSecond;
		}
		return;
	}
}

FOxygenAtmosphereSimulation::FRoom* FOxygenAtmosphereSimulation::FindRoomMutable(const FName ModuleId)
{
	const int32 Index = FindRoomIndex(ModuleId);
	return Index == INDEX_NONE ? nullptr : &Rooms[Index];
}

int32 FOxygenAtmosphereSimulation::FindRoomIndex(const FName ModuleId) const
{
	return Rooms.IndexOfByPredicate(
		[ModuleId](const FRoom& Room)
		{
			return Room.Id == ModuleId;
		});
}

FOxygenAtmosphereSimulation::FLink* FOxygenAtmosphereSimulation::FindLink(const FName ModuleA, const FName ModuleB)
{
	return Links.FindByPredicate(
		[ModuleA, ModuleB](const FLink& Link)
		{
			return OxygenAtmospherePrivate::SamePair(Link.ModuleA, Link.ModuleB, ModuleA, ModuleB);
		});
}

void FOxygenAtmosphereSimulation::BuildComponents(TArray<TArray<int32>>& OutComponents) const
{
	OutComponents.Reset();
	TArray<TArray<int32>> Adjacent;
	Adjacent.SetNum(Rooms.Num());
	for (const FLink& Link : Links)
	{
		if (!Link.bOpen)
		{
			continue;
		}
		const int32 IndexA = FindRoomIndex(Link.ModuleA);
		const int32 IndexB = FindRoomIndex(Link.ModuleB);
		if (IndexA == INDEX_NONE || IndexB == INDEX_NONE || IndexA == IndexB)
		{
			continue;
		}
		Adjacent[IndexA].Add(IndexB);
		Adjacent[IndexB].Add(IndexA);
	}

	TArray<bool> Seen;
	Seen.SetNumZeroed(Rooms.Num());
	for (int32 Start = 0; Start < Rooms.Num(); ++Start)
	{
		if (Seen[Start])
		{
			continue;
		}

		TArray<int32> Component;
		TArray<int32> Stack;
		Stack.Add(Start);
		Seen[Start] = true;
		while (Stack.Num() > 0)
		{
			const int32 Current = Stack.Pop();
			Component.Add(Current);
			for (const int32 Neighbor : Adjacent[Current])
			{
				if (!Seen[Neighbor])
				{
					Seen[Neighbor] = true;
					Stack.Add(Neighbor);
				}
			}
		}
		OutComponents.Add(MoveTemp(Component));
	}
}

void FOxygenAtmosphereSimulation::EqualizeConnectedRooms()
{
	TArray<TArray<int32>> Components;
	BuildComponents(Components);
	for (const TArray<int32>& Component : Components)
	{
		if (Component.Num() < 2)
		{
			continue;
		}

		float OxygenSum = 0.0f;
		float VolumeSum = 0.0f;
		for (const int32 Index : Component)
		{
			OxygenSum += Rooms[Index].Oxygen;
			VolumeSum += Rooms[Index].Volume;
			Rooms[Index].bPumpedOut = false;
		}
		if (VolumeSum <= OxygenAtmospherePrivate::Epsilon)
		{
			continue;
		}
		for (const int32 Index : Component)
		{
			Rooms[Index].Oxygen = OxygenSum * (Rooms[Index].Volume / VolumeSum);
		}
	}
}

float FOxygenAtmosphereSimulation::TotalVolume() const
{
	float VolumeSum = 0.0f;
	for (const FRoom& Room : Rooms)
	{
		VolumeSum += FMath::Max(0.0f, Room.Volume);
	}
	return VolumeSum;
}
