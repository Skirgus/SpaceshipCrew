#pragma once

#include "CoreMinimal.h"
#include "ShipBuilder/ShipBuilderDomainGlue.h"
#include "Subsystems/WorldSubsystem.h"
#include "ScenarioDirector.generated.h"

class AActor;
class UScenarioDefinition;
class UScenarioRadioWidget;
class UShipModuleCatalog;
struct FShipBuilderDraftConfig;

/**
 * Проигрыватель сценария одного мира.
 * Шаг создаёт факты и показывает реплики. Переход — когда условие шага истинно.
 */
UCLASS()
class SPACESHIPCREW_API UScenarioDirector : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void Start(
		UScenarioDefinition* Definition,
		const FShipBuilderDraftConfig& Draft,
		const UShipModuleCatalog& Catalog,
		AActor* Hull);

	bool GetPlacement(FName ModuleId, FShipBuilderModuleWorldPlacement& OutPlacement) const;
	AActor* GetHull() const { return HullActor.Get(); }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bRunning || RadioWidget != nullptr; }

private:
	void EnterStep();
	void ShowStep() const;
	void ReturnToMenu();

	UPROPERTY()
	TObjectPtr<UScenarioDefinition> Scenario;

	UPROPERTY()
	TObjectPtr<UScenarioRadioWidget> RadioWidget;

	TMap<FName, FShipBuilderModuleWorldPlacement> Placements;
	TWeakObjectPtr<AActor> HullActor;
	int32 StepIndex = 0;
	float StepAge = 0.0f;
	bool bRunning = false;
};
