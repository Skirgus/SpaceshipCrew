#include "OxygenReadoutWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "ShipModule/ShipOxygenSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

class SOxygenGauge;

namespace OxygenReadoutPrivate
{
	constexpr float Cell = 72.0f;
	constexpr float Pad = 14.0f;
	constexpr float Gap = 4.0f;
	constexpr float TankCardW = 104.0f;
	constexpr float TankGap = 28.0f;

	struct FModuleRect
	{
		FName InstanceId;
		FVector2D Position = FVector2D::ZeroVector;
		FVector2D Size = FVector2D::ZeroVector;
		bool bClickable = false;
	};

	static void CollectDecks(const TArray<FShipOxygenModuleView>& Modules, TArray<int32>& OutDecks)
	{
		OutDecks.Reset();
		for (const FShipOxygenModuleView& Module : Modules)
		{
			if (Module.bTank)
			{
				continue;
			}
			const int32 CellsZ = FMath::Max(1, Module.CellSize.Z);
			for (int32 DeckZ = Module.GridPos.Z; DeckZ < Module.GridPos.Z + CellsZ; ++DeckZ)
			{
				OutDecks.AddUnique(DeckZ);
			}
		}
		OutDecks.Sort();
	}

	static bool OccupiesDeck(const FShipOxygenModuleView& Module, const int32 DeckZ)
	{
		if (Module.bTank)
		{
			return false;
		}
		const int32 CellsZ = FMath::Max(1, Module.CellSize.Z);
		return DeckZ >= Module.GridPos.Z && DeckZ < Module.GridPos.Z + CellsZ;
	}

	static FText FormatDuration(const float Seconds)
	{
		if (Seconds < 0.0f)
		{
			return NSLOCTEXT("SpaceshipCrew", "Oxygen_NoDrain", "не расходуется");
		}
		const int32 Total = FMath::Max(0, FMath::FloorToInt(Seconds));
		return FText::FromString(FString::Printf(
			TEXT("%d:%02d:%02d"),
			Total / 3600,
			(Total / 60) % 60,
			Total % 60));
	}

	static FText FormatUnits(const float Value)
	{
		return FText::FromString(FString::Printf(TEXT("%.0f"), Value));
	}

	static FText FormatRate(const float Value)
	{
		if (FMath::IsNearlyEqual(Value, FMath::RoundToFloat(Value), 0.05f))
		{
			return FormatUnits(Value);
		}
		return FText::FromString(FString::Printf(TEXT("%.1f"), Value));
	}

	static FLinearColor Cyan()
	{
		return FLinearColor(0.55f, 0.90f, 0.95f, 1.0f);
	}

	static FLinearColor Amber()
	{
		return FLinearColor(0.95f, 0.72f, 0.32f, 1.0f);
	}

	static FLinearColor Alert()
	{
		return FLinearColor(0.95f, 0.38f, 0.28f, 1.0f);
	}

	static FLinearColor Muted()
	{
		return FLinearColor(0.55f, 0.64f, 0.68f, 1.0f);
	}

	static FLinearColor MeterColor(const float Fill)
	{
		if (Fill < 0.15f)
		{
			return Alert();
		}
		if (Fill < 0.40f)
		{
			return Amber();
		}
		return Cyan();
	}

	struct FOxygenFaceSlots
	{
		TSharedPtr<STextBlock> StatusText;
		TSharedPtr<SBorder> StatusLamp;
		TSharedPtr<STextBlock> AtmosphereValue;
		TSharedPtr<STextBlock> AtmosphereFoot;
		TSharedPtr<SOxygenGauge> AtmosphereGauge;
		TSharedPtr<STextBlock> TankValue;
		TSharedPtr<STextBlock> TankFoot;
		TSharedPtr<SOxygenGauge> TankGauge;
		TSharedPtr<STextBlock> RateValue;
		TSharedPtr<STextBlock> RateFoot;
		TSharedPtr<STextBlock> CrewValue;
		TSharedPtr<STextBlock> CrewFoot;
		TSharedPtr<STextBlock> TimeValue;
		TSharedPtr<STextBlock> TimeFoot;
		int32 MainSize = 26;
		int32 RateSize = 22;
		int32 TimeSize = 28;
		int32 IdleTimeSize = 16;
		int32 FootSize = 10;
	};

	static void SetReadout(const TSharedPtr<STextBlock>& Block, const FText& Text, const FLinearColor& Color, const int32 Size)
	{
		if (!Block.IsValid())
		{
			return;
		}
		Block->SetText(Text);
		Block->SetColorAndOpacity(Color);
		Block->SetFont(FCoreStyle::GetDefaultFontStyle(Size >= 16 ? "Bold" : "Regular", Size));
	}

	static void ApplyOxygenReadout(const FOxygenFaceSlots& Slots, const FShipOxygenZoneStatus& Zone, const bool bHasData);

	static FButtonStyle MakeTabStyle(const bool bActive)
	{
		FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
		const FLinearColor Base = bActive
			? FLinearColor(0.10f, 0.26f, 0.30f, 1.0f)
			: FLinearColor(0.05f, 0.07f, 0.09f, 1.0f);
		Style.Normal.TintColor = FSlateColor(Base);
		Style.Hovered.TintColor = FSlateColor(Base + FLinearColor(0.05f, 0.08f, 0.08f, 0.0f));
		Style.Pressed.TintColor = FSlateColor(FLinearColor(0.16f, 0.42f, 0.46f, 1.0f));
		Style.Disabled.TintColor = FSlateColor(Base);
		Style.NormalPadding = FMargin(14.0f, 6.0f);
		Style.PressedPadding = FMargin(14.0f, 7.0f, 14.0f, 5.0f);
		return Style;
	}
}

class SOxygenPlanCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SOxygenPlanCanvas) {}
	SLATE_END_ARGS()

	DECLARE_DELEGATE_OneParam(FOnModuleClicked, FName);

	void Construct(const FArguments&)
	{
	}

	void SetSlice(TArray<FShipOxygenModuleView> Rooms, TArray<FShipOxygenModuleView> Tanks)
	{
		using namespace OxygenReadoutPrivate;

		Modules.Reset();
		Rects.Reset();

		int32 MinX = 0;
		int32 MinY = 0;
		int32 SpanX = 1;
		int32 SpanY = 1;
		if (Rooms.Num() > 0)
		{
			MinX = Rooms[0].GridPos.X;
			MinY = Rooms[0].GridPos.Y;
			int32 MaxX = MinX + FMath::Max(1, Rooms[0].CellSize.X);
			int32 MaxY = MinY + FMath::Max(1, Rooms[0].CellSize.Y);
			for (const FShipOxygenModuleView& Room : Rooms)
			{
				const int32 CellsX = FMath::Max(1, Room.CellSize.X);
				const int32 CellsY = FMath::Max(1, Room.CellSize.Y);
				MinX = FMath::Min(MinX, Room.GridPos.X);
				MinY = FMath::Min(MinY, Room.GridPos.Y);
				MaxX = FMath::Max(MaxX, Room.GridPos.X + CellsX);
				MaxY = FMath::Max(MaxY, Room.GridPos.Y + CellsY);
			}
			SpanX = FMath::Max(1, MaxX - MinX);
			SpanY = FMath::Max(1, MaxY - MinY);
		}

		const float PlanW = Pad * 2.0f + static_cast<float>(SpanX) * Cell;
		const float PlanH = Pad * 2.0f + static_cast<float>(SpanY) * Cell;
		for (const FShipOxygenModuleView& Room : Rooms)
		{
			const int32 CellsX = FMath::Max(1, Room.CellSize.X);
			const int32 CellsY = FMath::Max(1, Room.CellSize.Y);
			FModuleRect Rect;
			Rect.InstanceId = Room.InstanceId;
			Rect.bClickable = Room.bIsolated;
			Rect.Size = FVector2D(static_cast<float>(CellsX) * Cell - Gap, static_cast<float>(CellsY) * Cell - Gap);
			Rect.Position = FVector2D(
				Pad + static_cast<float>(Room.GridPos.X - MinX) * Cell,
				Pad + static_cast<float>(Room.GridPos.Y - MinY) * Cell);
			Modules.Add(Room);
			Rects.Add(Rect);
		}

		const bool bTanks = Tanks.Num() > 0;
		const float ColumnX = PlanW + (bTanks ? TankGap : 0.0f);
		float CursorY = Pad;
		const float StackHeight = PlanH - Pad * 2.0f;
		const float TankH = bTanks
			? FMath::Max(88.0f, (StackHeight - Gap * static_cast<float>(Tanks.Num() - 1)) / static_cast<float>(Tanks.Num()))
			: 0.0f;
		for (const FShipOxygenModuleView& Tank : Tanks)
		{
			FModuleRect Rect;
			Rect.InstanceId = Tank.InstanceId;
			Rect.bClickable = false;
			Rect.Size = FVector2D(TankCardW - Gap, TankH);
			Rect.Position = FVector2D(ColumnX, CursorY);
			CursorY += TankH + Gap;
			Modules.Add(Tank);
			Rects.Add(Rect);
		}

		DividerX = bTanks ? PlanW + TankGap * 0.5f : -1.0f;
		const float UsedH = bTanks ? FMath::Max(PlanH, CursorY + Pad - Gap) : PlanH;
		const float UsedW = bTanks ? ColumnX + TankCardW : PlanW;
		Desired = FVector2D(FMath::Max(UsedW, 280.0f), FMath::Max(UsedH, 96.0f));
		Invalidate(EInvalidateWidget::Paint | EInvalidateWidget::Layout);
	}

	FOnModuleClicked& OnModuleClicked() { return ModuleClicked; }

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(FMath::Max(Desired.X, 320.0), FMath::Max(Desired.Y, 80.0));
	}

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
		{
			return FReply::Unhandled();
		}

		const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
		for (const OxygenReadoutPrivate::FModuleRect& Rect : Rects)
		{
			if (!Rect.bClickable)
			{
				continue;
			}
			const bool bInside = Local.X >= Rect.Position.X && Local.Y >= Rect.Position.Y
				&& Local.X <= Rect.Position.X + Rect.Size.X
				&& Local.Y <= Rect.Position.Y + Rect.Size.Y;
			if (bInside)
			{
				ModuleClicked.ExecuteIfBound(Rect.InstanceId);
				return FReply::Handled();
			}
		}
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

		static const FSlateRoundedBoxBrush BlockBrush(FLinearColor::White, 4.0f);
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 10);
		if (DividerX >= 0.0f)
		{
			const float LineTop = OxygenReadoutPrivate::Pad;
			const float LineHeight = FMath::Max(8.0f, AllottedGeometry.GetLocalSize().Y - LineTop * 2.0f);
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(1.0f, LineHeight),
					FSlateLayoutTransform(FVector2f(DividerX, LineTop))),
				&BlockBrush,
				ESlateDrawEffect::None,
				FLinearColor(0.55f, 0.90f, 0.95f, 0.35f));
		}
		for (int32 Index = 0; Index < Modules.Num() && Index < Rects.Num(); ++Index)
		{
			const FShipOxygenModuleView& Module = Modules[Index];
			const OxygenReadoutPrivate::FModuleRect& Rect = Rects[Index];
			const FLinearColor Shell = Module.bTank
				? FLinearColor(0.10f, 0.16f, 0.13f, 1.0f)
				: FLinearColor(0.08f, 0.10f, 0.13f, 1.0f);
			const FLinearColor Fill = Module.bPumpedOut
				? FLinearColor(0.45f, 0.22f, 0.12f, 1.0f)
				: (Module.bTank
					? FLinearColor(0.25f, 0.62f, 0.38f, 1.0f)
					: FLinearColor(0.20f, 0.62f, 0.82f, 1.0f));
			const FLinearColor Edge = Module.bTank
				? FLinearColor(0.45f, 0.75f, 0.50f, 1.0f)
				: (Module.bIsolated
					? FLinearColor(0.55f, 0.90f, 0.95f, 1.0f)
					: FLinearColor(0.35f, 0.40f, 0.46f, 1.0f));

			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(Rect.Size), FSlateLayoutTransform(FVector2f(Rect.Position))),
				&BlockBrush,
				ESlateDrawEffect::None,
				Shell);

			const float FillHeight = Rect.Size.Y * FMath::Clamp(Module.Fill, 0.0f, 1.0f);
			if (FillHeight > 1.0f)
			{
				const FVector2D FillPos(Rect.Position.X, Rect.Position.Y + Rect.Size.Y - FillHeight);
				FSlateDrawElement::MakeBox(
					OutDrawElements,
					LayerId + 1,
					AllottedGeometry.ToPaintGeometry(FVector2f(Rect.Size.X, FillHeight), FSlateLayoutTransform(FVector2f(FillPos))),
					&BlockBrush,
					ESlateDrawEffect::None,
					Fill);
			}

			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId + 2,
				AllottedGeometry.ToPaintGeometry(FVector2f(Rect.Size.X, 2.0f), FSlateLayoutTransform(FVector2f(Rect.Position))),
				&BlockBrush,
				ESlateDrawEffect::None,
				Edge);

			const FText Caption = Module.bPumpedOut
				? NSLOCTEXT("SpaceshipCrew", "Oxygen_Pumped", "откачан")
				: (Module.bIsolated || Module.bTank
					? FText::Format(
						NSLOCTEXT("SpaceshipCrew", "Oxygen_FillPct", "{0}%"),
						FText::AsNumber(FMath::RoundToInt(Module.Fill * 100.0f)))
					: NSLOCTEXT("SpaceshipCrew", "Oxygen_Shared", "зона"));
			const FString Title = Module.DisplayName.IsEmpty()
				? Module.InstanceId.ToString()
				: Module.DisplayName.ToString();
			FSlateDrawElement::MakeText(
				OutDrawElements,
				LayerId + 3,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(Rect.Size.X - 8.0f, 16.0f),
					FSlateLayoutTransform(FVector2f(Rect.Position + FVector2D(6.0, 6.0)))),
				Title,
				Font,
				ESlateDrawEffect::None,
				FLinearColor::White);
			FSlateDrawElement::MakeText(
				OutDrawElements,
				LayerId + 3,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(Rect.Size.X - 8.0f, 16.0f),
					FSlateLayoutTransform(FVector2f(Rect.Position + FVector2D(6.0, 22.0)))),
				Caption,
				Font,
				ESlateDrawEffect::None,
				Edge);
		}
		return LayerId + 4;
	}

private:
	TArray<FShipOxygenModuleView> Modules;
	TArray<OxygenReadoutPrivate::FModuleRect> Rects;
	FVector2D Desired = FVector2D(320.0, 96.0);
	float DividerX = -1.0f;
	FOnModuleClicked ModuleClicked;
};

class SOxygenSchematic : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOxygenSchematic) {}
	SLATE_END_ARGS()

	DECLARE_DELEGATE_OneParam(FOnModuleClicked, FName);

	void Construct(const FArguments&)
	{
		PrevStyle = OxygenReadoutPrivate::MakeTabStyle(false);
		NextStyle = OxygenReadoutPrivate::MakeTabStyle(false);
		FSlateFontInfo DeckFont = FCoreStyle::GetDefaultFontStyle("Bold", 12);
		DeckFont.LetterSpacing = 80;

		ChildSlot
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 8.0f, 0.0f)
				[
					SAssignNew(PrevButton, SButton)
					.ButtonStyle(&PrevStyle)
					.Visibility(EVisibility::Collapsed)
					.OnClicked(this, &SOxygenSchematic::ShiftDeck, -1)
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_DeckPrev", "<"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
						.ColorAndOpacity(OxygenReadoutPrivate::Cyan())
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SAssignNew(DeckLabel, STextBlock)
					.Font(DeckFont)
					.ColorAndOpacity(OxygenReadoutPrivate::Cyan())
					.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_DeckOne", "ПАЛУБА 1"))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(8.0f, 0.0f, 0.0f, 0.0f)
				[
					SAssignNew(NextButton, SButton)
					.ButtonStyle(&NextStyle)
					.Visibility(EVisibility::Collapsed)
					.OnClicked(this, &SOxygenSchematic::ShiftDeck, 1)
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_DeckNext", ">"))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
						.ColorAndOpacity(OxygenReadoutPrivate::Cyan())
					]
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SAssignNew(Canvas, SOxygenPlanCanvas)
			]
		];

		Canvas->OnModuleClicked().BindSP(this, &SOxygenSchematic::HandleModuleClicked);
	}

	void SetPreferredDeck(const int32 DeckZ)
	{
		PreferredDeckZ = DeckZ;
		bHasPreferredDeck = true;
	}

	void SetModules(TArray<FShipOxygenModuleView> InModules)
	{
		Modules = MoveTemp(InModules);
		OxygenReadoutPrivate::CollectDecks(Modules, Decks);
		if (!bUserChoseDeck && bHasPreferredDeck && Decks.Contains(PreferredDeckZ))
		{
			SelectedDeckZ = PreferredDeckZ;
		}
		else if (!Decks.Contains(SelectedDeckZ))
		{
			SelectedDeckZ = Decks.Num() > 0 ? Decks[0] : 0;
		}
		RebuildSlice();
		UpdateDeckChrome();
	}

	FOnModuleClicked& OnModuleClicked() { return ModuleClicked; }

private:
	FReply ShiftDeck(const int32 Delta)
	{
		const int32 Index = Decks.IndexOfByKey(SelectedDeckZ);
		if (Index == INDEX_NONE || Decks.Num() < 2)
		{
			return FReply::Handled();
		}
		const int32 Next = FMath::Clamp(Index + Delta, 0, Decks.Num() - 1);
		if (Next == Index)
		{
			return FReply::Handled();
		}
		bUserChoseDeck = true;
		SelectedDeckZ = Decks[Next];
		RebuildSlice();
		UpdateDeckChrome();
		return FReply::Handled();
	}

	void RebuildSlice()
	{
		TArray<FShipOxygenModuleView> Rooms;
		TArray<FShipOxygenModuleView> Tanks;
		for (const FShipOxygenModuleView& Module : Modules)
		{
			if (Module.bTank)
			{
				Tanks.Add(Module);
			}
			else if (OxygenReadoutPrivate::OccupiesDeck(Module, SelectedDeckZ))
			{
				Rooms.Add(Module);
			}
		}
		if (Canvas.IsValid())
		{
			Canvas->SetSlice(MoveTemp(Rooms), MoveTemp(Tanks));
		}
	}

	void UpdateDeckChrome()
	{
		if (Decks.Num() == 0)
		{
			if (DeckLabel.IsValid())
			{
				DeckLabel->SetText(NSLOCTEXT("SpaceshipCrew", "Oxygen_NoDeck", "НЕТ ПАЛУБ"));
			}
			if (PrevButton.IsValid())
			{
				PrevButton->SetVisibility(EVisibility::Collapsed);
			}
			if (NextButton.IsValid())
			{
				NextButton->SetVisibility(EVisibility::Collapsed);
			}
			return;
		}

		const int32 Index = Decks.IndexOfByKey(SelectedDeckZ);
		const int32 Number = Index == INDEX_NONE ? 1 : Index + 1;
		if (DeckLabel.IsValid())
		{
			DeckLabel->SetText(FText::Format(
				NSLOCTEXT("SpaceshipCrew", "Oxygen_DeckLabel", "ПАЛУБА {0}"),
				FText::AsNumber(Number)));
		}
		const bool bCanSwitch = Decks.Num() > 1;
		const EVisibility Arrow = bCanSwitch ? EVisibility::Visible : EVisibility::Collapsed;
		if (PrevButton.IsValid())
		{
			PrevButton->SetVisibility(Arrow);
			PrevButton->SetEnabled(bCanSwitch && Index > 0);
		}
		if (NextButton.IsValid())
		{
			NextButton->SetVisibility(Arrow);
			NextButton->SetEnabled(bCanSwitch && Index >= 0 && Index < Decks.Num() - 1);
		}
	}

	void HandleModuleClicked(const FName ModuleInstanceId)
	{
		ModuleClicked.ExecuteIfBound(ModuleInstanceId);
	}

	TArray<FShipOxygenModuleView> Modules;
	TArray<int32> Decks;
	int32 SelectedDeckZ = 0;
	int32 PreferredDeckZ = 0;
	bool bHasPreferredDeck = false;
	bool bUserChoseDeck = false;
	FButtonStyle PrevStyle;
	FButtonStyle NextStyle;
	TSharedPtr<SButton> PrevButton;
	TSharedPtr<SButton> NextButton;
	TSharedPtr<STextBlock> DeckLabel;
	TSharedPtr<SOxygenPlanCanvas> Canvas;
	FOnModuleClicked ModuleClicked;
};

class SOxygenGauge : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SOxygenGauge) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
	}

	void SetFill(const float InFill, const FLinearColor& InColor)
	{
		const float Clamped = FMath::Clamp(InFill, 0.0f, 1.0f);
		if (FMath::IsNearlyEqual(Fill, Clamped) && Color.Equals(InColor))
		{
			return;
		}
		Fill = Clamped;
		Color = InColor;
		Invalidate(EInvalidateWidget::Paint);
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(160.0f, 12.0f);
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

		const FVector2D Size = AllottedGeometry.GetLocalSize();
		constexpr int32 Segments = 22;
		constexpr float Gap = 2.0f;
		const float SegmentWidth = FMath::Max(1.0f, (Size.X - Gap * static_cast<float>(Segments - 1)) / static_cast<float>(Segments));
		const int32 Lit = FMath::Clamp(FMath::RoundToInt(Fill * static_cast<float>(Segments)), 0, Segments);
		static const FSlateRoundedBoxBrush SegmentBrush(FLinearColor::White, 1.0f);
		const FLinearColor Off(0.09f, 0.12f, 0.14f, 1.0f);
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			const float X = static_cast<float>(Index) * (SegmentWidth + Gap);
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(SegmentWidth, Size.Y),
					FSlateLayoutTransform(FVector2f(X, 0.0f))),
				&SegmentBrush,
				ESlateDrawEffect::None,
				Index < Lit ? Color : Off);
		}
		return LayerId + 1;
	}

private:
	float Fill = 0.0f;
	FLinearColor Color = FLinearColor(0.55f, 0.90f, 0.95f, 1.0f);
};

void OxygenReadoutPrivate::ApplyOxygenReadout(
	const FOxygenFaceSlots& Slots,
	const FShipOxygenZoneStatus& Zone,
	const bool bHasData)
{
	const FText Dash = FText::FromString(TEXT("—"));
	const bool bZone = bHasData && Zone.bInsideModule;
	const float AtmoFill = bZone && Zone.Nominal > KINDA_SMALL_NUMBER
		? FMath::Clamp(Zone.Oxygen / Zone.Nominal, 0.0f, 1.0f)
		: 0.0f;
	const float TankFill = bHasData && Zone.TankCapacity > KINDA_SMALL_NUMBER
		? FMath::Clamp(Zone.TankStored / Zone.TankCapacity, 0.0f, 1.0f)
		: 0.0f;

	FText Status = NSLOCTEXT("SpaceshipCrew", "Oxygen_StatusWait", "НЕТ СИГНАЛА");
	FLinearColor StatusColor = Muted();
	if (bHasData && !Zone.bInsideModule)
	{
		Status = NSLOCTEXT("SpaceshipCrew", "Oxygen_StatusOutside", "ВНЕ ОТСЕКА");
		StatusColor = Amber();
	}
	else if (bZone && Zone.ConsumptionPerSecond <= KINDA_SMALL_NUMBER)
	{
		Status = NSLOCTEXT("SpaceshipCrew", "Oxygen_StatusIdle", "НЕТ РАСХОДА");
		StatusColor = Cyan();
	}
	else if (bZone && Zone.SecondsRemaining >= 0.0f && Zone.SecondsRemaining < 120.0f)
	{
		Status = NSLOCTEXT("SpaceshipCrew", "Oxygen_StatusCritical", "КРИТИЧНО");
		StatusColor = Alert();
	}
	else if (bZone && Zone.SecondsRemaining >= 0.0f && Zone.SecondsRemaining < 600.0f)
	{
		Status = NSLOCTEXT("SpaceshipCrew", "Oxygen_StatusLow", "НИЗКИЙ ЗАПАС");
		StatusColor = Amber();
	}
	else if (bZone)
	{
		Status = NSLOCTEXT("SpaceshipCrew", "Oxygen_StatusOk", "НОРМА");
		StatusColor = Cyan();
	}

	if (Slots.StatusText.IsValid())
	{
		Slots.StatusText->SetText(Status);
		Slots.StatusText->SetColorAndOpacity(StatusColor);
	}
	if (Slots.StatusLamp.IsValid())
	{
		Slots.StatusLamp->SetBorderBackgroundColor(StatusColor);
	}

	const FLinearColor AtmoColor = bZone ? MeterColor(AtmoFill) : Muted();
	SetReadout(Slots.AtmosphereValue, bZone ? FormatUnits(Zone.Oxygen) : Dash, AtmoColor, Slots.MainSize);
	SetReadout(
		Slots.AtmosphereFoot,
		bZone
			? FText::Format(
				NSLOCTEXT("SpaceshipCrew", "Oxygen_Nominal", "норма {0} ед."),
				FormatUnits(Zone.Nominal))
			: (bHasData
				? NSLOCTEXT("SpaceshipCrew", "Oxygen_OutsideFoot", "вне герметичной зоны")
				: NSLOCTEXT("SpaceshipCrew", "Oxygen_NoDataFoot", "нет данных")),
		Muted(),
		Slots.FootSize);
	if (Slots.AtmosphereGauge.IsValid())
	{
		Slots.AtmosphereGauge->SetFill(AtmoFill, AtmoColor);
	}

	const FLinearColor TankColor = !bHasData
		? Muted()
		: (TankFill < 0.10f ? Amber() : FLinearColor(0.40f, 0.82f, 0.52f, 1.0f));
	SetReadout(Slots.TankValue, bHasData ? FormatUnits(Zone.TankStored) : Dash, TankColor, Slots.MainSize);
	SetReadout(
		Slots.TankFoot,
		bHasData
			? FText::Format(
				NSLOCTEXT("SpaceshipCrew", "Oxygen_TankOf", "из {0} ед."),
				FormatUnits(Zone.TankCapacity))
			: NSLOCTEXT("SpaceshipCrew", "Oxygen_NoDataFoot", "нет данных"),
		Muted(),
		Slots.FootSize);
	if (Slots.TankGauge.IsValid())
	{
		Slots.TankGauge->SetFill(TankFill, TankColor);
	}

	SetReadout(Slots.RateValue, bZone ? FormatRate(Zone.ConsumptionPerSecond) : Dash, bZone ? Cyan() : Muted(), Slots.RateSize);
	SetReadout(Slots.RateFoot, NSLOCTEXT("SpaceshipCrew", "Oxygen_RateFoot", "сейчас"), Muted(), Slots.FootSize);
	SetReadout(Slots.CrewValue, bZone ? FText::AsNumber(Zone.CrewCount) : Dash, bZone ? Cyan() : Muted(), Slots.RateSize);
	SetReadout(Slots.CrewFoot, NSLOCTEXT("SpaceshipCrew", "Oxygen_CrewFoot", "в зоне"), Muted(), Slots.FootSize);

	if (bZone && Zone.SecondsRemaining < 0.0f)
	{
		SetReadout(Slots.TimeValue, NSLOCTEXT("SpaceshipCrew", "Oxygen_NoDrain", "не расходуется"), StatusColor, Slots.IdleTimeSize);
		SetReadout(Slots.TimeFoot, NSLOCTEXT("SpaceshipCrew", "Oxygen_IdleFoot", "расход нулевой"), Muted(), Slots.FootSize);
	}
	else if (bZone)
	{
		SetReadout(Slots.TimeValue, FormatDuration(Zone.SecondsRemaining), StatusColor, Slots.TimeSize);
		SetReadout(Slots.TimeFoot, NSLOCTEXT("SpaceshipCrew", "Oxygen_TimeFoot", "при текущем расходе"), Muted(), Slots.FootSize);
	}
	else
	{
		SetReadout(Slots.TimeValue, Dash, Muted(), Slots.TimeSize);
		SetReadout(
			Slots.TimeFoot,
			bHasData
				? NSLOCTEXT("SpaceshipCrew", "Oxygen_NoZoneFoot", "зона не определена")
				: NSLOCTEXT("SpaceshipCrew", "Oxygen_NoDataFoot", "нет данных"),
			Muted(),
			Slots.FootSize);
	}
}

class SOxygenBezel : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SOxygenBezel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(8.0f, 8.0f);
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

		const FVector2D Size = AllottedGeometry.GetLocalSize();
		static const FSlateRoundedBoxBrush ArmBrush(FLinearColor::White, 0.0f);
		const FLinearColor Mark = OxygenReadoutPrivate::Cyan();
		const float Inset = 8.0f;
		const float Arm = 16.0f;
		const float Thick = 2.0f;
		const FVector2D Corners[4] = {
			FVector2D(Inset, Inset),
			FVector2D(Size.X - Inset - Arm, Inset),
			FVector2D(Inset, Size.Y - Inset - Thick),
			FVector2D(Size.X - Inset - Arm, Size.Y - Inset - Thick),
		};
		const FVector2D Verticals[4] = {
			FVector2D(Inset, Inset),
			FVector2D(Size.X - Inset - Thick, Inset),
			FVector2D(Inset, Size.Y - Inset - Arm),
			FVector2D(Size.X - Inset - Thick, Size.Y - Inset - Arm),
		};
		for (const FVector2D& Origin : Corners)
		{
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(Arm, Thick), FSlateLayoutTransform(FVector2f(Origin))),
				&ArmBrush,
				ESlateDrawEffect::None,
				Mark);
		}
		for (const FVector2D& Origin : Verticals)
		{
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(Thick, Arm), FSlateLayoutTransform(FVector2f(Origin))),
				&ArmBrush,
				ESlateDrawEffect::None,
				Mark);
		}
		return LayerId + 1;
	}
};

class SOxygenReadoutRoot : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOxygenReadoutRoot) {}
	SLATE_END_ARGS()

	DECLARE_DELEGATE_OneParam(FOnModuleClicked, FName);

	void Construct(const FArguments&)
	{
		using namespace OxygenReadoutPrivate;

		SummaryStyle = MakeTabStyle(true);
		MapStyle = MakeTabStyle(false);

		FSlateFontInfo KickerFont = FCoreStyle::GetDefaultFontStyle("Bold", 10);
		KickerFont.LetterSpacing = 140;
		FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 20);
		TitleFont.LetterSpacing = 80;
		const FSlateFontInfo StatusFont = FCoreStyle::GetDefaultFontStyle("Bold", 12);

		HintText = SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
			.ColorAndOpacity(Muted())
			.AutoWrapText(true)
			.Text(NSLOCTEXT(
				"SpaceshipCrew",
				"Oxygen_SchematicHint",
				"Клик по закрытому отсеку откачивает воздух в бак. Повторный клик закачивает обратно."));

		ChildSlot
		[
			SNew(SBox)
			.WidthOverride(820.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.012f, 0.022f, 0.030f, 0.96f))
				.Padding(0.0f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SOxygenBezel)
					]
					+ SOverlay::Slot()
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f))
						.Padding(FMargin(22.0f, 18.0f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 0.0f, 0.0f, 10.0f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot()
								.FillWidth(1.0f)
								.VAlign(VAlign_Center)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot()
									.AutoHeight()
									[
										SNew(STextBlock)
										.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_Kicker", "ЖИЗНЕОБЕСПЕЧЕНИЕ"))
										.Font(KickerFont)
										.ColorAndOpacity(Muted())
									]
									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(0.0f, 2.0f, 0.0f, 0.0f)
									[
										SNew(STextBlock)
										.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_Title", "КИСЛОРОД"))
										.Font(TitleFont)
										.ColorAndOpacity(Cyan())
									]
									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(0.0f, 6.0f, 0.0f, 0.0f)
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot()
										.AutoWidth()
										.VAlign(VAlign_Center)
										.Padding(0.0f, 0.0f, 8.0f, 0.0f)
										[
											SNew(SBox)
											.WidthOverride(8.0f)
											.HeightOverride(8.0f)
											[
												SAssignNew(StatusLamp, SBorder)
												.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
												.BorderBackgroundColor(Cyan())
											]
										]
										+ SHorizontalBox::Slot()
										.FillWidth(1.0f)
										.VAlign(VAlign_Center)
										[
											SAssignNew(StatusText, STextBlock)
											.Font(StatusFont)
											.ColorAndOpacity(Cyan())
											.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_StatusWait", "НЕТ СИГНАЛА"))
										]
									]
								]
								+ SHorizontalBox::Slot()
								.AutoWidth()
								.VAlign(VAlign_Center)
								.Padding(8.0f, 0.0f, 8.0f, 0.0f)
								[
									SAssignNew(SummaryButton, SButton)
									.ButtonStyle(&SummaryStyle)
									.OnClicked(this, &SOxygenReadoutRoot::ShowSummary)
									[
										SAssignNew(SummaryLabel, STextBlock)
										.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_TabSummary", "СВОДКА"))
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
										.ColorAndOpacity(Cyan())
									]
								]
								+ SHorizontalBox::Slot()
								.AutoWidth()
								.VAlign(VAlign_Center)
								[
									SAssignNew(MapButton, SButton)
									.ButtonStyle(&MapStyle)
									.OnClicked(this, &SOxygenReadoutRoot::ShowSchematic)
									[
										SAssignNew(MapLabel, STextBlock)
										.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_TabMap", "СХЕМА"))
										.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
										.ColorAndOpacity(Muted())
									]
								]
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 0.0f, 0.0f, 12.0f)
							[
								SNew(SBox)
								.HeightOverride(1.0f)
								[
									SNew(SBorder)
									.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
									.BorderBackgroundColor(FLinearColor(0.55f, 0.90f, 0.95f, 0.35f))
								]
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SAssignNew(SummaryBox, SBox)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot()
									.AutoHeight()
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot()
										.FillWidth(1.0f)
										.Padding(0.0f, 0.0f, 6.0f, 0.0f)
										[
											MakeInstrument(
												NSLOCTEXT("SpaceshipCrew", "Oxygen_AtmoLabel", "АТМОСФЕРА ЗОНЫ"),
												AtmosphereValue,
												AtmosphereFoot,
												AtmosphereGauge,
												NSLOCTEXT("SpaceshipCrew", "Oxygen_Unit", "ЕД."),
												true)
										]
										+ SHorizontalBox::Slot()
										.FillWidth(1.0f)
										.Padding(6.0f, 0.0f, 0.0f, 0.0f)
										[
											MakeInstrument(
												NSLOCTEXT("SpaceshipCrew", "Oxygen_TankLabel", "РЕЗЕРВУАР"),
												TankValue,
												TankFoot,
												TankGauge,
												NSLOCTEXT("SpaceshipCrew", "Oxygen_Unit", "ЕД."),
												true)
										]
									]
									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(0.0f, 8.0f, 0.0f, 0.0f)
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot()
										.FillWidth(0.8f)
										.Padding(0.0f, 0.0f, 6.0f, 0.0f)
										[
											MakeInstrument(
												NSLOCTEXT("SpaceshipCrew", "Oxygen_RateLabel", "РАСХОД"),
												RateValue,
												RateFoot,
												RateGauge,
												NSLOCTEXT("SpaceshipCrew", "Oxygen_RateUnit", "ЕД/С"),
												false)
										]
										+ SHorizontalBox::Slot()
										.FillWidth(0.7f)
										.Padding(6.0f, 0.0f)
										[
											MakeInstrument(
												NSLOCTEXT("SpaceshipCrew", "Oxygen_CrewLabel", "ЭКИПАЖ"),
												CrewValue,
												CrewFoot,
												CrewGauge,
												NSLOCTEXT("SpaceshipCrew", "Oxygen_CrewUnit", "ЧЕЛ."),
												false)
										]
										+ SHorizontalBox::Slot()
										.FillWidth(1.4f)
										.Padding(6.0f, 0.0f, 0.0f, 0.0f)
										[
											MakeInstrument(
												NSLOCTEXT("SpaceshipCrew", "Oxygen_TimeLabel", "ЗАПАС ВРЕМЕНИ"),
												TimeValue,
												TimeFoot,
												TimeGauge,
												FText::GetEmpty(),
												false)
										]
									]
								]
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SAssignNew(SchematicBox, SBox)
								.Visibility(EVisibility::Collapsed)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(0.0f, 0.0f, 0.0f, 8.0f)
									[
										SNew(STextBlock)
										.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_Cutaway", "ВИД СВЕРХУ"))
										.Font(KickerFont)
										.ColorAndOpacity(Muted())
									]
									+ SVerticalBox::Slot()
									.AutoHeight()
									[
										SAssignNew(Schematic, SOxygenSchematic)
									]
									+ SVerticalBox::Slot()
									.AutoHeight()
									.Padding(0.0f, 10.0f, 0.0f, 0.0f)
									[
										HintText.ToSharedRef()
									]
								]
							]
						]
					]
				]
			]
		];

		Schematic->OnModuleClicked().BindSP(this, &SOxygenReadoutRoot::HandleModuleClicked);
		SetZone(FShipOxygenZoneStatus(), false);
	}

	void SetZone(const FShipOxygenZoneStatus& Zone, const bool bHasData)
	{
		OxygenReadoutPrivate::FOxygenFaceSlots Slots;
		Slots.StatusText = StatusText;
		Slots.StatusLamp = StatusLamp;
		Slots.AtmosphereValue = AtmosphereValue;
		Slots.AtmosphereFoot = AtmosphereFoot;
		Slots.AtmosphereGauge = AtmosphereGauge;
		Slots.TankValue = TankValue;
		Slots.TankFoot = TankFoot;
		Slots.TankGauge = TankGauge;
		Slots.RateValue = RateValue;
		Slots.RateFoot = RateFoot;
		Slots.CrewValue = CrewValue;
		Slots.CrewFoot = CrewFoot;
		Slots.TimeValue = TimeValue;
		Slots.TimeFoot = TimeFoot;
		OxygenReadoutPrivate::ApplyOxygenReadout(Slots, Zone, bHasData);
	}

	void SetPreferredDeck(const int32 DeckZ)
	{
		if (Schematic.IsValid())
		{
			Schematic->SetPreferredDeck(DeckZ);
		}
	}

	void SetModules(TArray<FShipOxygenModuleView> Modules)
	{
		if (Schematic.IsValid())
		{
			Schematic->SetModules(MoveTemp(Modules));
		}
	}

	FOnModuleClicked& OnModuleClicked() { return ModuleClicked; }

private:
	TSharedRef<SWidget> MakeInstrument(
		const FText& Label,
		TSharedPtr<STextBlock>& OutValue,
		TSharedPtr<STextBlock>& OutFoot,
		TSharedPtr<SOxygenGauge>& OutGauge,
		const FText& Unit,
		const bool bWithGauge)
	{
		FSlateFontInfo LabelFont = FCoreStyle::GetDefaultFontStyle("Bold", 10);
		LabelFont.LetterSpacing = 80;
		const FSlateFontInfo UnitFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);

		TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(LabelFont)
				.ColorAndOpacity(OxygenReadoutPrivate::Muted())
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Bottom)
				[
					SAssignNew(OutValue, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 26))
					.ColorAndOpacity(FLinearColor::White)
					.Text(FText::FromString(TEXT("—")))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Bottom)
				.Padding(6.0f, 0.0f, 0.0f, 3.0f)
				[
					SNew(STextBlock)
					.Text(Unit)
					.Font(UnitFont)
					.ColorAndOpacity(OxygenReadoutPrivate::Muted())
					.Visibility(Unit.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
				]
			];

		if (bWithGauge)
		{
			Column->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 8.0f, 0.0f, 0.0f)
			[
				SNew(SBox)
				.HeightOverride(12.0f)
				[
					SAssignNew(OutGauge, SOxygenGauge)
				]
			];
		}

		Column->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 4.0f, 0.0f, 0.0f)
		[
			SAssignNew(OutFoot, STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
			.ColorAndOpacity(OxygenReadoutPrivate::Muted())
		];

		return SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.035f, 0.055f, 0.070f, 1.0f))
			.Padding(FMargin(12.0f, 10.0f))
			[
				Column
			];
	}

	void PaintTabs(const bool bSummary)
	{
		SummaryStyle = OxygenReadoutPrivate::MakeTabStyle(bSummary);
		MapStyle = OxygenReadoutPrivate::MakeTabStyle(!bSummary);
		if (SummaryButton.IsValid())
		{
			SummaryButton->SetButtonStyle(&SummaryStyle);
		}
		if (MapButton.IsValid())
		{
			MapButton->SetButtonStyle(&MapStyle);
		}
		if (SummaryLabel.IsValid())
		{
			SummaryLabel->SetColorAndOpacity(bSummary ? OxygenReadoutPrivate::Cyan() : OxygenReadoutPrivate::Muted());
		}
		if (MapLabel.IsValid())
		{
			MapLabel->SetColorAndOpacity(bSummary ? OxygenReadoutPrivate::Muted() : OxygenReadoutPrivate::Cyan());
		}
	}

	FReply ShowSummary()
	{
		if (SummaryBox.IsValid())
		{
			SummaryBox->SetVisibility(EVisibility::Visible);
		}
		if (SchematicBox.IsValid())
		{
			SchematicBox->SetVisibility(EVisibility::Collapsed);
		}
		PaintTabs(true);
		return FReply::Handled();
	}

	FReply ShowSchematic()
	{
		if (SummaryBox.IsValid())
		{
			SummaryBox->SetVisibility(EVisibility::Collapsed);
		}
		if (SchematicBox.IsValid())
		{
			SchematicBox->SetVisibility(EVisibility::Visible);
		}
		PaintTabs(false);
		return FReply::Handled();
	}

	void HandleModuleClicked(const FName ModuleInstanceId)
	{
		ModuleClicked.ExecuteIfBound(ModuleInstanceId);
	}

	FButtonStyle SummaryStyle;
	FButtonStyle MapStyle;
	TSharedPtr<SButton> SummaryButton;
	TSharedPtr<SButton> MapButton;
	TSharedPtr<STextBlock> SummaryLabel;
	TSharedPtr<STextBlock> MapLabel;
	TSharedPtr<SBorder> StatusLamp;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<STextBlock> AtmosphereValue;
	TSharedPtr<STextBlock> AtmosphereFoot;
	TSharedPtr<STextBlock> TankValue;
	TSharedPtr<STextBlock> TankFoot;
	TSharedPtr<STextBlock> RateValue;
	TSharedPtr<STextBlock> RateFoot;
	TSharedPtr<STextBlock> CrewValue;
	TSharedPtr<STextBlock> CrewFoot;
	TSharedPtr<STextBlock> TimeValue;
	TSharedPtr<STextBlock> TimeFoot;
	TSharedPtr<SOxygenGauge> AtmosphereGauge;
	TSharedPtr<SOxygenGauge> TankGauge;
	TSharedPtr<SOxygenGauge> RateGauge;
	TSharedPtr<SOxygenGauge> CrewGauge;
	TSharedPtr<SOxygenGauge> TimeGauge;
	TSharedPtr<STextBlock> HintText;
	TSharedPtr<SBox> SummaryBox;
	TSharedPtr<SBox> SchematicBox;
	TSharedPtr<SOxygenSchematic> Schematic;
	FOnModuleClicked ModuleClicked;
};

class SOxygenPanelFace : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOxygenPanelFace) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
		using namespace OxygenReadoutPrivate;

		FSlateFontInfo KickerFont = FCoreStyle::GetDefaultFontStyle("Bold", 14);
		KickerFont.LetterSpacing = 120;
		FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 28);
		TitleFont.LetterSpacing = 60;

		ChildSlot
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.012f, 0.022f, 0.030f, 1.0f))
			.Padding(FMargin(16.0f, 14.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_Kicker", "ЖИЗНЕОБЕСПЕЧЕНИЕ"))
					.Font(KickerFont)
					.ColorAndOpacity(Muted())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_Title", "КИСЛОРОД"))
					.Font(TitleFont)
					.ColorAndOpacity(Cyan())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 8.0f, 0.0f, 8.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						SNew(SBox)
						.WidthOverride(10.0f)
						.HeightOverride(10.0f)
						[
							SAssignNew(StatusLamp, SBorder)
							.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
							.BorderBackgroundColor(Cyan())
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						SAssignNew(StatusText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
						.ColorAndOpacity(Cyan())
						.Text(NSLOCTEXT("SpaceshipCrew", "Oxygen_StatusWait", "НЕТ СИГНАЛА"))
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 10.0f)
				[
					SNew(SBox)
					.HeightOverride(1.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.55f, 0.90f, 0.95f, 0.35f))
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					MakeCard(
						NSLOCTEXT("SpaceshipCrew", "Oxygen_AtmoLabel", "АТМОСФЕРА ЗОНЫ"),
						AtmosphereValue,
						AtmosphereFoot,
						AtmosphereGauge,
						NSLOCTEXT("SpaceshipCrew", "Oxygen_Unit", "ЕД."),
						true)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					MakeCard(
						NSLOCTEXT("SpaceshipCrew", "Oxygen_TankLabel", "РЕЗЕРВУАР"),
						TankValue,
						TankFoot,
						TankGauge,
						NSLOCTEXT("SpaceshipCrew", "Oxygen_Unit", "ЕД."),
						true)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						MakeCard(
							NSLOCTEXT("SpaceshipCrew", "Oxygen_RateLabel", "РАСХОД"),
							RateValue,
							RateFoot,
							RateGauge,
							NSLOCTEXT("SpaceshipCrew", "Oxygen_RateUnit", "ЕД/С"),
							false)
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						MakeCard(
							NSLOCTEXT("SpaceshipCrew", "Oxygen_CrewLabel", "ЭКИПАЖ"),
							CrewValue,
							CrewFoot,
							CrewGauge,
							NSLOCTEXT("SpaceshipCrew", "Oxygen_CrewUnit", "ЧЕЛ."),
							false)
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					MakeCard(
						NSLOCTEXT("SpaceshipCrew", "Oxygen_TimeLabel", "ЗАПАС ВРЕМЕНИ"),
						TimeValue,
						TimeFoot,
						TimeGauge,
						FText::GetEmpty(),
						false)
				]
			]
		];

		SetZone(FShipOxygenZoneStatus(), false);
	}

	void SetZone(const FShipOxygenZoneStatus& Zone, const bool bHasData)
	{
		OxygenReadoutPrivate::FOxygenFaceSlots Slots;
		Slots.StatusText = StatusText;
		Slots.StatusLamp = StatusLamp;
		Slots.AtmosphereValue = AtmosphereValue;
		Slots.AtmosphereFoot = AtmosphereFoot;
		Slots.AtmosphereGauge = AtmosphereGauge;
		Slots.TankValue = TankValue;
		Slots.TankFoot = TankFoot;
		Slots.TankGauge = TankGauge;
		Slots.RateValue = RateValue;
		Slots.RateFoot = RateFoot;
		Slots.CrewValue = CrewValue;
		Slots.CrewFoot = CrewFoot;
		Slots.TimeValue = TimeValue;
		Slots.TimeFoot = TimeFoot;
		Slots.MainSize = 34;
		Slots.RateSize = 26;
		Slots.TimeSize = 36;
		Slots.IdleTimeSize = 20;
		Slots.FootSize = 13;
		OxygenReadoutPrivate::ApplyOxygenReadout(Slots, Zone, bHasData);
	}

private:
	TSharedRef<SWidget> MakeCard(
		const FText& Label,
		TSharedPtr<STextBlock>& OutValue,
		TSharedPtr<STextBlock>& OutFoot,
		TSharedPtr<SOxygenGauge>& OutGauge,
		const FText& Unit,
		const bool bWithGauge)
	{
		FSlateFontInfo LabelFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);
		LabelFont.LetterSpacing = 70;

		TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(Label)
				.Font(LabelFont)
				.ColorAndOpacity(OxygenReadoutPrivate::Muted())
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 2.0f, 0.0f, 0.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Bottom)
				[
					SAssignNew(OutValue, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 34))
					.ColorAndOpacity(FLinearColor::White)
					.Text(FText::FromString(TEXT("—")))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Bottom)
				.Padding(6.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(STextBlock)
					.Text(Unit)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
					.ColorAndOpacity(OxygenReadoutPrivate::Muted())
					.Visibility(Unit.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
				]
			];

		if (bWithGauge)
		{
			Column->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 6.0f, 0.0f, 0.0f)
			[
				SNew(SBox)
				.HeightOverride(12.0f)
				[
					SAssignNew(OutGauge, SOxygenGauge)
				]
			];
		}

		Column->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 2.0f, 0.0f, 0.0f)
		[
			SAssignNew(OutFoot, STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
			.ColorAndOpacity(OxygenReadoutPrivate::Muted())
		];

		return SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.035f, 0.055f, 0.070f, 1.0f))
			.Padding(FMargin(10.0f, 8.0f))
			[
				Column
			];
	}

	TSharedPtr<SBorder> StatusLamp;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<STextBlock> AtmosphereValue;
	TSharedPtr<STextBlock> AtmosphereFoot;
	TSharedPtr<STextBlock> TankValue;
	TSharedPtr<STextBlock> TankFoot;
	TSharedPtr<STextBlock> RateValue;
	TSharedPtr<STextBlock> RateFoot;
	TSharedPtr<STextBlock> CrewValue;
	TSharedPtr<STextBlock> CrewFoot;
	TSharedPtr<STextBlock> TimeValue;
	TSharedPtr<STextBlock> TimeFoot;
	TSharedPtr<SOxygenGauge> AtmosphereGauge;
	TSharedPtr<SOxygenGauge> TankGauge;
	TSharedPtr<SOxygenGauge> RateGauge;
	TSharedPtr<SOxygenGauge> CrewGauge;
	TSharedPtr<SOxygenGauge> TimeGauge;
};

UOxygenReadoutWidget::UOxygenReadoutWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bHasScriptImplementedTick = true;
}

void UOxygenReadoutWidget::SetPanelActor(AActor* InPanelActor)
{
	PanelActor = InPanelActor;
	RefreshFromShip();
}

TSharedRef<SWidget> UOxygenReadoutWidget::RebuildWidget()
{
	Root.Reset();
	TSharedRef<SOxygenReadoutRoot> Panel = SAssignNew(Root, SOxygenReadoutRoot);
	Panel->OnModuleClicked().BindUObject(this, &UOxygenReadoutWidget::HandlePump);

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			Panel
		];
}

void UOxygenReadoutWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetAnchorsInViewport(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
	SetAlignmentInViewport(FVector2D::ZeroVector);
}

void UOxygenReadoutWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshFromShip();
}

void UOxygenReadoutWidget::RefreshFromShip()
{
	if (!Root.IsValid())
	{
		return;
	}

	const UWorld* World = GetWorld();
	const AActor* Panel = PanelActor.Get();
	const UShipOxygenSubsystem* Oxygen = World ? World->GetSubsystem<UShipOxygenSubsystem>() : nullptr;
	if (!Oxygen || !Oxygen->IsBound() || !Panel)
	{
		Root->SetZone(FShipOxygenZoneStatus(), false);
		return;
	}

	Root->SetZone(Oxygen->GetZoneAtLocation(Panel->GetActorLocation()), true);

	int32 DeckZ = 0;
	if (Oxygen->GetDeckZAtLocation(Panel->GetActorLocation(), DeckZ))
	{
		Root->SetPreferredDeck(DeckZ);
	}

	TArray<FShipOxygenModuleView> Modules;
	Oxygen->GetSchematic(Modules);
	Root->SetModules(MoveTemp(Modules));
}

void UOxygenReadoutWidget::HandlePump(const FName ModuleInstanceId)
{
	if (UWorld* World = GetWorld())
	{
		if (UShipOxygenSubsystem* Oxygen = World->GetSubsystem<UShipOxygenSubsystem>())
		{
			Oxygen->TryTogglePump(ModuleInstanceId);
		}
	}
	RefreshFromShip();
}

UOxygenPanelScreenWidget::UOxygenPanelScreenWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UOxygenPanelScreenWidget::SetPanelActor(AActor* InPanelActor)
{
	PanelActor = InPanelActor;
	RefreshFromShip();
}

TSharedRef<SWidget> UOxygenPanelScreenWidget::RebuildWidget()
{
	Face.Reset();
	return SAssignNew(Face, SOxygenPanelFace);
}

void UOxygenPanelScreenWidget::RefreshFromShip()
{
	if (!Face.IsValid())
	{
		return;
	}

	const UWorld* World = GetWorld();
	const AActor* Panel = PanelActor.Get();
	const UShipOxygenSubsystem* Oxygen = World ? World->GetSubsystem<UShipOxygenSubsystem>() : nullptr;
	if (!Oxygen || !Oxygen->IsBound() || !Panel)
	{
		Face->SetZone(FShipOxygenZoneStatus(), false);
		return;
	}

	Face->SetZone(Oxygen->GetZoneAtLocation(Panel->GetActorLocation()), true);
}
