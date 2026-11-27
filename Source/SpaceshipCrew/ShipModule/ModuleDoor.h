#pragma once

#include "CoreMinimal.h"
#include "DoorControlPanel.h"
#include "GameFramework/Actor.h"
#include "ModuleDoor.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnModuleDoorStateChanged, bool, bIsOpen);

/**
 * База раздвижной двери на стыке модулей.
 * Створки, размер проёма и класс панели задаёт Blueprint-наследник.
 * Модуль хранит только этот класс; панели спавнит сама дверь.
 */
UCLASS(Abstract, Blueprintable)
class SPACESHIPCREW_API AModuleDoor : public AActor
{
	GENERATED_BODY()

public:
	AModuleDoor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/**
	 * Какие стороны проёма ведут в интерьер.
	 * +Y двери смотрит внутрь модуля, чей класс победил.
	 * Панели ставятся на обе стороны. Вызывать до FinishSpawning.
	 */
	void SetPanelSides(bool bPositiveY, bool bNegativeY);

	/**
	 * Локальный Y центра каждой панели.
	 * Положительный — на внутренней грани стены владельца, отрицательный — на грани противоположной комнаты.
	 */
	void SetPanelOffsets(float PositiveLocalY, float NegativeLocalY);

	/** Поза створок и панели. Повторный вызов ничего не делает. */
	void EnsureInitialized();

	UFUNCTION(BlueprintCallable, Category = "Door")
	void SetDoorOpen(bool bOpen);

	UFUNCTION(BlueprintCallable, Category = "Door")
	void ToggleDoor();

	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsTargetOpen() const { return bTargetOpen; }

	/**
	 * Какие отсеки соединяет эта дверь. Вызывать при спавне корпуса.
	 * Модуль A — сторона +Y (внутрь владельца двери). Модуль B — сторона −Y.
	 */
	void SetOxygenConnection(FName InModuleA, FName InModuleB, bool bInAirtightWhenClosed, bool bInAffectsOxygenVolume);

	/** Модуль со стороны панели. +1 — модуль A, −1 — модуль B. Пусто, если сторона не задана. */
	FName GetModuleForPanelSide(float PanelSideSign) const;

	bool HasOxygenConnection() const;
	bool IsOxygenLinkOpen() const;
	FName GetOxygenModuleA() const { return OxygenModuleA; }
	FName GetOxygenModuleB() const { return OxygenModuleB; }

	/**
	 * Лампа на панели этой стороны показывает модуль за дверью.
	 * PanelSideSign +1 — панель в +Y двери. Состояние модулей пока не считается.
	 */
	UFUNCTION(BlueprintCallable, Category = "Door|Panel")
	void SetBeyondModuleStatus(float PanelSideSign, EDoorPanelModuleStatus Status);

	UPROPERTY(BlueprintAssignable, Category = "Door")
	FOnModuleDoorStateChanged OnDoorStateChanged;

	/**
	 * Смещение центра проёма от центра стены, в локали модуля (см).
	 * Z стандартной двери совпадает с ShipWiringRun::StandardDoorOpeningCenterLocalZ.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door")
	FVector OpeningCenterOffset = FVector(0.0f, 0.0f, -54.0f);

	/**
	 * Половина проёма: X — ширина, Y — толщина перекрытия, Z — высота (см).
	 * Z стандартной двери совпадает с ShipWiringRun::StandardDoorPassageHalfHeight.
	 * Трасса проводки идёт выше этого проёма, см. ShipWiringRun::CenterLocalZ.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door")
	FVector PassageHalfExtent = FVector(120.0f, 12.0f, 130.0f);

	/** Центр створки от оси проёма в закрытом положении (см). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door", meta = (ClampMin = "0.0"))
	float LeafClosedOffset = 59.0f;

	/** Насколько створка уезжает от закрытого положения (см). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door", meta = (ClampMin = "0.0"))
	float LeafSlideDistance = 120.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door", meta = (ClampMin = "0.05"))
	float SlideDuration = 0.45f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door")
	bool bStartOpen = true;

	/** Blueprint панели. Пусто — дверь без панелей. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door|Panel")
	TSubclassOf<ADoorControlPanel> PanelClass;

	/** Сдвиг панели от плоскости двери внутрь комнаты (см). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door|Panel")
	float PanelInwardOffset = 16.0f;

	/** Сдвиг панели вдоль проёма, на косяк (см). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door|Panel")
	float PanelLateralOffset = 146.0f;

	/** Сдвиг панели по высоте относительно центра проёма (см). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Door|Panel")
	float PanelLocalZ = -20.0f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UStaticMeshComponent> LeftLeaf;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UStaticMeshComponent> RightLeaf;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UBoxComponent> PassageBlocker;

private:
	void ApplySlide();
	void SpawnPanels();
	void DestroyPanels();

	FName OxygenModuleA = NAME_None;
	FName OxygenModuleB = NAME_None;
	bool bOxygenAirtightWhenClosed = true;
	bool bOxygenAffectsVolume = false;

	bool bSpawnPanelPositiveY = true;
	bool bSpawnPanelNegativeY = true;
	float PanelPositiveY = 16.0f;
	float PanelNegativeY = -16.0f;
	bool bInitialized = false;
	bool bTargetOpen = true;
	bool bSliding = false;
	float SlideAlpha = 1.0f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADoorControlPanel>> SpawnedPanels;
};
