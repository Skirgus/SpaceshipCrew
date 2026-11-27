#pragma once

#include "CoreMinimal.h"
#include "UsableEquipment.h"
#include "ReactorModePanel.generated.h"

class UReactorModePanelWidget;
class UWidgetComponent;

/** Occupy-пульт у машины реактора. Режимы переключаются только здесь, план модулей на нём не рисуется. */
UCLASS(meta = (DisplayName = "Реактор"))
class SPACESHIPCREW_API AReactorModePanel : public AUsableEquipment
{
	GENERATED_BODY()

public:
	AReactorModePanel();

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
