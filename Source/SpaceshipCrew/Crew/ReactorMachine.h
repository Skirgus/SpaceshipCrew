#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ReactorMachine.generated.h"

class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/** Что сейчас читается на машине реактора. Считается из симуляции, не из пульта режимов. */
struct FReactorMachineLook
{
	/** Ровное или режимное свечение активной зоны. На останове и при 100% поломки гаснет. */
	bool bCoreLit = false;
	/** Холостой или номинал на целой машине: лампы спокойные. */
	bool bCalmLamps = false;
	/** Форсаж: зона ярче и теплее. */
	bool bCoreWarm = false;
	/** Перегрузка: пульс зоны. */
	bool bCorePulse = false;
	/** С 30% поломки свечение неровное. */
	bool bUnevenGlow = false;
	/** Перегрузка: янтарные маяки на кожухе. */
	bool bAmberBeacons = false;
	/** С 30% поломки горит лампа предупреждения. */
	bool bWarningLamp = false;
	/** С 30% поломки трещина кожуха. На мёртвой машине остаётся. */
	bool bCrack = false;
	/** С 60% поломки открытые панели. */
	bool bOpenPanels = false;
	/** С 60% поломки копоть. */
	bool bSoot = false;
	/** С 60% поломки искры на кожухе, пока зона ещё светится. */
	bool bCasingSparks = false;
	/** Пожар на машине. */
	bool bOnFire = false;
	/** Аварийный останов: зона тёмная, дежурный свет отсека живёт отдельно. */
	bool bShutdown = false;
	/** Поломка 100%: мёртвая машина без свечения. */
	bool bDead = false;

	bool operator==(const FReactorMachineLook& Other) const
	{
		return bCoreLit == Other.bCoreLit
			&& bCalmLamps == Other.bCalmLamps
			&& bCoreWarm == Other.bCoreWarm
			&& bCorePulse == Other.bCorePulse
			&& bUnevenGlow == Other.bUnevenGlow
			&& bAmberBeacons == Other.bAmberBeacons
			&& bWarningLamp == Other.bWarningLamp
			&& bCrack == Other.bCrack
			&& bOpenPanels == Other.bOpenPanels
			&& bSoot == Other.bSoot
			&& bCasingSparks == Other.bCasingSparks
			&& bOnFire == Other.bOnFire
			&& bShutdown == Other.bShutdown
			&& bDead == Other.bDead;
	}

	bool operator!=(const FReactorMachineLook& Other) const
	{
		return !(*this == Other);
	}
};

/**
 * Маркеры машины реактора по режиму и поломке.
 * Стоит на уже поставленном меше и читает UShipPowerSubsystem.
 * Огнетушитель и сервисный инструмент попадают в корпус машины целиком.
 */
UCLASS(Blueprintable)
class SPACESHIPCREW_API AReactorMachine : public AActor
{
	GENERATED_BODY()

public:
	AReactorMachine();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** InMachineMesh — ISM машины, чтобы гасить её собственное свечение на останове и при 100%. */
	void Configure(FName InModuleInstanceId, UInstancedStaticMeshComponent* InMachineMesh = nullptr);

	UFUNCTION(BlueprintPure, Category = "Reactor")
	FName GetModuleInstanceId() const { return ModuleInstanceId; }

	FReactorMachineLook GetLook() const { return Look; }

	/** Огнетушитель. Целостность не возвращает. */
	bool ApplyExtinguish(float DeltaSeconds);

	/** Сервисный инструмент. Пока машина горит, ничего не делает. */
	bool ApplyService(float DeltaSeconds, float RateScale);

	/** Корпус машины, сам актор или пульт на консоли. */
	static AReactorMachine* ResolveFromHit(const FHitResult& Hit);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactor")
	FName ModuleInstanceId = NAME_None;

private:
	FReactorMachineLook ComputeLook() const;
	void ApplyLook(float DeltaSeconds);
	void ApplyCoreMaterials();
	void TintMesh(UStaticMeshComponent* Mesh, const FLinearColor& Color) const;
	void SetMeshColor(UStaticMeshComponent* Mesh, const FLinearColor& Color) const;
	void ShowMesh(UStaticMeshComponent* Mesh, bool bShow) const;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TArray<TObjectPtr<UStaticMeshComponent>> CalmLamps;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TArray<TObjectPtr<UStaticMeshComponent>> GlowCards;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TArray<TObjectPtr<UStaticMeshComponent>> Beacons;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TObjectPtr<UStaticMeshComponent> WarningLamp;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TArray<TObjectPtr<UStaticMeshComponent>> Cracks;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TArray<TObjectPtr<UStaticMeshComponent>> OpenPanels;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TArray<TObjectPtr<UStaticMeshComponent>> Soot;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TArray<TObjectPtr<UStaticMeshComponent>> Sparks;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TArray<TObjectPtr<UStaticMeshComponent>> Flames;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TObjectPtr<UPointLightComponent> CoreLight;

	UPROPERTY(VisibleAnywhere, Category = "Reactor")
	TObjectPtr<UPointLightComponent> FireLight;

	TWeakObjectPtr<UInstancedStaticMeshComponent> MachineMesh;
	TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;
	TObjectPtr<UMaterialInterface> DarkMaterial;
	bool bCachedMaterials = false;

	TArray<FVector> GlowBases;
	TArray<FVector> BeaconBases;
	TArray<FVector> SparkBases;
	TArray<FVector> FlameBases;

	FReactorMachineLook Look;
	float VisualTime = 0.0f;
};
