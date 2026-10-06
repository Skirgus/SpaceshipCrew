#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "OxygenReadoutWidget.generated.h"

class AActor;

/** Экран панели кислорода: сводка зоны и план палуб. */
UCLASS()
class SPACESHIPCREW_API UOxygenReadoutWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UOxygenReadoutWidget(const FObjectInitializer& ObjectInitializer);

	void SetPanelActor(AActor* InPanelActor);

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void RefreshFromShip();
	void HandlePump(FName ModuleInstanceId);

	TWeakObjectPtr<AActor> PanelActor;
	TSharedPtr<class SOxygenReadoutRoot> Root;
};

/** Лицевой экран настенной панели: та же сводка, без схемы. */
UCLASS()
class SPACESHIPCREW_API UOxygenPanelScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UOxygenPanelScreenWidget(const FObjectInitializer& ObjectInitializer);

	void SetPanelActor(AActor* InPanelActor);
	void RefreshFromShip();

	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	TWeakObjectPtr<AActor> PanelActor;
	TSharedPtr<class SOxygenPanelFace> Face;
};
