#pragma once

#include "CoreMinimal.h"
#include "ScenarioNode.h"
#include "ScenarioFact.generated.h"

class UShipPowerSubsystem;

/**
 * Факт, который шаг создаёт в мире.
 * Корабль реагирует на него сам. Сценарий только вызывает Apply через TickFact.
 */
UCLASS(Abstract, Blueprintable)
class SPACESHIPCREW_API UScenarioFact : public UScenarioNode
{
	GENERATED_BODY()

public:
	/** Повторяется, пока факт не встанет. Повторный вызов после этого ничего не делает. */
	void TickFact(UWorld* World, float DeltaSeconds);

	bool IsApplied() const { return bApplied; }

protected:
	virtual void Apply(UWorld* World, float DeltaSeconds);

	bool bApplied = false;
};

/** Пробоина на грани модуля. Может ждать, пока реактор войдёт в останов. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioFact_Breach : public UScenarioFact
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Fact", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	UPROPERTY(EditAnywhere, Category = "Fact")
	EScenarioFace Face = EScenarioFace::Left;

	UPROPERTY(EditAnywhere, Category = "Fact", meta = (ClampMin = "1", ClampMax = "5"))
	int32 Severity = 5;

	/** Дыра появляется в окне останова, а не в момент входа в шаг. */
	UPROPERTY(EditAnywhere, Category = "Fact")
	bool bWaitForReactorShutdown = false;

protected:
	virtual void Apply(UWorld* World, float DeltaSeconds) override;
};

/** Рваный жгут. Питание модуля не снимает: под током он искрит. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioFact_WiringFault : public UScenarioFact
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Fact", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	UPROPERTY(EditAnywhere, Category = "Fact")
	EScenarioFace Face = EScenarioFace::Left;

protected:
	virtual void Apply(UWorld* World, float DeltaSeconds) override;
};

/**
 * Целостность реактора.
 * HoldAtZeroSeconds > 0 сначала гасит машину, затем ставит Integrity.
 */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioFact_ReactorIntegrity : public UScenarioFact
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Fact", meta = (ClampMin = "0", ClampMax = "100"))
	float Integrity = 55.0f;

	UPROPERTY(EditAnywhere, Category = "Fact", meta = (ClampMin = "0"))
	float HoldAtZeroSeconds = 0.0f;

protected:
	virtual void Apply(UWorld* World, float DeltaSeconds) override;

	bool bHoldingZero = false;
	float HeldSeconds = 0.0f;
};

/** Включить или выключить модуль на плане, если он сейчас в другом положении. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioFact_ModulePower : public UScenarioFact
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Fact", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	UPROPERTY(EditAnywhere, Category = "Fact")
	bool bPowered = true;

protected:
	virtual void Apply(UWorld* World, float DeltaSeconds) override;
};

/** Горелка, огнетушитель и сервисный инструмент в шкафу инженерного отсека. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioFact_EngineerTools : public UScenarioFact
{
	GENERATED_BODY()

protected:
	virtual void Apply(UWorld* World, float DeltaSeconds) override;
};
