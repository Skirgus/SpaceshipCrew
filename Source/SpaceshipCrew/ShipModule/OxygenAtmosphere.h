#pragma once

#include "CoreMinimal.h"

/**
 * Запас кислорода без мира: отсеки, двери, бак и откачка.
 * Открытая дверь смешивает воздух пропорционально объёму.
 * Закрытая оставляет долю в отсеке. Откачка возможна только у изолированного модуля.
 * Пробоина за закрытой дверью ест только этот отсек: бак её не оплачивает и не восполняет.
 * В начале отсеки заполнены, в баке лежит такой же запас на дыхание, и столько же места пустое — туда уходит откачка.
 */
class FOxygenAtmosphereSimulation
{
public:
	struct FRoom
	{
		FName Id;
		float Volume = 1.0f;
		float Oxygen = 0.0f;
		bool bPumpedOut = false;
		float ExtraDrainPerSecond = 0.0f;
		/** Дыра в корпусе. В изолированном отсеке не проходит через бак. */
		float BreachPerSecond = 0.0f;
		int32 CrewCount = 0;
	};

	struct FLink
	{
		FName ModuleA;
		FName ModuleB;
		bool bOpen = true;
	};

	void Initialize(TArray<FRoom> InRooms, TArray<FLink> InLinks, float InTankCapacity, float InBreathPerCrewPerSecond = 1.0f);

	void SetLinkOpen(FName ModuleA, FName ModuleB, bool bOpen);
	void SetCrewCount(FName ModuleId, int32 Count);
	void SetExtraDrain(FName ModuleId, float UnitsPerSecond);
	void SetBreachDrain(FName ModuleId, float UnitsPerSecond);
	void Tick(float DeltaSeconds);

	/** Откачать весь воздух в бак или закачать обратно. false, если модуль не изолирован или переносить нечего. */
	bool TryTogglePump(FName ModuleId);

	float GetTankStored() const { return TankStored; }
	float GetTankCapacity() const { return TankCapacity; }
	float GetBreathPerCrewPerSecond() const { return BreathPerCrewPerSecond; }

	/**
	 * Сколько секунд зона ещё дышит.
	 * Пока в баке есть запас, он покрывает расход неоткачанных отсеков. -1, если расхода нет.
	 */
	float GetSecondsRemaining(FName ModuleId) const;

	const FRoom* FindRoom(FName ModuleId) const;
	bool IsIsolated(FName ModuleId) const;
	float GetNominal(FName ModuleId) const;

	/** Сумма воздуха, расхода и номинала по открытой зоне, в которую входит модуль. */
	void GetZone(
		FName ModuleId,
		float& OutOxygen,
		float& OutConsumptionPerSecond,
		int32& OutCrewCount,
		float& OutNominal) const;

	const TArray<FRoom>& GetRooms() const { return Rooms; }

private:
	FRoom* FindRoomMutable(FName ModuleId);
	int32 FindRoomIndex(FName ModuleId) const;
	FLink* FindLink(FName ModuleA, FName ModuleB);
	void BuildComponents(TArray<TArray<int32>>& OutComponents) const;
	void EqualizeConnectedRooms();
	float TotalVolume() const;
	/** Дыхание и пожар. Пробоина входит сюда только пока отсек сообщается с кораблём. */
	float TankPaidRate(const FRoom& Room) const;
	/** Пробоина изолированного отсека: списывается с него и баком не покрывается. */
	float LocalBreachRate(const FRoom& Room) const;

	TArray<FRoom> Rooms;
	TArray<FLink> Links;
	float TankCapacity = 0.0f;
	float TankStored = 0.0f;
	/** Кислород, который при старте лежит в отсеках. Номинал комнаты — доля этого бюджета. */
	float AtmosphereBudget = 0.0f;
	float BreathPerCrewPerSecond = 1.0f;
};
