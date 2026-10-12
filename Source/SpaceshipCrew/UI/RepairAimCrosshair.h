#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RepairAimCrosshair.generated.h"

/** Метка в центре экрана, пока горелка в прицеливании. */
UCLASS()
class SPACESHIPCREW_API URepairAimCrosshair : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual int32 NativePaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;
};
