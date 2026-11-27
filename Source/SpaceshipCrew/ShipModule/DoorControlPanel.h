#pragma once

#include "CoreMinimal.h"
#include "UsableEquipment.h"
#include "DoorControlPanel.generated.h"

class AModuleDoor;
class UMaterialInstanceDynamic;

/** Состояние модуля за дверью. Самой симуляции ещё нет: лампа только показывает значение. */
UENUM(BlueprintType)
enum class EDoorPanelModuleStatus : uint8
{
	Nominal UMETA(DisplayName = "Норма"),
	Fault UMETA(DisplayName = "Неисправность"),
};

/**
 * Настенная панель у двери. Конкретный вид — Blueprint, который дверь указывает в PanelClass.
 * Нажатие E сразу переключает дверь и не занимает персонажа.
 * Полоска на экране показывает, открыта дверь или закрыта. Круглая лампа — модуль за дверью.
 */
UCLASS(Blueprintable)
class SPACESHIPCREW_API ADoorControlPanel : public AUsableEquipment
{
	GENERATED_BODY()

public:
	ADoorControlPanel();

	/** SideSign: +1 на стороне +Y двери, −1 на противоположной. */
	void SetControlledDoor(AModuleDoor* InDoor, float SideSign);

	float GetPanelSideSign() const { return PanelSideSign; }

	/** Лампа модуля за дверью. Пока никто не вызывает — остаётся «норма». */
	UFUNCTION(BlueprintCallable, Category = "DoorPanel")
	void SetModuleStatus(EDoorPanelModuleStatus NewStatus);

	UFUNCTION(BlueprintPure, Category = "DoorPanel")
	EDoorPanelModuleStatus GetModuleStatus() const { return ModuleStatus; }

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual bool CanInteract_Implementation(APawn* InstigatorPawn) const override;
	virtual void Interact_Implementation(APawn* InstigatorPawn) override;
	virtual FText GetInteractPrompt_Implementation(APawn* InstigatorPawn) const override;

private:
	bool HasPowerToOperate() const;
	void PlaceInteractionInFront();
	void EnsureLampMaterials();
	void ApplyDoorLamp(bool bOpen);
	void ApplyStatusLamp();
	int32 FindMaterialSlot(const TCHAR* Token) const;

	UFUNCTION()
	void HandleDoorStateChanged(bool bIsOpen);

	/** Не UPROPERTY: заголовок двери не подключается сюда, ссылку ставит дверь при спавне. */
	AModuleDoor* ControlledDoor = nullptr;

	/** +1 или −1: половина проёма, в которой висит эта панель. */
	float PanelSideSign = 1.0f;

	UPROPERTY(EditAnywhere, Category = "DoorPanel")
	EDoorPanelModuleStatus ModuleStatus = EDoorPanelModuleStatus::Nominal;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DoorLampMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StatusLampMaterial;
};
