#pragma once

#include "CoreMinimal.h"
#include "EquippableItem.h"
#include "ServiceTool.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Сервисный инструмент. Чинит рваный жгут и поднимает целостность техники, в том числе реактора.
 * Пробоину корпуса не заделывает. В стравленном отсеке ступени идут медленнее.
 * Горящий узел и горящую машину реактора сначала гасят огнетушителем.
 */
UCLASS(Blueprintable)
class SPACESHIPCREW_API AServiceTool : public AEquippableItem
{
	GENERATED_BODY()

public:
	AServiceTool();

	virtual void BeginPlay() override;

	/** 1 в атмосфере, ниже единицы в стравленном отсеке. */
	static constexpr float VacuumRepairRate = 0.4f;
	static float RepairRateScale(bool bPumpedOut);

	bool CanAffectTarget(const AActor* Target) const;

	virtual void OnPrimaryUse_Implementation(APawn* User) override;
	virtual void TickPrimaryUse_Implementation(APawn* User, float DeltaSeconds) override;
	virtual void EndPrimaryUse_Implementation(APawn* User) override;
	virtual void UpdateUseAim(APawn* User) override;

private:
	void AimTipAtView(APawn* User);
	FVector GetTipWorldLocation() const;
	void UpdateServiceArc(const FVector& TipWorld, const FVector& TargetWorld);
	void HideServiceArc();

	UPROPERTY(VisibleAnywhere, Category = "Item|VFX")
	TArray<TObjectPtr<UStaticMeshComponent>> ArcSegments;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ArcMaterial;

	float UseTraceDistance = 220.0f;
	static constexpr int32 ArcSegmentCount = 10;
	static constexpr float TipLocalZ = 18.0f;
};
