#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ReactorModePanelWidget.generated.h"

class AActor;

/** Пульт режимов: выход, поломка, тепло и предпросмотр пула. Клика по модулям нет. */
UCLASS()
class SPACESHIPCREW_API UReactorModePanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UReactorModePanelWidget(const FObjectInitializer& ObjectInitializer);

	void SetPanelActor(AActor* InPanelActor);

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void RefreshFromShip();

	TWeakObjectPtr<AActor> PanelActor;
	TSharedPtr<class SReactorModeConsole> Root;
};

/** Лицевой экран у машины: выход, пул, поломка и тепло. Режимы с него не жмутся. */
UCLASS()
class SPACESHIPCREW_API UReactorModePanelScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UReactorModePanelScreenWidget(const FObjectInitializer& ObjectInitializer);

	void RefreshFromShip();

	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	TSharedPtr<class SReactorModeFace> Face;
};
