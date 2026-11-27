#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ElectricityPanelWidget.generated.h"

class AActor;

/** План питания: расход модулей, проблемы, пул капитана и пул после клика. Режимы не переключает. */
UCLASS()
class SPACESHIPCREW_API UElectricityPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UElectricityPanelWidget(const FObjectInitializer& ObjectInitializer);

	void SetPanelActor(AActor* InPanelActor);

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void RefreshFromShip();
	void HandleToggle(FName ModuleInstanceId);

	TWeakObjectPtr<AActor> PanelActor;
	TSharedPtr<class SElectricityPanelRoot> Root;
};

/** Лицевой экран настенного пульта: выход, пул и режим, без плана. */
UCLASS()
class SPACESHIPCREW_API UElectricityPanelScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UElectricityPanelScreenWidget(const FObjectInitializer& ObjectInitializer);

	void SetPanelActor(AActor* InPanelActor);
	void RefreshFromShip();

	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	TWeakObjectPtr<AActor> PanelActor;
	TSharedPtr<class SElectricityPanelFace> Face;
};
