#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WiringFault.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Метка рваного жгута на общей трассе.
 * Провода горизонтальны вдоль стены, ось на ShipWiringRun::CenterLocalZ — выше двери.
 * Жгут виден, пока проводка порвана. Под током на разрыве искрит.
 * После снятия питания искра гаснет, жгут остаётся.
 * Непотушенная искра становится пожаром: огнетушитель гасит огонь, сервисный инструмент убирает жгут.
 */
UCLASS(Blueprintable)
class SPACESHIPCREW_API AWiringFault : public AActor
{
	GENERATED_BODY()

public:
	AWiringFault();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void Configure(FName InModuleInstanceId);

	UFUNCTION(BlueprintPure, Category = "Wiring")
	FName GetModuleInstanceId() const { return ModuleInstanceId; }

	/** Огнетушитель. Проводку и пробоину не чинит. */
	bool ApplyExtinguish(float DeltaSeconds);

	/** Сервисный инструмент. Пока модуль горит, ничего не делает. */
	bool ApplyService(float DeltaSeconds, float RateScale);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wiring")
	FName ModuleInstanceId = NAME_None;

private:
	void TryRegisterBreak();
	void ApplyVisual(float DeltaSeconds);
	void TintMesh(UStaticMeshComponent* Mesh, const FLinearColor& Color) const;

	UPROPERTY(VisibleAnywhere, Category = "Wiring")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, Category = "Wiring")
	TObjectPtr<UStaticMeshComponent> SootMesh;

	UPROPERTY(VisibleAnywhere, Category = "Wiring")
	TObjectPtr<UStaticMeshComponent> ContactMesh;

	UPROPERTY(VisibleAnywhere, Category = "Wiring")
	TArray<TObjectPtr<UStaticMeshComponent>> Cables;

	UPROPERTY(VisibleAnywhere, Category = "Wiring")
	TArray<TObjectPtr<UStaticMeshComponent>> Sparks;

	UPROPERTY(VisibleAnywhere, Category = "Wiring")
	TArray<TObjectPtr<UStaticMeshComponent>> Flames;

	UPROPERTY(VisibleAnywhere, Category = "Wiring")
	TObjectPtr<UBoxComponent> RepairVolume;

	UPROPERTY(VisibleAnywhere, Category = "Wiring")
	TObjectPtr<UPointLightComponent> SparkLight;

	UPROPERTY(VisibleAnywhere, Category = "Wiring")
	TObjectPtr<UPointLightComponent> FireLight;

	TArray<FVector> SparkBases;
	TArray<FVector> FlameBases;
	bool bRegistered = false;
	bool bSawSpark = false;
	bool bSawFire = false;
	float VisualTime = 0.0f;
};
