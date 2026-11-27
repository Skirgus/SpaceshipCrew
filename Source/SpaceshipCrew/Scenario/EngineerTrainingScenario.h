#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "EngineerTrainingScenario.generated.h"

class UScenarioDefinition;

/** Собирает шаги урока инженера в переданный ассет. После этого их правят в редакторе. */
UCLASS()
class SPACESHIPCREW_API UEngineerTrainingScenario : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Scenario")
	static void FillEngineerTraining(UScenarioDefinition* Scenario);
};
