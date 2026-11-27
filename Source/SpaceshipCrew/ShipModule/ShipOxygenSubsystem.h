#pragma once

#include "CoreMinimal.h"
#include "OxygenAtmosphere.h"
#include "Subsystems/WorldSubsystem.h"
#include "ShipOxygenSubsystem.generated.h"

class AModuleDoor;
class UShipModuleCatalog;
struct FShipBuilderDraftConfig;

/** Сводка зоны, в которой стоит панель или член экипажа. */
struct FShipOxygenZoneStatus
{
	float Oxygen = 0.0f;
	float ConsumptionPerSecond = 0.0f;
	float SecondsRemaining = -1.0f;
	int32 CrewCount = 0;
	float TankStored = 0.0f;
	float TankCapacity = 0.0f;
	/** Доля ёмкости бака, которая приходится на объём этой зоны. */
	float Nominal = 0.0f;
	bool bInsideModule = false;
};

/** Один блок на плане палубы. Бак рисуется отдельно и не задаёт палубу. */
struct FShipOxygenModuleView
{
	FName InstanceId;
	FText DisplayName;
	FIntVector GridPos = FIntVector::ZeroValue;
	FIntVector CellSize = FIntVector(1, 1, 1);
	bool bTank = false;
	float Oxygen = 0.0f;
	float Nominal = 0.0f;
	float Fill = 0.0f;
	bool bIsolated = false;
	bool bPumpedOut = false;
};

/**
 * Кислород одного корабля в мире тренировки.
 * Конструктор корпус не включает: запас считается только после BindShip.
 */
UCLASS()
class SPACESHIPCREW_API UShipOxygenSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void BindShip(
		const FShipBuilderDraftConfig& Draft,
		const UShipModuleCatalog& Catalog,
		AActor* Hull);

	bool IsBound() const { return bBound; }

	FShipOxygenZoneStatus GetZoneAtLocation(const FVector& WorldLocation) const;

	/** Палуба внутреннего модуля под точкой. Бак палубой не считается. */
	bool GetDeckZAtLocation(const FVector& WorldLocation, int32& OutDeckZ) const;

	void GetSchematic(TArray<FShipOxygenModuleView>& OutModules) const;
	bool TryTogglePump(FName ModuleInstanceId);
	/** Отсек стравлен откачкой. В нём сервисный инструмент идёт медленнее. */
	bool IsModulePumpedOut(FName ModuleInstanceId) const;

	/** Канал расхода для будущего пожара, единицы в секунду. Бак покрывает его и в закрытом отсеке. */
	void SetExtraDrain(FName ModuleInstanceId, float UnitsPerSecond);

	/** Пробоина. За закрытой дверью списывается только с этого отсека. */
	void SetBreachDrain(FName ModuleInstanceId, float UnitsPerSecond);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual void Deinitialize() override;

private:
	struct FTrackedRoom
	{
		FName InstanceId;
		FText DisplayName;
		FIntVector GridPos = FIntVector::ZeroValue;
		FIntVector CellSize = FIntVector(1, 1, 1);
		FBox Bounds = FBox(ForceInit);
	};

	struct FTrackedTank
	{
		FName InstanceId;
		FText DisplayName;
		FIntVector GridPos = FIntVector::ZeroValue;
		FIntVector CellSize = FIntVector(1, 1, 1);
		float Capacity = 0.0f;
	};

	struct FTrackedDoor
	{
		TWeakObjectPtr<AModuleDoor> Door;
		FName ModuleA;
		FName ModuleB;
	};

	UFUNCTION()
	void HandleDoorStateChanged(bool bIsOpen);

	void UnbindDoors();
	void RecountCrew();
	void RefreshDoorLinks();
	int32 FindRoomIndexAtLocation(const FVector& WorldLocation) const;

	FOxygenAtmosphereSimulation Sim;
	TArray<FTrackedRoom> Rooms;
	TArray<FTrackedTank> Tanks;
	TArray<FTrackedDoor> Doors;
	bool bBound = false;
};
