#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ModuleDamage.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Повреждение внутри модуля. Ступени 0…5, горелка вызывает ApplyRepair.
 * Утечка пишется в UShipOxygenSubsystem::SetBreachDrain и заменяет прежний расход модуля,
 * поэтому в одном отсеке рассчитана одна пробоина.
 * Наследник в Blueprint задаёт меш, материал и эффект утечки.
 */
UCLASS(Abstract, Blueprintable)
class SPACESHIPCREW_API AModuleDamage : public AActor
{
	GENERATED_BODY()

public:
	AModuleDamage();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Выставить отсек и начальную ступень до FinishSpawning. */
	void Configure(FName InModuleInstanceId, int32 InSeverity);

	/** Горелка держит луч. На ступени 0 ничего не делает. */
	UFUNCTION(BlueprintCallable, Category = "Damage")
	void ApplyRepair(float DeltaSeconds);

	UFUNCTION(BlueprintPure, Category = "Damage")
	int32 GetSeverity() const { return Severity; }

	UFUNCTION(BlueprintPure, Category = "Damage")
	float GetRepairProgress() const { return RepairProgress; }

	UFUNCTION(BlueprintPure, Category = "Damage")
	FName GetModuleInstanceId() const { return ModuleInstanceId; }

	/** 1 / 2 / 4 / 8 / 12 ед/с для ступеней 1…5. На 0 — ноль. */
	UFUNCTION(BlueprintPure, Category = "Damage")
	static float LeakRateForSeverity(int32 InSeverity);

	/**
	 * Копит прогресс и снимает ступени. true, если ступень изменилась.
	 * SecondsPerLevel <= 0 не двигает состояние.
	 */
	static bool AdvanceRepair(int32& InSeverity, float& InRepairProgress, float DeltaSeconds, float SecondsPerLevel);

	UFUNCTION(BlueprintNativeEvent, Category = "Damage")
	float GetLeakRatePerSecond() const;

	UFUNCTION(BlueprintNativeEvent, Category = "Damage")
	void OnSeverityChanged(int32 NewSeverity);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage", meta = (ClampMin = "0", ClampMax = "5"))
	int32 Severity = 5;

	/** Сколько секунд контакта горелки снимает одну ступень. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage", meta = (ClampMin = "0.05"))
	float SecondsToRepairOneLevel = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage")
	FName ModuleInstanceId = NAME_None;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Damage")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Damage")
	TObjectPtr<UStaticMeshComponent> BreachMesh;

	/** Объём луча внутрь комнаты, перед панелью. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Damage")
	TObjectPtr<UBoxComponent> RepairVolume;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Damage")
	TObjectPtr<UNiagaraComponent> LeakVFX;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Damage")
	TObjectPtr<UPointLightComponent> LeakLight;

	/** Короткие штрихи потока. Локальный −Y — внутрь комнаты, дыра в нуле. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Damage")
	TArray<TObjectPtr<UStaticMeshComponent>> AirStreaks;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BreachMID;

	/** 0 — заделано, 1 — пятая ступень. Учитывает прогресс внутри ступени. */
	float GetOpenness() const;

private:
	void EnsureVisualMaterial();
	void ApplySeverityVisual();
	void PublishLeak() const;
	void SetupBreachSurface();
	void SilenceFountain();
	void RespawnStreak(int32 Index);
	void UpdateAirflow(float DeltaSeconds);

	float RepairProgress = 0.0f;

	struct FAirStreakState
	{
		FVector Start = FVector::ZeroVector;
		float Age = 0.0f;
		float Duration = 1.0f;
	};

	TArray<FAirStreakState> StreakStates;
	bool bAirflowMaterialReady = false;
	static constexpr int32 AirStreakCount = 12;
};

/** Пробоина корпуса. Blueprint может подменить меш, материал и Niagara. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API AHullBreach : public AModuleDamage
{
	GENERATED_BODY()

public:
	AHullBreach();
};
