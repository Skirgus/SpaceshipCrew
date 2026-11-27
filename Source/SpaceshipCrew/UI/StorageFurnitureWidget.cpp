#include "StorageFurnitureWidget.h"

#include "Crew/EquippableItem.h"
#include "Crew/InventoryComponent.h"
#include "Crew/SpaceshipCrewCharacter.h"
#include "Crew/StorageFurniture.h"
#include "CrewInventoryDragDrop.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"

namespace StorageFurniturePrivate
{
struct FSlotView
{
	int32 SlotIndex = INDEX_NONE;
	FText Label;
	TWeakObjectPtr<UTexture2D> Icon;
	bool bFilled = false;
};

constexpr int32 Columns = 4;
constexpr float Cell = 80.0f;
constexpr float Gap = 10.0f;
constexpr float PanelPad = 18.0f;
constexpr float TitleH = 40.0f;
constexpr float CloseSize = 26.0f;
constexpr float IconSize = 52.0f;
constexpr float IconPadX = (Cell - IconSize) * 0.5f;
constexpr float IconPadY = 6.0f;

FVector2D PanelSize(const int32 SlotCount)
{
	const int32 Rows = FMath::Max(1, FMath::DivideAndRoundUp(FMath::Max(SlotCount, 1), Columns));
	const float PanelW = Columns * Cell + (Columns - 1) * Gap + PanelPad * 2.0f;
	const float PanelH = TitleH + Rows * Cell + (Rows - 1) * Gap + PanelPad * 2.0f;
	return FVector2D(PanelW, PanelH);
}
} // namespace

class SStorageFurniturePanel : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SStorageFurniturePanel) {}
	SLATE_END_ARGS()

	DECLARE_DELEGATE_RetVal_OneParam(FReply, FSlotClicked, int32);
	DECLARE_DELEGATE_RetVal(FReply, FCloseClicked);

	void Construct(const FArguments&)
	{
	}

	void SetStorage(AStorageFurniture* InStorage)
	{
		Storage = InStorage;
	}

	void SetSlots(TArray<StorageFurniturePrivate::FSlotView> InSlots, const FText& InTitle)
	{
		Slots = MoveTemp(InSlots);
		Title = InTitle.IsEmpty()
			? NSLOCTEXT("SpaceshipCrew", "StorageFurniture_Fallback", "Шкаф")
			: InTitle;
		IconBrushes.Reset();
		IconBrushes.SetNum(Slots.Num());
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (UTexture2D* Icon = Slots[Index].Icon.Get())
			{
				IconBrushes[Index].DrawAs = ESlateBrushDrawType::Image;
				IconBrushes[Index].TintColor = FSlateColor(FLinearColor::White);
				IconBrushes[Index].SetResourceObject(Icon);
				IconBrushes[Index].ImageSize = FVector2f(
					StorageFurniturePrivate::IconSize, StorageFurniturePrivate::IconSize);
			}
		}
		Invalidate(EInvalidateWidget::Paint | EInvalidateWidget::Layout);
	}

	FSlotClicked& OnSlotClicked() { return SlotClicked; }
	FCloseClicked& OnCloseClicked() { return CloseClicked; }

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return StorageFurniturePrivate::PanelSize(Slots.Num());
	}

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		PendingSlotIndex = INDEX_NONE;
		bDragInitiated = false;

		if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
		{
			return FReply::Unhandled();
		}
		if (IsOverClose(MyGeometry, MouseEvent.GetScreenSpacePosition()) && CloseClicked.IsBound())
		{
			return CloseClicked.Execute();
		}
		const int32 Hit = HitTestSlot(MyGeometry, MouseEvent.GetScreenSpacePosition());
		if (Hit == INDEX_NONE)
		{
			return FReply::Unhandled();
		}

		PendingSlotIndex = Hit;
		if (IsSlotFilled(Hit))
		{
			return FReply::Handled()
				.DetectDrag(AsShared(), EKeys::LeftMouseButton)
				.CaptureMouse(AsShared());
		}
		return FReply::Handled().CaptureMouse(AsShared());
	}

	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		(void)MyGeometry;
		FReply Reply = FReply::Unhandled();
		if (HasMouseCapture())
		{
			Reply = FReply::Handled().ReleaseMouseCapture();
		}

		if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
		{
			PendingSlotIndex = INDEX_NONE;
			return Reply;
		}

		if (!bDragInitiated && PendingSlotIndex != INDEX_NONE && SlotClicked.IsBound())
		{
			const int32 Slot = PendingSlotIndex;
			PendingSlotIndex = INDEX_NONE;
			return SlotClicked.Execute(Slot);
		}

		PendingSlotIndex = INDEX_NONE;
		return Reply.IsEventHandled() ? Reply : FReply::Unhandled();
	}

	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		(void)MyGeometry;
		(void)MouseEvent;
		if (PendingSlotIndex == INDEX_NONE || !IsSlotFilled(PendingSlotIndex) || !Storage.IsValid())
		{
			return FReply::Unhandled();
		}

		bDragInitiated = true;
		FText Label;
		for (const StorageFurniturePrivate::FSlotView& Slot : Slots)
		{
			if (Slot.SlotIndex == PendingSlotIndex)
			{
				Label = Slot.Label;
				break;
			}
		}
		return FReply::Handled().BeginDragDrop(
			FCrewInventoryDragDropOp::NewFromStorage(Storage.Get(), PendingSlotIndex, Label));
	}

	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
	{
		(void)MyGeometry;
		const TSharedPtr<FCrewInventoryDragDropOp> Op = DragDropEvent.GetOperationAs<FCrewInventoryDragDropOp>();
		return Op.IsValid() ? FReply::Handled() : FReply::Unhandled();
	}

	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
	{
		const TSharedPtr<FCrewInventoryDragDropOp> Op = DragDropEvent.GetOperationAs<FCrewInventoryDragDropOp>();
		AStorageFurniture* Live = Storage.Get();
		if (!Op.IsValid() || !Live)
		{
			return FReply::Unhandled();
		}

		const int32 Target = HitTestSlot(MyGeometry, DragDropEvent.GetScreenSpacePosition());
		if (Target != INDEX_NONE)
		{
			if (Op->IsFromStorage() && Op->Storage.Get() == Live)
			{
				Live->SwapSlots(Op->StorageSlotIndex, Target);
			}
			else if (Op->IsFromInventory() || Op->IsFromHotbar())
			{
				Live->ExchangeWithInventory(Op->Inventory.Get(), Op->InventorySlotIndex, Target);
			}
		}
		// Слот шкафа принял жест, даже если класс отклонён: предмет не выкидывается в мир.
		return FReply::Handled();
	}

	virtual int32 OnPaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override
	{
		(void)Args;
		(void)MyCullingRect;
		(void)InWidgetStyle;
		(void)bParentEnabled;

		using namespace StorageFurniturePrivate;
		const FVector2D Size = PanelSize(Slots.Num());
		static const FSlateRoundedBoxBrush RoundBrush(FLinearColor::White, 6.0f, FVector2f(96.0f, 96.0f));

		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f::ZeroVector)),
			&RoundBrush,
			ESlateDrawEffect::None,
			FLinearColor(0.04f, 0.05f, 0.07f, 0.94f));

		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId,
			AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, 2.0f), FSlateLayoutTransform(FVector2f::ZeroVector)),
			&RoundBrush,
			ESlateDrawEffect::None,
			FLinearColor(0.72f, 0.62f, 0.38f, 0.9f));

		FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 15);
		FSlateFontInfo NameFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);
		FSlateFontInfo CloseFont = FCoreStyle::GetDefaultFontStyle("Bold", 16);
		TitleFont.OutlineSettings = FFontOutlineSettings(1, FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
		NameFont.OutlineSettings = FFontOutlineSettings(1, FLinearColor(0.0f, 0.0f, 0.0f, 0.95f));
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

		const FVector2D TitleSize = FVector2D(Measure->Measure(Title, TitleFont));
		FSlateDrawElement::MakeText(
			OutDrawElements,
			LayerId + 1,
			AllottedGeometry.ToPaintGeometry(
				FVector2f(TitleSize),
				FSlateLayoutTransform(FVector2f(PanelPad, 12.0f))),
			Title,
			TitleFont,
			ESlateDrawEffect::None,
			FLinearColor(0.95f, 0.92f, 0.82f, 1.0f));

		const FVector2D ClosePos(Size.X - PanelPad - CloseSize, PanelPad * 0.5f);
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId + 1,
			AllottedGeometry.ToPaintGeometry(
				FVector2f(CloseSize, CloseSize),
				FSlateLayoutTransform(FVector2f(ClosePos))),
			&RoundBrush,
			ESlateDrawEffect::None,
			FLinearColor(0.45f, 0.18f, 0.18f, 0.95f));
		const FText CloseText = FText::FromString(TEXT("×"));
		const FVector2D CloseTextSize = FVector2D(Measure->Measure(CloseText, CloseFont));
		FSlateDrawElement::MakeText(
			OutDrawElements,
			LayerId + 2,
			AllottedGeometry.ToPaintGeometry(
				FVector2f(CloseTextSize),
				FSlateLayoutTransform(FVector2f(
					ClosePos.X + (CloseSize - CloseTextSize.X) * 0.5f,
					ClosePos.Y + (CloseSize - CloseTextSize.Y) * 0.5f - 1.0f))),
			CloseText,
			CloseFont,
			ESlateDrawEffect::None,
			FLinearColor::White);

		const float GridOriginX = PanelPad;
		const float GridOriginY = PanelPad + TitleH;
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			const int32 Col = Index % Columns;
			const int32 Row = Index / Columns;
			const FVector2D Pos(GridOriginX + Col * (Cell + Gap), GridOriginY + Row * (Cell + Gap));
			const FSlotView& Slot = Slots[Index];
			const FLinearColor Border = Slot.bFilled
				? FLinearColor(0.85f, 0.75f, 0.45f, 0.95f)
				: FLinearColor(0.45f, 0.50f, 0.58f, 0.9f);
			const FLinearColor Fill = Slot.bFilled
				? FLinearColor(0.14f, 0.13f, 0.10f, 0.98f)
				: FLinearColor(0.07f, 0.08f, 0.10f, 0.96f);

			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId + 1,
				AllottedGeometry.ToPaintGeometry(FVector2f(Cell, Cell), FSlateLayoutTransform(FVector2f(Pos))),
				&RoundBrush,
				ESlateDrawEffect::None,
				Border);
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId + 2,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(Cell - 4.0f, Cell - 4.0f),
					FSlateLayoutTransform(FVector2f(Pos.X + 2.0f, Pos.Y + 2.0f))),
				&RoundBrush,
				ESlateDrawEffect::None,
				Fill);

			if (!Slot.bFilled)
			{
				continue;
			}
			if (IconBrushes.IsValidIndex(Index) && IconBrushes[Index].GetResourceObject())
			{
				FSlateDrawElement::MakeBox(
					OutDrawElements,
					LayerId + 3,
					AllottedGeometry.ToPaintGeometry(
						FVector2f(IconSize, IconSize),
						FSlateLayoutTransform(FVector2f(Pos.X + IconPadX, Pos.Y + IconPadY))),
					&IconBrushes[Index],
					ESlateDrawEffect::None,
					FLinearColor::White);
			}

			const FText Label = Slot.Label.IsEmpty()
				? NSLOCTEXT("SpaceshipCrew", "Storage_Item", "ПРЕДМЕТ")
				: FText::FromString(Slot.Label.ToString().Left(10));
			const FVector2D NameSize = FVector2D(Measure->Measure(Label, NameFont));
			const float TextY = IconBrushes.IsValidIndex(Index) && IconBrushes[Index].GetResourceObject()
				? Pos.Y + Cell - NameSize.Y - 4.0f
				: Pos.Y + (Cell - NameSize.Y) * 0.5f;
			FSlateDrawElement::MakeText(
				OutDrawElements,
				LayerId + 4,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(NameSize),
					FSlateLayoutTransform(FVector2f(Pos.X + (Cell - NameSize.X) * 0.5f, TextY))),
				Label,
				NameFont,
				ESlateDrawEffect::None,
				FLinearColor(1.0f, 0.92f, 0.45f, 1.0f));
		}

		return LayerId + 5;
	}

private:
	bool IsSlotFilled(const int32 SlotIndex) const
	{
		for (const StorageFurniturePrivate::FSlotView& Slot : Slots)
		{
			if (Slot.SlotIndex == SlotIndex)
			{
				return Slot.bFilled;
			}
		}
		return false;
	}

	bool IsOverClose(const FGeometry& MyGeometry, const FVector2D ScreenPos) const
	{
		using namespace StorageFurniturePrivate;
		const FVector2D Local = MyGeometry.AbsoluteToLocal(ScreenPos);
		const FVector2D Size = PanelSize(Slots.Num());
		const FVector2D ClosePos(Size.X - PanelPad - CloseSize, PanelPad * 0.5f);
		const FSlateRect Rect(ClosePos.X, ClosePos.Y, ClosePos.X + CloseSize, ClosePos.Y + CloseSize);
		return Rect.ContainsPoint(Local);
	}

	int32 HitTestSlot(const FGeometry& MyGeometry, const FVector2D ScreenPos) const
	{
		using namespace StorageFurniturePrivate;
		const FVector2D Local = MyGeometry.AbsoluteToLocal(ScreenPos);
		const float GridOriginX = PanelPad;
		const float GridOriginY = PanelPad + TitleH;
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			const int32 Col = Index % Columns;
			const int32 Row = Index / Columns;
			const FVector2D Pos(GridOriginX + Col * (Cell + Gap), GridOriginY + Row * (Cell + Gap));
			const FSlateRect Rect(Pos.X, Pos.Y, Pos.X + Cell, Pos.Y + Cell);
			if (Rect.ContainsPoint(Local))
			{
				return Slots[Index].SlotIndex;
			}
		}
		return INDEX_NONE;
	}

	TArray<StorageFurniturePrivate::FSlotView> Slots;
	TArray<FSlateBrush> IconBrushes;
	FText Title;
	FSlotClicked SlotClicked;
	FCloseClicked CloseClicked;
	TWeakObjectPtr<AStorageFurniture> Storage;
	int32 PendingSlotIndex = INDEX_NONE;
	bool bDragInitiated = false;
};

void UStorageFurnitureWidget::BindStorage(AStorageFurniture* InStorage)
{
	if (Storage.Get() == InStorage)
	{
		RefreshFromStorage();
		return;
	}

	if (AStorageFurniture* Old = Storage.Get())
	{
		Old->OnContentsChanged.RemoveAll(this);
	}

	Storage = InStorage;
	if (AStorageFurniture* NewStorage = Storage.Get())
	{
		NewStorage->OnContentsChanged.AddDynamic(this, &UStorageFurnitureWidget::HandleContentsChanged);
	}
	RefreshFromStorage();
}

void UStorageFurnitureWidget::HandleContentsChanged()
{
	RefreshFromStorage();
}

void UStorageFurnitureWidget::RefreshFromStorage()
{
	TArray<StorageFurniturePrivate::FSlotView> Views;
	FText Title;
	if (AStorageFurniture* Live = Storage.Get())
	{
		Title = Live->DisplayName;
		const TArray<FInventoryEntry>& Slots = Live->GetSlots();
		Views.SetNum(Slots.Num());
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			StorageFurniturePrivate::FSlotView& View = Views[Index];
			View.SlotIndex = Index;
			if (Slots[Index].ItemClass)
			{
				View.bFilled = true;
				if (const AEquippableItem* Defaults = Slots[Index].ItemClass.GetDefaultObject())
				{
					View.Label = Defaults->GetItemDisplayName();
					View.Icon = Defaults->GetInventoryIcon();
				}
				if (View.Label.IsEmpty())
				{
					View.Label = FText::FromString(Slots[Index].ItemClass->GetName());
				}
			}
		}
	}

	if (Panel.IsValid())
	{
		Panel->SetStorage(Storage.Get());
		Panel->SetSlots(MoveTemp(Views), Title);
	}
}

FReply UStorageFurnitureWidget::OnSlotClicked(const int32 SlotIndex)
{
	AStorageFurniture* Live = Storage.Get();
	ASpaceshipCrewCharacter* Crew = Live ? Cast<ASpaceshipCrewCharacter>(Live->GetUser()) : nullptr;
	if (!Live || !Crew || !Crew->GetInventory())
	{
		return FReply::Handled();
	}
	Live->WithdrawToInventory(Crew->GetInventory(), SlotIndex);
	return FReply::Handled();
}

FReply UStorageFurnitureWidget::OnCloseClicked()
{
	if (AStorageFurniture* Live = Storage.Get())
	{
		if (UWorld* World = Live->GetWorld())
		{
			TWeakObjectPtr<AStorageFurniture> Weak = Live;
			World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Weak]()
			{
				if (AStorageFurniture* StorageActor = Weak.Get())
				{
					StorageActor->EndUse();
				}
			}));
		}
	}
	return FReply::Handled();
}

void UStorageFurnitureWidget::NativeDestruct()
{
	if (AStorageFurniture* Live = Storage.Get())
	{
		Live->OnContentsChanged.RemoveAll(this);
	}
	Storage = nullptr;
	Super::NativeDestruct();
}

TSharedRef<SWidget> UStorageFurnitureWidget::RebuildWidget()
{
	TSharedRef<SStorageFurniturePanel> NewPanel = SAssignNew(Panel, SStorageFurniturePanel);
	NewPanel->OnSlotClicked().BindUObject(this, &UStorageFurnitureWidget::OnSlotClicked);
	NewPanel->OnCloseClicked().BindUObject(this, &UStorageFurnitureWidget::OnCloseClicked);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	RefreshFromStorage();
	return SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(FMargin(24.0f, 0.0f, 0.0f, 0.0f))
		[
			NewPanel
		];
}
