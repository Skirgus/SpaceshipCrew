#include "RepairAimCrosshair.h"

#include "Rendering/DrawElements.h"

int32 URepairAimCrosshair::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	const int32 Result = Super::NativePaint(
		Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FVector2D Center = AllottedGeometry.GetLocalSize() * 0.5f;
	const float Gap = 5.0f;
	const float Length = 12.0f;
	const float Thickness = 1.5f;
	const FLinearColor Color(0.9f, 0.95f, 1.0f, 0.9f);
	const FPaintGeometry Paint = AllottedGeometry.ToPaintGeometry();

	auto DrawLine = [&](const FVector2D& A, const FVector2D& B)
	{
		TArray<FVector2D> Points;
		Points.Add(A);
		Points.Add(B);
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId + 1,
			Paint,
			Points,
			ESlateDrawEffect::None,
			Color,
			true,
			Thickness);
	};

	DrawLine(Center + FVector2D(-Gap - Length, 0.0f), Center + FVector2D(-Gap, 0.0f));
	DrawLine(Center + FVector2D(Gap, 0.0f), Center + FVector2D(Gap + Length, 0.0f));
	DrawLine(Center + FVector2D(0.0f, -Gap - Length), Center + FVector2D(0.0f, -Gap));
	DrawLine(Center + FVector2D(0.0f, Gap), Center + FVector2D(0.0f, Gap + Length));
	return Result;
}
