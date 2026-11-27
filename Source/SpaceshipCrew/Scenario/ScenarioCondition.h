#pragma once

#include "CoreMinimal.h"
#include "ScenarioNode.h"
#include "UsableEquipment.h"
#include "ScenarioCondition.generated.h"

/** Условие, по которому шаг считается решённым. Смотрит на факты мира, не на дерево тревоги. */
UCLASS(Abstract, Blueprintable)
class SPACESHIPCREW_API UScenarioCondition : public UScenarioNode
{
	GENERATED_BODY()

public:
	virtual bool IsTrue(UWorld* World);
	virtual FText GetStatus(UWorld* World) const;
};

/** Enter. Для брифа и экрана конца. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_Confirm : public UScenarioCondition
{
	GENERATED_BODY()

public:
	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/** Игрок занял оборудование этого класса. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_UsingEquipment : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition")
	TSubclassOf<AUsableEquipment> EquipmentClass;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/** Игрок внутри объёма модуля. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_InsideModule : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/** Модуль был снят с питания и снова включён. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_PowerCycled : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;

private:
	bool bSawOff = false;
};

/**
 * Режим реактора.
 * Если bRequirePrior, целевой режим засчитывается только после Prior.
 */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_ReactorMode : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition")
	EScenarioReactorMode Target = EScenarioReactorMode::Nominal;

	UPROPERTY(EditAnywhere, Category = "Condition")
	bool bRequirePrior = false;

	UPROPERTY(EditAnywhere, Category = "Condition", meta = (EditCondition = "bRequirePrior"))
	EScenarioReactorMode Prior = EScenarioReactorMode::Idle;

	/** Пока машина горит, шаг не закрывается. */
	UPROPERTY(EditAnywhere, Category = "Condition")
	bool bRejectWhileReactorOnFire = false;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;

private:
	bool bSawPrior = false;
};

/** Горелка, огнетушитель и сервисный инструмент забраны из шкафа в инвентарь. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_EngineerTools : public UScenarioCondition
{
	GENERATED_BODY()

public:
	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/** Все кислородные двери модуля закрыты. Открытая дверь в любой соседний отсек не считается. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_ModuleIsolated : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/** Ступень пробоины модуля не выше порога. Нет дыры — ступень 0. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_BreachSeverity : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	UPROPERTY(EditAnywhere, Category = "Condition", meta = (ClampMin = "0", ClampMax = "5"))
	int32 MaxSeverity = 0;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/** Жгут снят с тока: метка есть, искры и огня нет, модуль выключен. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_WiringQuieted : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/** На модуле пожар. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_ModuleOnFire : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/** Пожар модуля был и погас, метка жгута ещё на месте. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_ModuleFireOut : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;

private:
	bool bSawFire = false;
};

/** Метки обрыва нет. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_WiringIntact : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/**
 * Груз откачали и снова наполнили, дверь в соседний модуль открыта.
 * Насос берёт только закрытую комнату, поэтому откачка сама отмечает, что дверь закрывали.
 */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_OxygenRestored : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "GetModuleOptions"))
	FName ModuleId;

	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "GetModuleOptions"))
	FName DoorNeighborId;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;

private:
	bool bSawPumped = false;
};

/** Поломка реактора в диапазоне, режим номинал, игрок на пульте машины. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_ReactorInspected : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition")
	TSubclassOf<AUsableEquipment> EquipmentClass;

	UPROPERTY(EditAnywhere, Category = "Condition", meta = (ClampMin = "0", ClampMax = "100"))
	float MinBreakdown = 40.0f;

	UPROPERTY(EditAnywhere, Category = "Condition", meta = (ClampMin = "0", ClampMax = "100"))
	float MaxBreakdown = 60.0f;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/** Пожар машины был и погас, поломка всё ещё не ниже порога. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_ReactorFireOut : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (ClampMin = "0", ClampMax = "100"))
	float MinBreakdownAfter = 30.0f;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;

private:
	bool bSawFire = false;
};

/** Поломка реактора не выше порога. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_BreakdownAtMost : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (ClampMin = "0", ClampMax = "100"))
	float MaxBreakdown = 30.0f;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};

/** Истина, если истинно хотя бы одно вложенное условие. */
UCLASS(Blueprintable)
class SPACESHIPCREW_API UScenarioCondition_Any : public UScenarioCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Condition")
	TArray<TObjectPtr<UScenarioCondition>> Of;

	virtual bool IsTrue(UWorld* World) override;
	virtual FText GetStatus(UWorld* World) const override;
};
