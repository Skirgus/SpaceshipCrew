#pragma once

#include "CoreMinimal.h"
#include "CrewInteractable.h"
#include "GameFramework/Actor.h"
#include "EquippableItem.generated.h"

class APawn;
class UAnimMontage;
class UBoxComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class UPrimitiveComponent;
class USceneComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UTexture2D;
class UUserWidget;

/**
 * База экипируемого предмета (отвертка, горелка, оружие).
 * Меш обязателен как слот. UI, анимации и secondary — необязательны.
 * Конкретные типы — Blueprint-наследники. Не связан с AUsableEquipment.
 */
UCLASS(Abstract, Blueprintable)
class SPACESHIPCREW_API AEquippableItem : public AActor, public ICrewInteractable
{
	GENERATED_BODY()

public:
	AEquippableItem();

	virtual void BeginPlay() override;

	virtual bool CanInteract_Implementation(APawn* InstigatorPawn) const override;
	virtual void Interact_Implementation(APawn* InstigatorPawn) override;
	virtual FText GetInteractPrompt_Implementation(APawn* InstigatorPawn) const override;
	virtual FText GetInteractDisplayName_Implementation(APawn* InstigatorPawn) const override;
	virtual FVector GetPromptAnchorWorldLocation_Implementation() const override;
	virtual UPrimitiveComponent* GetInteractionPrimitive_Implementation() const override;

	UFUNCTION(BlueprintPure, Category = "Item")
	UBoxComponent* GetInteractionVolume() const { return InteractionVolume; }

	UFUNCTION(BlueprintPure, Category = "Item")
	UTexture2D* GetInventoryIcon() const { return InventoryIcon; }

	UFUNCTION(BlueprintPure, Category = "Item")
	FText GetItemDisplayName() const { return DisplayName; }

	UFUNCTION(BlueprintPure, Category = "Item")
	bool SupportsSecondaryAction() const { return bSupportsSecondaryAction; }

	/** ПКМ удерживается: камера ближе, персонаж смотрит по прицелу. */
	UFUNCTION(BlueprintPure, Category = "Item")
	bool AimsOnSecondaryHold() const { return bAimsOnSecondaryHold || bRepairsModuleDamage; }

	/** Включить или снять позу прицеливания. bPrimaryActive — пламя уже держит монтаж. */
	void SetRepairAiming(APawn* User, bool bAiming, bool bPrimaryActive);

	/** Пока идёт применение или прицеливание. База не двигает сопло. */
	virtual void UpdateUseAim(APawn* User);

	bool IsRepairAiming() const { return bRepairAiming; }

	/** Мир / в инвентаре / в руках. */
	UFUNCTION(BlueprintPure, Category = "Item")
	bool IsWorldPickup() const { return bIsWorldPickup; }

	UFUNCTION(BlueprintCallable, Category = "Item")
	void ConfigureAsHeldVisual();

	/** Вернуть предмет в состояние пикапа в мире. */
	UFUNCTION(BlueprintCallable, Category = "Item")
	void ConfigureAsWorldPickup();

	UFUNCTION(BlueprintCallable, Category = "Item")
	void AttachToCharacterHand(APawn* OwnerPawn);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Item")
	void OnPickedUp(APawn* Picker);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Item")
	void OnDropped(APawn* Dropper);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Item")
	void OnEquipped(APawn* User);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Item")
	void OnUnequipped(APawn* User);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Item")
	bool CanPrimaryUse(APawn* User) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Item")
	void OnPrimaryUse(APawn* User);

	/** Пока ЛКМ зажата. База чинит AModuleDamage, если включён bRepairsModuleDamage. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Item")
	void TickPrimaryUse(APawn* User, float DeltaSeconds);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Item")
	void EndPrimaryUse(APawn* User);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Item")
	void OnSecondaryUse(APawn* User);

	UFUNCTION(BlueprintPure, Category = "Item")
	bool IsPrimaryUseHeld() const { return bPrimaryUseIsHeld; }

	/** Горелка перегрелась и не зажигается, пока не остынет. */
	UFUNCTION(BlueprintPure, Category = "Item|Repair")
	bool IsRepairOverheated() const { return bRepairOverheated; }

	/**
	 * Заряд и остывание горелки. bBurning тратит заряд.
	 * true — заряд кончился в этом шаге, пламя надо погасить.
	 */
	static bool AdvanceRepairDuty(
		float& BurnRemaining,
		float& CooldownRemaining,
		bool& bOverheated,
		float DeltaSeconds,
		bool bBurning,
		float BurnSeconds,
		float CooldownSeconds);

	/** Пока кнопка отпущена или горелка уже погасла: только остывание. */
	void TickRepairIdle(float DeltaSeconds);

	/** true один раз, когда заряд кончился и удержание надо снять. */
	bool ConsumeRepairExhausted();

	/** Удержание ЛКМ и луч в пробоину. Для CDO горелки, пока флаг не записан в Blueprint. */
	void ConfigureAsHeldRepairTool(float TraceDistance = 200.0f);

	/** Остановить монтаж на персонаже (например grip при unequip). */
	UFUNCTION(BlueprintCallable, Category = "Item|Animation")
	void StopCharacterMontage(APawn* User, UAnimMontage* Montage) const;

	/** Имя на белой плашке подсказки. Пусто — на плашке только действие. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FText DisplayName;

	/** Действие справа от плашки («Взять»). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FText PromptText;

	/** Иконка для инвентаря и хотбара. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	TObjectPtr<UTexture2D> InventoryIcon;

	/** Пусто — без UI в руках (детектор / индикатор — задать класс). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|UI")
	TSubclassOf<UUserWidget> HeldWidgetClass;

	/** Монтаж на персонаже при экипировке в руки. Пусто — не играется. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Animation")
	TObjectPtr<UAnimMontage> CharacterEquipMontage;

	/** Монтаж на персонаже при PrimaryUse. Пусто — не играется. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Animation")
	TObjectPtr<UAnimMontage> CharacterUseMontage;

	/** Niagara на EffectAnchor при PrimaryUse. Пусто — без VFX. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|VFX")
	TObjectPtr<UNiagaraSystem> PrimaryUseVFX;

	/** Сколько секунд держать PrimaryUseVFX после активации. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|VFX", meta = (ClampMin = "0.05"))
	float PrimaryUseVFXDuration = 1.2f;

	/** Кость/сокет для аттача. Manny: grip_r = центр ладони (logical); hand_r = запястье. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FName HandSocketName = FName(TEXT("grip_r"));

	/** Если false — ПКМ ничего не делает. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	bool bSupportsSecondaryAction = false;

	/** Удержание ПКМ прицеливает предмет, а не вызывает одиночное действие. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	bool bAimsOnSecondaryHold = false;

	/** ЛКМ держится, а не щёлкается один раз. Пламя гаснет на отпускании. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	bool bPrimaryUseIsHeld = false;

	/** Пока удержание активно, луч чинит попавшую пробоину. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Repair", meta = (EditCondition = "bPrimaryUseIsHeld"))
	bool bRepairsModuleDamage = false;

	/** Дальность луча впереди персонажа вдоль взгляда камеры (см). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Repair", meta = (ClampMin = "10.0", EditCondition = "bRepairsModuleDamage"))
	float RepairTraceDistance = 200.0f;

	/**
	 * Сколько секунд горелка держит пламя.
	 * 6.25 с — половина пробоины ступени 5 при 2.5 с на ступень.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Repair", meta = (ClampMin = "0.1", EditCondition = "bRepairsModuleDamage"))
	float RepairBurnSeconds = 6.25f;

	/** После полного расхода пламя гаснет на это время, затем заряд снова полный. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Repair", meta = (ClampMin = "0.1", EditCondition = "bRepairsModuleDamage"))
	float RepairCooldownSeconds = 6.25f;

	/** Доп. смещение после аттача к HandSocketName (обычно Zero для grip_r). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FVector HeldRelativeLocation = FVector::ZeroVector;

	/** Поворот в руках (idle / grip montage). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FRotator HeldRelativeRotation = FRotator(0.0f, 90.0f, 0.0f);

	/** Поворот во время PrimaryUse (ADS). Verified: (0,90,+90)=tip вперёд; (0,90,-90)=в голову; Pitch±90=вбок. docs/REPAIR_TORCH_HAND_ORIENT_RU.md */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FRotator UseRelativeRotation = FRotator(0.0f, 90.0f, 90.0f);

protected:
	/**
	 * Резолв точки хвата. grip_r / palm_r — не кость скелета, а центр ладони
	 * (hand_r → middle_01_r), т.к. у Manny нет bone «palm».
	 */
	static FName ResolveHandAttachSocket(
		USkeletalMeshComponent* Mesh,
		FName RequestedSocket,
		FVector& OutSocketLocalLocation);

	/** Применить location + Held/Use rotation (после аттача к руке). */
	void ApplyHeldOrient(bool bUsePose);

	/** Луч из камеры игрока. true, если что-то попало в канал видимости. */
	bool TraceFromPawnView(APawn* User, float Distance, FHitResult& OutHit) const;

	/** grip_r local offset, запомненный в AttachToCharacterHand. */
	FVector CachedGripLocalOffset = FVector::ZeroVector;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item")
	TObjectPtr<UStaticMeshComponent> DisplayMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item")
	TObjectPtr<USkeletalMeshComponent> AnimatedMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item")
	TObjectPtr<UBoxComponent> InteractionVolume;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item")
	TObjectPtr<USceneComponent> PromptAnchor;

	/** Точка аттача PrimaryUseVFX (tip горелки и т.п.). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item|VFX")
	TObjectPtr<USceneComponent> EffectAnchor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item|VFX")
	TObjectPtr<UNiagaraComponent> UseVFXComponent;

	/** Подсветка tip при PrimaryUse (плазма), даже если Niagara пустой. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item|VFX")
	TObjectPtr<UPointLightComponent> UseLightComponent;

	/** Опциональный меш факела (конус), виден только во время PrimaryUse. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item|VFX")
	TObjectPtr<UStaticMeshComponent> UseFlameMesh;

	void ShowHeldUI(APawn* User);
	void HideHeldUI();
	void PlayCharacterMontage(APawn* User, UAnimMontage* Montage) const;
	void ActivatePrimaryUseVFX();
	void DeactivatePrimaryUseVFX();
	void RestoreEquipMontageAfterUse();
	void EnableWorldPhysics();
	void DisableWorldPhysics();

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> ActiveHeldWidget;

	FTimerHandle PrimaryUseVFXTimerHandle;
	FTimerHandle RestoreEquipMontageTimerHandle;

	/** Pawn, которому вернём CharacterEquipMontage после PrimaryUse. */
	UPROPERTY(Transient)
	TWeakObjectPtr<APawn> EquipMontageUser;

	/** true пока лежит в мире как пикап; false после подбора / для held-визуала. */
	UPROPERTY(Transient)
	bool bIsWorldPickup = true;

	float RepairBurnRemaining = 0.0f;
	float RepairCooldownRemaining = 0.0f;
	bool bRepairOverheated = false;
	bool bRepairExhausted = false;
	bool bRepairAiming = false;

	void KeepUseMontage(APawn* User);
};
