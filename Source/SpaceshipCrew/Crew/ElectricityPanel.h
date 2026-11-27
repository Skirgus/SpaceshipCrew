#pragma once

#include "CoreMinimal.h"
#include "UsableEquipment.h"
#include "ElectricityPanel.generated.h"

class UElectricityPanelWidget;
class UWidgetComponent;

/** Occupy-пульт в коридоре: план питания. Режимы реактора здесь не переключаются. */
UCLASS(meta = (DisplayName = "Электричество"))
class SPACESHIPCREW_API AElectricityPanel : public AUsableEquipment
{
	GENERATED_BODY()

public:
	AElectricityPanel();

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
