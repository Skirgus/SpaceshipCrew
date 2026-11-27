#pragma once

#include "CoreMinimal.h"
#include "UObject/PropertyText.h"
#include "ScenarioNode.generated.h"

/** Грань модуля в его локальных осях. Список в редакторе, не строка. */
UENUM(BlueprintType)
enum class EScenarioFace : uint8
{
	Front UMETA(DisplayName = "Перед"),
	Back UMETA(DisplayName = "Зад"),
	Left UMETA(DisplayName = "Лево"),
	Right UMETA(DisplayName = "Право")
};

UENUM(BlueprintType)
enum class EScenarioSpeaker : uint8
{
	Captain UMETA(DisplayName = "Капитан"),
	Dispatcher UMETA(DisplayName = "Диспетчер")
};

/** Режим реактора для условий. Совпадает с симуляцией питания. */
UENUM(BlueprintType)
enum class EScenarioReactorMode : uint8
{
	Idle UMETA(DisplayName = "Холостой"),
	Nominal UMETA(DisplayName = "Номинал"),
	Boost UMETA(DisplayName = "Форсаж"),
	Overload UMETA(DisplayName = "Перегрузка"),
	Shutdown UMETA(DisplayName = "Останов")
};

/**
 * Общий корень факта и условия.
 * Модуль выбирается из InstanceId чертежа TrainingVessel, а не вводится по памяти.
 */
UCLASS(Abstract, Blueprintable, EditInlineNew, DefaultToInstanced)
class SPACESHIPCREW_API UScenarioNode : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION()
	TArray<FPropertyTextFName> GetModuleOptions() const;
};
