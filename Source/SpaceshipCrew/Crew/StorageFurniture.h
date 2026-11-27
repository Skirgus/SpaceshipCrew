#pragma once

#include "CoreMinimal.h"
#include "EquippableItem.h"
#include "InventoryComponent.h"
#include "UsableEquipment.h"
#include "StorageFurniture.generated.h"

class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStorageContentsChanged);

/**
 * Мебель с ячейками. Наследник меняет меш, число ячеек и, если нужно, список классов.
 * Пустой AcceptedItemClasses принимает любой AEquippableItem.
 * Непустой — этот класс и его наследников (шкаф для скафандров: только скафандр).
 */
UCLASS(Blueprintable)
class SPACESHIPCREW_API AStorageFurniture : public AUsableEquipment
{
	GENERATED_BODY()

public:
	AStorageFurniture();

	virtual void BeginPlay() override;

	UFUNCTION(BlueprintPure, Category = "Storage")
	int32 GetCapacity() const { return Capacity; }

	UFUNCTION(BlueprintCallable, Category = "Storage")
	void SetCapacity(int32 NewCapacity);

	UFUNCTION(BlueprintPure, Category = "Storage")
	const TArray<FInventoryEntry>& GetSlots() const { return Slots; }

	/** Пустой список — без ограничений. Иначе предмет должен быть наследником одного из классов. */
	UFUNCTION(BlueprintNativeEvent, Category = "Storage")
	bool AcceptsItem(TSubclassOf<AEquippableItem> ItemClass) const;

	/** Положить класс в первую свободную ячейку. Чужой класс и полный шкаф ничего не меняют. */
	UFUNCTION(BlueprintCallable, Category = "Storage")
	bool StoreItem(TSubclassOf<AEquippableItem> ItemClass);

	/** Перенос атомарен: чужой класс или полный шкаф оставляют слот инвентаря как был. */
	UFUNCTION(BlueprintCallable, Category = "Storage")
	bool DepositFromInventory(UInventoryComponent* Inventory, int32 SlotIndex);

	UFUNCTION(BlueprintCallable, Category = "Storage")
	bool WithdrawToInventory(UInventoryComponent* Inventory, int32 SlotIndex);

	/** Поменять две ячейки шкафа, в том числе с пустой. */
	UFUNCTION(BlueprintCallable, Category = "Storage")
	bool SwapSlots(int32 SlotA, int32 SlotB);

	/**
	 * Обменять ячейку шкафа и слот инвентаря.
	 * Пустая сторона принимает предмет. Занятый слот инвентаря уходит в шкаф только если класс принят.
	 */
	UFUNCTION(BlueprintCallable, Category = "Storage")
	bool ExchangeWithInventory(UInventoryComponent* Inventory, int32 InventorySlot, int32 StorageSlot);

	UPROPERTY(BlueprintAssignable, Category = "Storage")
	FOnStorageContentsChanged OnContentsChanged;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Storage", meta = (ClampMin = "1"))
	int32 Capacity = 8;

	/** Пусто — любая вещь. Иначе только перечисленные классы и их наследники. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Storage")
	TArray<TSubclassOf<AEquippableItem>> AcceptedItemClasses;

	/** Поворот створки вокруг петли, градусы. Положительный открывает наружу, в +X. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Storage|Door")
	float DoorOpenYaw = 105.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Storage|Door")
	bool bHasDoor = true;

protected:
	virtual void InitializeInteractionWidget(UUserWidget* Widget) override;
	virtual void NotifyUseEnded(APawn* PreviousUser) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Storage|Door")
	TObjectPtr<USceneComponent> DoorHinge;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Storage|Door")
	TObjectPtr<UStaticMeshComponent> DoorMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Storage|Door")
	TObjectPtr<UStaticMeshComponent> DoorHandle;

	void SetDoorOpen(bool bOpen);

private:
	int32 FindFreeSlot() const;
	static bool InventoryHasRoom(const UInventoryComponent* Inventory);
	void ApplyDefaultMaterials();

	UPROPERTY(VisibleAnywhere, Category = "Storage")
	TArray<FInventoryEntry> Slots;

	bool bInventoryWasOpen = false;
};
