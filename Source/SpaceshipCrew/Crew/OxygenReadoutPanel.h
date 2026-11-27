#pragma once

#include "CoreMinimal.h"
#include "UsableEquipment.h"
#include "OxygenReadoutPanel.generated.h"

class UOxygenReadoutWidget;
class UWidgetComponent;

/** Настенная панель: на корпусе видна сводка, по использованию — окно со схемой. */
UCLASS(meta = (DisplayName = "Кислород"))
class SPACESHIPCREW_API AOxygenReadoutPanel : public AUsableEquipment
{
	GENERATED_BODY()

public:
	AOxygenReadoutPanel();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Interact_Implementation(APawn* InstigatorPawn) override;

protected:
	virtual void InitializeInteractionWidget(UUserWidget* Widget) override;
	virtual void NotifyUseEnded(APawn* PreviousUser) override;

private:
	void RefreshScreen();
	void SetCursorMode(APawn* Pawn, bool bShowCursor) const;

	UPROPERTY(VisibleAnywhere, Category = "Equipment")
	TObjectPtr<UWidgetComponent> Screen;
};
