#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "StorageFurnitureWidget.generated.h"

class AStorageFurniture;

/**
 * Сетка открытой мебели слева. Заголовок — DisplayName актора.
 * Короткий ЛКМ возвращает вещь в инвентарь. Перетаскивание меняет ячейки
 * и переносит предмет между шкафом и инвентарём.
 */
UCLASS(Blueprintable, BlueprintType)
class SPACESHIPCREW_API UStorageFurnitureWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Storage")
	void BindStorage(AStorageFurniture* InStorage);

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION()
	void HandleContentsChanged();

	void RefreshFromStorage();
	FReply OnSlotClicked(int32 SlotIndex);
	FReply OnCloseClicked();

	UPROPERTY(Transient)
	TWeakObjectPtr<AStorageFurniture> Storage;

	TSharedPtr<class SStorageFurniturePanel> Panel;
};
