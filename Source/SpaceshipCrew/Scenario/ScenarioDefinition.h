#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ScenarioCondition.h"
#include "ScenarioFact.h"
#include "ScenarioDefinition.generated.h"

USTRUCT(BlueprintType)
struct FScenarioLine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Scenario")
	EScenarioSpeaker Speaker = EScenarioSpeaker::Captain;

	UPROPERTY(EditAnywhere, Category = "Scenario", meta = (MultiLine = true))
	FText Text;
};

USTRUCT(BlueprintType)
struct FScenarioStep
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Scenario")
	FName Id;

	UPROPERTY(EditAnywhere, Category = "Scenario")
	TArray<FScenarioLine> Lines;

	UPROPERTY(EditAnywhere, Instanced, Category = "Scenario")
	TArray<TObjectPtr<UScenarioFact>> Create;

	UPROPERTY(EditAnywhere, Instanced, Category = "Scenario")
	TObjectPtr<UScenarioCondition> Done;

	/** После выполнения шага тренировка возвращает в меню. */
	UPROPERTY(EditAnywhere, Category = "Scenario")
	bool bReturnToMenu = false;
};

/**
 * Сценарий: упорядоченные шаги.
 * Шаг создаёт факты и говорит реплики. Следующий шаг начинается, когда Done истинно.
 */
UCLASS(BlueprintType)
class SPACESHIPCREW_API UScenarioDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Scenario", meta = (TitleProperty = "Id"))
	TArray<FScenarioStep> Steps;
};
