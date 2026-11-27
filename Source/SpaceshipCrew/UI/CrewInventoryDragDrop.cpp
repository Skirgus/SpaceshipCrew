#include "CrewInventoryDragDrop.h"

#include "Crew/InventoryComponent.h"
#include "Crew/StorageFurniture.h"

TSharedRef<FCrewInventoryDragDropOp> FCrewInventoryDragDropOp::NewFromStorage(
	AStorageFurniture* InStorage,
	const int32 InStorageSlotIndex,
	const FText& InLabel)
{
	TSharedRef<FCrewInventoryDragDropOp> Op = MakeShareable(new FCrewInventoryDragDropOp());
	Op->Source = ECrewInvDragSource::Storage;
	Op->Storage = InStorage;
	Op->StorageSlotIndex = InStorageSlotIndex;
	Op->InventorySlotIndex = INDEX_NONE;
	Op->HotbarIndex = INDEX_NONE;
	Op->Label = InLabel;
	Op->Construct();
	return Op;
}

void FCrewInventoryDragDropOp::OnDrop(const bool bDropWasHandled, const FPointerEvent& MouseEvent)
{
	(void)MouseEvent;
	if (bDropWasHandled || IsFromStorage())
	{
		return;
	}

	UInventoryComponent* Inv = Inventory.Get();
	if (!Inv)
	{
		return;
	}

	if (IsFromInventory())
	{
		// Бросок на свободное место экрана — выкинуть в мир.
		Inv->DropItemToWorld(InventorySlotIndex);
	}
	else if (IsFromHotbar())
	{
		// Утащили с хотбара в пустоту — снять с панели быстрого доступа.
		Inv->ClearHotbarSlot(HotbarIndex);
	}
}
