#pragma once

#include "CoreMinimal.h"
#include "PowerGridSimulation.h"
#include "Subsystems/WorldSubsystem.h"
#include "ShipPowerSubsystem.generated.h"

class AModuleDoor;
class APointLight;
class UShipModuleCatalog;
struct FShipBuilderDraftConfig;

/** Один модуль загруженного корабля. Расход читается и у модуля без объёма, и у реактора. */
struct FShipPowerModuleView
{
	FName InstanceId;
	FText DisplayName;
	EShipModuleType Type = EShipModuleType::Corridor;
	bool bHasInterior = false;
	FIntVector GridPos = FIntVector::ZeroValue;
	FIntVector CellSize = FIntVector(1, 1, 1);
	float Consumption = 0.0f;
	bool bPowered = false;
	/** Ток от реактора доходит. Снятый с плана модуль всё ещё может быть достигнут. */
	bool bReached = false;
	bool bSupplied = false;
	/** Мостик и реактор с плана не снимаются и предпросмотра не дают. */
	bool bCanToggle = false;
	bool bWiringBroken = false;
	bool bSparking = false;
	bool bOnFire = false;
	/** Боевой модуль на живом пути, доля канала ниже его счёта. */
	bool bUnderfed = false;
	/** Открытая пробоина корпуса в этом модуле. */
	bool bHullBreach = false;
	float EquipmentIntegrity = 100.0f;
};

/**
 * Электричество одного корабля в полёте.
 * Собирает FPowerGridSimulation из того же чертежа, что и кислород, и тикает её.
 * Оценка конструктора «100, если реактор есть» сюда не подставляется.
 * Выключенные и недокормленные щиты пробоину не создают.
 * Снятый с питания или отрезанный модуль не двигает свои двери и не откачивает воздух.
 * В отсеке с объёмом без тока горят только дежурные лампы.
 */
UCLASS()
class SPACESHIPCREW_API UShipPowerSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void BindShip(
		const FShipBuilderDraftConfig& Draft,
		const UShipModuleCatalog& Catalog,
		AActor* Hull);

	bool IsBound() const { return bBound; }

	/** Ноль, пока на чертеже нет модуля реактора. Иначе выход симуляции, не константа конструктора. */
	float GetReactorOutput() const;
	float GetCombatPool() const;
	float GetHeat() const;
	float GetBreakdownPercent() const;
	FPowerGridSimulation::EMode GetMode() const;
	bool IsReactorOnFire() const;
	/** Пожар остановил реактор. Пуск закрыт, пока его не починят. */
	bool IsReactorScrammed() const;
	float GetModuleConsumption(FName ModuleInstanceId) const;
	void GetModules(TArray<FShipPowerModuleView>& OutModules) const;

	/**
	 * Пул после клика по модулю, состояние не меняется.
	 * false у мостика, реактора и неизвестного модуля.
	 */
	bool PreviewTogglePool(FName ModuleInstanceId, float& OutPool) const;
	/** false, пока корабль не привязан или на нём нет реактора. Режим не меняет. */
	bool PreviewMode(FPowerGridSimulation::EMode InMode, FPowerGridSimulation::FModePreview& Out) const;

	float GetChannelDeficit(FPowerGridSimulation::EChannel Channel) const;
	bool IsModuleSupplied(FName ModuleInstanceId) const;

	/**
	 * Двери и откачка этого модуля.
	 * false, если он снят с питания или до реактора нет пути.
	 * Пока корабль не привязан, системы не глушатся.
	 */
	bool CanModuleRunLocalSystems(FName ModuleInstanceId) const;

	/**
	 * Свет отсека с объёмом. false, если ламп нет: модуль без объёма или корабль не привязан.
	 * Запитанный отсек горит основным светом. Обесточенный — только дежурным.
	 */
	bool GetCompartmentLighting(FName ModuleInstanceId, bool& bOutMainOn, bool& bOutEmergencyOn) const;

	bool TryToggleModulePower(FName ModuleInstanceId);
	bool TrySetCaptainShares(float Shields, float Weapons, float Engines);
	void SetMode(FPowerGridSimulation::EMode InMode);
	void SetReactorIntegrity(float InIntegrity);
	bool SetWiringBroken(FName ModuleInstanceId, bool bBroken);
	bool IsWiringBroken(FName ModuleInstanceId) const;
	bool IsSparking(FName ModuleInstanceId) const;
	bool IsModuleOnFire(FName ModuleInstanceId) const;
	float GetEquipmentIntegrity(FName ModuleInstanceId) const;
	float GetReactorIntegrity() const;
	bool ApplyExtinguish(FName ModuleInstanceId, float DeltaSeconds);
	bool ApplyServiceRepair(FName ModuleInstanceId, float DeltaSeconds, float RateScale = 1.0f);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual void Deinitialize() override;

private:
	struct FTrackedModule
	{
		FName InstanceId;
		FText DisplayName;
		FIntVector GridPos = FIntVector::ZeroValue;
		FIntVector CellSize = FIntVector(1, 1, 1);
		EShipModuleType Type = EShipModuleType::Corridor;
		bool bHasInterior = false;
	};

	struct FTrackedDoor
	{
		TWeakObjectPtr<AModuleDoor> Door;
		FName ModuleA;
		FName ModuleB;
	};

	struct FCompartmentLamp
	{
		FName InstanceId;
		float MainRadius = 1200.0f;
		TWeakObjectPtr<APointLight> Main;
		TWeakObjectPtr<APointLight> Emergency;
	};

	UFUNCTION()
	void HandleDoorStateChanged(bool bIsOpen);

	void UnbindDoors();
	void RefreshDoorLinks();
	void DestroyCompartmentLamps();
	void RefreshCompartmentLights();

	FPowerGridSimulation Sim;
	TArray<FTrackedModule> Modules;
	TArray<FTrackedDoor> Doors;
	TArray<FCompartmentLamp> Lamps;
	bool bBound = false;
	bool bHasReactor = false;
};
