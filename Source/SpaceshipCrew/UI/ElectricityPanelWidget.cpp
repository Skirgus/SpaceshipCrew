#include "ElectricityPanelWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "ShipModule/PowerGridSimulation.h"
#include "ShipModule/ShipOxygenSubsystem.h"
#include "ShipModule/ShipPowerSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace ElectricityPanelPrivate
{
	constexpr float Cell = 84.0f;
	constexpr float Pad = 12.0f;
	constexpr float Gap = 6.0f;

	struct FModuleRect
	{
		FName InstanceId;
		FVector2D Position = FVector2D::ZeroVector;
		FVector2D Size = FVector2D::ZeroVector;
	};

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

	static FText Whole(const float Value)
	{
		return FText::AsNumber(FMath::RoundToInt(Value));
	}

	static FText ModeLabel(const FPowerGridSimulation::EMode Mode)
	{
		switch (Mode)
		{
		case FPowerGridSimulation::EMode::Idle:
			return NSLOCTEXT("SpaceshipCrew", "PowerMode_Idle", "Холостой");
		case FPowerGridSimulation::EMode::Boost:
			return NSLOCTEXT("SpaceshipCrew", "PowerMode_Boost", "Форсаж");
		case FPowerGridSimulation::EMode::Overload:
			return NSLOCTEXT("SpaceshipCrew", "PowerMode_Overload", "Перегрузка");
		case FPowerGridSimulation::EMode::Shutdown:
			return NSLOCTEXT("SpaceshipCrew", "PowerMode_Shutdown", "Останов");
		case FPowerGridSimulation::EMode::Nominal:
		default:
			return NSLOCTEXT("SpaceshipCrew", "PowerMode_Nominal", "Номинал");
		}
	}

	static void CollectProblems(const FShipPowerModuleView& Module, TArray<FText>& OutLabels)
	{
		OutLabels.Reset();
		if (Module.bOnFire)
		{
			OutLabels.Add(NSLOCTEXT("SpaceshipCrew", "PowerProblem_Fire", "пожар"));
		}
		if (Module.bSparking)
		{
			OutLabels.Add(NSLOCTEXT("SpaceshipCrew", "PowerProblem_Short", "короткое"));
		}
		if (Module.bWiringBroken && !Module.bSparking && !Module.bOnFire)
		{
			OutLabels.Add(NSLOCTEXT("SpaceshipCrew", "PowerProblem_Break", "обрыв"));
		}
		if (Module.bHullBreach)
		{
			OutLabels.Add(NSLOCTEXT("SpaceshipCrew", "PowerProblem_Breach", "пробоина"));
		}
		if (!Module.bReached)
		{
			OutLabels.Add(NSLOCTEXT("SpaceshipCrew", "PowerProblem_NoPath", "нет пути"));
		}
		if (Module.bUnderfed)
		{
			OutLabels.Add(NSLOCTEXT("SpaceshipCrew", "PowerProblem_Underfed", "недокорм"));
		}
	}

	static FText JoinLabels(const TArray<FText>& Labels)
	{
		FString Line;
		for (const FText& Label : Labels)
		{
			if (!Line.IsEmpty())
			{
				Line += TEXT(", ");
			}
			Line += Label.ToString();
		}
		return FText::FromString(Line);
	}

	static FText ModuleTitle(const FShipPowerModuleView& Module)
	{
		return Module.DisplayName.IsEmpty() ? FText::FromName(Module.InstanceId) : Module.DisplayName;
	}

	static void BlockColors(const FShipPowerModuleView& Module, FLinearColor& OutFill, FLinearColor& OutEdge)
	{
		OutFill = FLinearColor(0.08f, 0.16f, 0.18f, 1.0f);
		OutEdge = Cyan();
		if (!Module.bPowered)
		{
			OutFill = FLinearColor(0.05f, 0.06f, 0.07f, 1.0f);
			OutEdge = Muted();
		}
		if (Module.bUnderfed)
		{
			OutEdge = Amber();
		}
		if (!Module.bReached)
		{
			OutFill = FLinearColor(0.06f, 0.07f, 0.09f, 1.0f);
			OutEdge = FLinearColor(0.45f, 0.48f, 0.55f, 1.0f);
		}
		if (Module.bWiringBroken && !Module.bSparking && !Module.bOnFire)
		{
			OutFill = FLinearColor(0.16f, 0.12f, 0.06f, 1.0f);
			OutEdge = Amber();
		}
		if (Module.bHullBreach)
		{
			OutFill = FLinearColor(0.22f, 0.10f, 0.06f, 1.0f);
			OutEdge = FLinearColor(0.95f, 0.55f, 0.22f, 1.0f);
		}
		if (Module.bSparking)
		{
			OutFill = FLinearColor(0.28f, 0.16f, 0.04f, 1.0f);
			OutEdge = Amber();
		}
		if (Module.bOnFire)
		{
			OutFill = FLinearColor(0.32f, 0.08f, 0.06f, 1.0f);
			OutEdge = Alert();
		}
	}

	static void CollectDecks(const TArray<FShipPowerModuleView>& Modules, TArray<int32>& OutDecks)
	{
		OutDecks.Reset();
		for (const FShipPowerModuleView& Module : Modules)
		{
			const int32 CellsZ = FMath::Max(1, Module.CellSize.Z);
			for (int32 DeckZ = Module.GridPos.Z; DeckZ < Module.GridPos.Z + CellsZ; ++DeckZ)
			{
				OutDecks.AddUnique(DeckZ);
			}
		}
		OutDecks.Sort();
	}

	static bool OccupiesDeck(const FShipPowerModuleView& Module, const int32 DeckZ)
	{
		const int32 CellsZ = FMath::Max(1, Module.CellSize.Z);
		return DeckZ >= Module.GridPos.Z && DeckZ < Module.GridPos.Z + CellsZ;
	}

	static FButtonStyle MakeTabStyle()
	{
		FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
		const FLinearColor Base(0.05f, 0.07f, 0.09f, 1.0f);
		Style.Normal.TintColor = FSlateColor(Base);
		Style.Hovered.TintColor = FSlateColor(Base + FLinearColor(0.05f, 0.08f, 0.08f, 0.0f));
		Style.Pressed.TintColor = FSlateColor(FLinearColor(0.16f, 0.42f, 0.46f, 1.0f));
		Style.Disabled.TintColor = FSlateColor(Base);
		Style.NormalPadding = FMargin(14.0f, 6.0f);
		Style.PressedPadding = FMargin(14.0f, 7.0f, 14.0f, 5.0f);
		return Style;
	}

	static bool HitRect(const FModuleRect& Rect, const FVector2D& Local)
	{
		return Local.X >= Rect.Position.X && Local.Y >= Rect.Position.Y
			&& Local.X <= Rect.Position.X + Rect.Size.X
			&& Local.Y <= Rect.Position.Y + Rect.Size.Y;
	}
}

class SElectricityPlanCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SElectricityPlanCanvas) {}
	SLATE_END_ARGS()

	DECLARE_DELEGATE_OneParam(FOnModule, FName);

	void Construct(const FArguments&)
	{
	}

	void SetSlice(TArray<FShipPowerModuleView> InModules)
	{
		using namespace ElectricityPanelPrivate;

		Modules = MoveTemp(InModules);
		Rects.Reset();

		int32 MinX = 0;
		int32 MinY = 0;
		int32 SpanX = 1;
		int32 SpanY = 1;
		if (Modules.Num() > 0)
		{
			MinX = Modules[0].GridPos.X;
			MinY = Modules[0].GridPos.Y;
			int32 MaxX = MinX + FMath::Max(1, Modules[0].CellSize.X);
			int32 MaxY = MinY + FMath::Max(1, Modules[0].CellSize.Y);
			for (const FShipPowerModuleView& Module : Modules)
			{
				const int32 CellsX = FMath::Max(1, Module.CellSize.X);
				const int32 CellsY = FMath::Max(1, Module.CellSize.Y);
				MinX = FMath::Min(MinX, Module.GridPos.X);
				MinY = FMath::Min(MinY, Module.GridPos.Y);
				MaxX = FMath::Max(MaxX, Module.GridPos.X + CellsX);
				MaxY = FMath::Max(MaxY, Module.GridPos.Y + CellsY);
			}
			SpanX = FMath::Max(1, MaxX - MinX);
			SpanY = FMath::Max(1, MaxY - MinY);
		}

		for (const FShipPowerModuleView& Module : Modules)
		{
			const int32 CellsX = FMath::Max(1, Module.CellSize.X);
			const int32 CellsY = FMath::Max(1, Module.CellSize.Y);
			FModuleRect Rect;
			Rect.InstanceId = Module.InstanceId;
			Rect.Size = FVector2D(static_cast<float>(CellsX) * Cell - Gap, static_cast<float>(CellsY) * Cell - Gap);
			Rect.Position = FVector2D(
				Pad + static_cast<float>(Module.GridPos.X - MinX) * Cell,
				Pad + static_cast<float>(Module.GridPos.Y - MinY) * Cell);
			Rects.Add(Rect);
		}

		Desired = FVector2D(
			Pad * 2.0f + static_cast<float>(SpanX) * Cell,
			Pad * 2.0f + static_cast<float>(SpanY) * Cell);
		if (!HoveredId.IsNone() && !Modules.ContainsByPredicate([this](const FShipPowerModuleView& Module)
			{
				return Module.InstanceId == HoveredId;
			}))
		{
			HoveredId = NAME_None;
			HoverChanged.ExecuteIfBound(HoveredId);
		}
		Invalidate(EInvalidateWidget::Paint | EInvalidateWidget::Layout);
	}

	FName GetHoveredId() const { return HoveredId; }
	FOnModule& OnHoverChanged() { return HoverChanged; }
	FOnModule& OnModuleClicked() { return ModuleClicked; }

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return FVector2D(FMath::Max(Desired.X, 180.0f), FMath::Max(Desired.Y, 96.0f));
	}

	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
		FName Next = NAME_None;
		for (const ElectricityPanelPrivate::FModuleRect& Rect : Rects)
		{
			if (ElectricityPanelPrivate::HitRect(Rect, Local))
			{
				Next = Rect.InstanceId;
				break;
			}
		}
		if (Next != HoveredId)
		{
			HoveredId = Next;
			HoverChanged.ExecuteIfBound(HoveredId);
			Invalidate(EInvalidateWidget::Paint);
		}
		return FReply::Handled();
	}

	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override
	{
		SLeafWidget::OnMouseLeave(MouseEvent);
		if (!HoveredId.IsNone())
		{
			HoveredId = NAME_None;
			HoverChanged.ExecuteIfBound(HoveredId);
			Invalidate(EInvalidateWidget::Paint);
		}
	}

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
		{
			return FReply::Unhandled();
		}

		const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
		for (int32 Index = 0; Index < Rects.Num() && Index < Modules.Num(); ++Index)
		{
			if (!Modules[Index].bCanToggle || !ElectricityPanelPrivate::HitRect(Rects[Index], Local))
			{
				continue;
			}
			ModuleClicked.ExecuteIfBound(Rects[Index].InstanceId);
			return FReply::Handled();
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

		using namespace ElectricityPanelPrivate;
		static const FSlateRoundedBoxBrush BlockBrush(FLinearColor::White, 4.0f);
		const FSlateFontInfo NameFont = FCoreStyle::GetDefaultFontStyle("Regular", 10);
		const FSlateFontInfo NumberFont = FCoreStyle::GetDefaultFontStyle("Bold", 16);
		const FSlateFontInfo TagFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);

		for (int32 Index = 0; Index < Modules.Num() && Index < Rects.Num(); ++Index)
		{
			const FShipPowerModuleView& Module = Modules[Index];
			const FModuleRect& Rect = Rects[Index];
			FLinearColor Fill;
			FLinearColor Edge;
			BlockColors(Module, Fill, Edge);
			if (Module.InstanceId == HoveredId)
			{
				Edge = FLinearColor::White;
			}

			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2f(Rect.Size), FSlateLayoutTransform(FVector2f(Rect.Position))),
				&BlockBrush,
				ESlateDrawEffect::None,
				Fill);
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				LayerId + 1,
				AllottedGeometry.ToPaintGeometry(FVector2f(Rect.Size.X, 3.0f), FSlateLayoutTransform(FVector2f(Rect.Position))),
				&BlockBrush,
				ESlateDrawEffect::None,
				Edge);

			const FString Title = ModuleTitle(Module).ToString();
			FSlateDrawElement::MakeText(
				OutDrawElements,
				LayerId + 2,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(Rect.Size.X - 10.0f, 14.0f),
					FSlateLayoutTransform(FVector2f(Rect.Position + FVector2D(6.0, 8.0)))),
				Title,
				NameFont,
				ESlateDrawEffect::None,
				FLinearColor::White);
			FSlateDrawElement::MakeText(
				OutDrawElements,
				LayerId + 2,
				AllottedGeometry.ToPaintGeometry(
					FVector2f(Rect.Size.X - 10.0f, 20.0f),
					FSlateLayoutTransform(FVector2f(Rect.Position + FVector2D(6.0, 26.0)))),
				Whole(Module.Consumption).ToString(),
				NumberFont,
				ESlateDrawEffect::None,
				Edge);

			TArray<FText> Labels;
			CollectProblems(Module, Labels);
			if (Labels.Num() > 0)
			{
				FSlateDrawElement::MakeText(
					OutDrawElements,
					LayerId + 2,
					AllottedGeometry.ToPaintGeometry(
						FVector2f(Rect.Size.X - 10.0f, 14.0f),
						FSlateLayoutTransform(FVector2f(Rect.Position + FVector2D(6.0, 48.0)))),
					Labels[0].ToString(),
					TagFont,
					ESlateDrawEffect::None,
					Edge);
			}
		}
		return LayerId + 3;
	}

private:
	TArray<FShipPowerModuleView> Modules;
	TArray<ElectricityPanelPrivate::FModuleRect> Rects;
	FVector2D Desired = FVector2D(180.0, 96.0);
	FName HoveredId = NAME_None;
	FOnModule HoverChanged;
	FOnModule ModuleClicked;
};

class SElectricityPanelRoot : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SElectricityPanelRoot) {}
	SLATE_END_ARGS()

	DECLARE_DELEGATE_OneParam(FOnModuleClicked, FName);
	DECLARE_DELEGATE_RetVal_TwoParams(bool, FOnPreviewPool, FName, float&);

	void Construct(const FArguments&)
	{
		using namespace ElectricityPanelPrivate;

		PrevStyle = MakeTabStyle();
		NextStyle = MakeTabStyle();
		FSlateFontInfo KickerFont = FCoreStyle::GetDefaultFontStyle("Bold", 10);
		KickerFont.LetterSpacing = 120;
		FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 20);
		TitleFont.LetterSpacing = 60;

		ChildSlot
		[
			SNew(SBox)
			.WidthOverride(920.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.012f, 0.022f, 0.030f, 0.96f))
				.Padding(FMargin(22.0f, 18.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("SpaceshipCrew", "Power_Kicker", "ЭНЕРГОСЕТЬ"))
						.Font(KickerFont)
						.ColorAndOpacity(Muted())
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 2.0f, 0.0f, 10.0f)
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("SpaceshipCrew", "Power_Title", "ЭЛЕКТРИЧЕСТВО"))
						.Font(TitleFont)
						.ColorAndOpacity(Cyan())
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 0.0f, 0.0f, 6.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						.Padding(0.0f, 0.0f, 8.0f, 0.0f)
						[
							MakeReadout(
								NSLOCTEXT("SpaceshipCrew", "Power_Output", "ВЫХОД"),
								OutputValue)
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						[
							MakeReadout(
								NSLOCTEXT("SpaceshipCrew", "Power_Pool", "ПУЛ КАПИТАНА"),
								PoolValue)
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 0.0f, 0.0f, 4.0f)
					[
						SAssignNew(PreviewText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
						.ColorAndOpacity(Cyan())
						.Text(FText::GetEmpty())
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 0.0f, 0.0f, 12.0f)
					[
						SAssignNew(StatusText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
						.ColorAndOpacity(Muted())
						.Text(NSLOCTEXT("SpaceshipCrew", "Power_NoSignal", "Нет сигнала"))
					]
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
							.OnClicked(this, &SElectricityPanelRoot::ShiftDeck, -1)
							[
								SNew(STextBlock)
								.Text(NSLOCTEXT("SpaceshipCrew", "Power_DeckPrev", "<"))
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
								.ColorAndOpacity(Cyan())
							]
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						[
							SAssignNew(DeckLabel, STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
							.ColorAndOpacity(Cyan())
							.Text(NSLOCTEXT("SpaceshipCrew", "Power_DeckOne", "ПАЛУБА 1"))
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(8.0f, 0.0f, 0.0f, 0.0f)
						[
							SAssignNew(NextButton, SButton)
							.ButtonStyle(&NextStyle)
							.Visibility(EVisibility::Collapsed)
							.OnClicked(this, &SElectricityPanelRoot::ShiftDeck, 1)
							[
								SNew(STextBlock)
								.Text(NSLOCTEXT("SpaceshipCrew", "Power_DeckNext", ">"))
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
								.ColorAndOpacity(Cyan())
							]
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(0.0f, 0.0f, 16.0f, 0.0f)
						[
							SAssignNew(Canvas, SElectricityPlanCanvas)
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						.VAlign(VAlign_Top)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 0.0f, 0.0f, 6.0f)
							[
								SNew(STextBlock)
								.Text(NSLOCTEXT("SpaceshipCrew", "Power_ProblemTitle", "ПРОБЛЕМЫ"))
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
								.ColorAndOpacity(Muted())
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SAssignNew(ProblemText, STextBlock)
								.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
								.ColorAndOpacity(FLinearColor::White)
								.AutoWrapText(true)
								.Text(NSLOCTEXT("SpaceshipCrew", "Power_NoProblems", "Неисправностей нет"))
							]
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 12.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
						.ColorAndOpacity(Muted())
						.AutoWrapText(true)
						.Text(NSLOCTEXT(
							"SpaceshipCrew",
							"Power_Hint",
							"Клик снимает модуль с питания, повторный включает. Мостик и реактор не отключаются. Режим реактора с этого пульта не переключается."))
					]
				]
			]
		];

		Canvas->OnHoverChanged().BindSP(this, &SElectricityPanelRoot::HandleHover);
		Canvas->OnModuleClicked().BindSP(this, &SElectricityPanelRoot::HandleClick);
	}

	void SetPreferredDeck(const int32 DeckZ)
	{
		PreferredDeckZ = DeckZ;
		bHasPreferredDeck = true;
	}

	void SetModules(TArray<FShipPowerModuleView> InModules, const bool bHasData)
	{
		Modules = MoveTemp(InModules);
		bBound = bHasData;
		ElectricityPanelPrivate::CollectDecks(Modules, Decks);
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
		UpdateProblems();
		UpdatePreview();
	}

	void SetReadout(
		const float Output,
		const float Pool,
		const FPowerGridSimulation::EMode Mode,
		const float Breakdown,
		const float Heat,
		const bool bHasData)
	{
		using namespace ElectricityPanelPrivate;
		if (OutputValue.IsValid())
		{
			OutputValue->SetText(bHasData ? Whole(Output) : NSLOCTEXT("SpaceshipCrew", "Power_Dash", "—"));
		}
		if (PoolValue.IsValid())
		{
			PoolValue->SetText(bHasData ? Whole(Pool) : NSLOCTEXT("SpaceshipCrew", "Power_Dash", "—"));
		}
		CurrentPool = Pool;
		bReadout = bHasData;
		if (StatusText.IsValid())
		{
			if (!bHasData)
			{
				StatusText->SetText(NSLOCTEXT("SpaceshipCrew", "Power_NoSignal", "Нет сигнала"));
			}
			else
			{
				StatusText->SetText(FText::Format(
					NSLOCTEXT("SpaceshipCrew", "Power_StatusLine", "{0} · поломка {1}% · тепло {2}"),
					ModeLabel(Mode),
					Whole(Breakdown),
					Whole(Heat)));
			}
		}
		UpdatePreview();
	}

	FOnModuleClicked& OnModuleClicked() { return ModuleClicked; }
	FOnPreviewPool& OnPreviewPool() { return PreviewPool; }

private:
	TSharedRef<SWidget> MakeReadout(const FText& Label, TSharedPtr<STextBlock>& OutValue)
	{
		using namespace ElectricityPanelPrivate;
		FSlateFontInfo LabelFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);
		LabelFont.LetterSpacing = 60;
		return SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.035f, 0.055f, 0.070f, 1.0f))
			.Padding(FMargin(10.0f, 8.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(Label)
					.Font(LabelFont)
					.ColorAndOpacity(Muted())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SAssignNew(OutValue, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 28))
					.ColorAndOpacity(FLinearColor::White)
					.Text(NSLOCTEXT("SpaceshipCrew", "Power_Dash", "—"))
				]
			];
	}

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
		TArray<FShipPowerModuleView> Slice;
		for (const FShipPowerModuleView& Module : Modules)
		{
			if (ElectricityPanelPrivate::OccupiesDeck(Module, SelectedDeckZ))
			{
				Slice.Add(Module);
			}
		}
		if (Canvas.IsValid())
		{
			Canvas->SetSlice(MoveTemp(Slice));
		}
	}

	void UpdateDeckChrome()
	{
		using namespace ElectricityPanelPrivate;
		if (Decks.Num() == 0)
		{
			if (DeckLabel.IsValid())
			{
				DeckLabel->SetText(NSLOCTEXT("SpaceshipCrew", "Power_NoDeck", "НЕТ ПАЛУБ"));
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
		if (DeckLabel.IsValid())
		{
			DeckLabel->SetText(FText::Format(
				NSLOCTEXT("SpaceshipCrew", "Power_DeckLabel", "ПАЛУБА {0}"),
				FText::AsNumber(Index == INDEX_NONE ? 1 : Index + 1)));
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

	void UpdateProblems()
	{
		if (!ProblemText.IsValid())
		{
			return;
		}

		using namespace ElectricityPanelPrivate;
		FString Lines;
		for (const FShipPowerModuleView& Module : Modules)
		{
			TArray<FText> Labels;
			CollectProblems(Module, Labels);
			if (Labels.Num() == 0)
			{
				continue;
			}
			if (!Lines.IsEmpty())
			{
				Lines += TEXT("\n");
			}
			Lines += FString::Printf(
				TEXT("%s — %s"),
				*ModuleTitle(Module).ToString(),
				*JoinLabels(Labels).ToString());
		}

		if (Lines.IsEmpty())
		{
			ProblemText->SetText(bBound
				? NSLOCTEXT("SpaceshipCrew", "Power_NoProblems", "Неисправностей нет")
				: NSLOCTEXT("SpaceshipCrew", "Power_Dash", "—"));
			ProblemText->SetColorAndOpacity(Muted());
			return;
		}

		ProblemText->SetText(FText::FromString(Lines));
		ProblemText->SetColorAndOpacity(FLinearColor::White);
	}

	void HandleHover(const FName ModuleInstanceId)
	{
		HoveredId = ModuleInstanceId;
		UpdatePreview();
	}

	void HandleClick(const FName ModuleInstanceId)
	{
		ModuleClicked.ExecuteIfBound(ModuleInstanceId);
	}

	void UpdatePreview()
	{
		if (!PreviewText.IsValid())
		{
			return;
		}

		using namespace ElectricityPanelPrivate;
		const FShipPowerModuleView* Module = Modules.FindByPredicate([this](const FShipPowerModuleView& Each)
		{
			return Each.InstanceId == HoveredId;
		});
		float NextPool = 0.0f;
		if (!bReadout || !Module || !Module->bCanToggle || !PreviewPool.IsBound()
			|| !PreviewPool.Execute(Module->InstanceId, NextPool))
		{
			PreviewText->SetText(FText::GetEmpty());
			return;
		}

		const FText Verb = Module->bPowered
			? NSLOCTEXT("SpaceshipCrew", "Power_IfOff", "если отключить")
			: NSLOCTEXT("SpaceshipCrew", "Power_IfOn", "если включить");
		PreviewText->SetText(FText::Format(
			NSLOCTEXT("SpaceshipCrew", "Power_Preview", "Сейчас {0}, {1} {2} — {3}"),
			FFormatOrderedArguments{
				Whole(CurrentPool),
				Verb,
				ModuleTitle(*Module),
				Whole(NextPool)}));
	}

	TArray<FShipPowerModuleView> Modules;
	TArray<int32> Decks;
	int32 SelectedDeckZ = 0;
	int32 PreferredDeckZ = 0;
	bool bHasPreferredDeck = false;
	bool bUserChoseDeck = false;
	bool bBound = false;
	bool bReadout = false;
	float CurrentPool = 0.0f;
	FName HoveredId = NAME_None;
	FButtonStyle PrevStyle;
	FButtonStyle NextStyle;
	TSharedPtr<SButton> PrevButton;
	TSharedPtr<SButton> NextButton;
	TSharedPtr<STextBlock> DeckLabel;
	TSharedPtr<STextBlock> OutputValue;
	TSharedPtr<STextBlock> PoolValue;
	TSharedPtr<STextBlock> PreviewText;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<STextBlock> ProblemText;
	TSharedPtr<SElectricityPlanCanvas> Canvas;
	FOnModuleClicked ModuleClicked;
	FOnPreviewPool PreviewPool;
};

class SElectricityPanelFace : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SElectricityPanelFace) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
		using namespace ElectricityPanelPrivate;
		FSlateFontInfo KickerFont = FCoreStyle::GetDefaultFontStyle("Bold", 14);
		KickerFont.LetterSpacing = 100;
		FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 28);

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
					.Text(NSLOCTEXT("SpaceshipCrew", "Power_Kicker", "ЭНЕРГОСЕТЬ"))
					.Font(KickerFont)
					.ColorAndOpacity(Muted())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 2.0f, 0.0f, 12.0f)
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("SpaceshipCrew", "Power_Title", "ЭЛЕКТРИЧЕСТВО"))
					.Font(TitleFont)
					.ColorAndOpacity(Cyan())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					MakeCard(NSLOCTEXT("SpaceshipCrew", "Power_Output", "ВЫХОД"), OutputValue)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					MakeCard(NSLOCTEXT("SpaceshipCrew", "Power_Pool", "ПУЛ КАПИТАНА"), PoolValue)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SAssignNew(StatusText, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
					.ColorAndOpacity(Muted())
					.AutoWrapText(true)
					.Text(NSLOCTEXT("SpaceshipCrew", "Power_NoSignal", "Нет сигнала"))
				]
			]
		];
	}

	void SetReadout(
		const float Output,
		const float Pool,
		const FPowerGridSimulation::EMode Mode,
		const float Breakdown,
		const float Heat,
		const bool bHasData)
	{
		using namespace ElectricityPanelPrivate;
		if (OutputValue.IsValid())
		{
			OutputValue->SetText(bHasData ? Whole(Output) : NSLOCTEXT("SpaceshipCrew", "Power_Dash", "—"));
		}
		if (PoolValue.IsValid())
		{
			PoolValue->SetText(bHasData ? Whole(Pool) : NSLOCTEXT("SpaceshipCrew", "Power_Dash", "—"));
		}
		if (StatusText.IsValid())
		{
			StatusText->SetText(bHasData
				? FText::Format(
					NSLOCTEXT("SpaceshipCrew", "Power_StatusLine", "{0} · поломка {1}% · тепло {2}"),
					ModeLabel(Mode),
					Whole(Breakdown),
					Whole(Heat))
				: NSLOCTEXT("SpaceshipCrew", "Power_NoSignal", "Нет сигнала"));
		}
	}

private:
	TSharedRef<SWidget> MakeCard(const FText& Label, TSharedPtr<STextBlock>& OutValue)
	{
		using namespace ElectricityPanelPrivate;
		return SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.035f, 0.055f, 0.070f, 1.0f))
			.Padding(FMargin(10.0f, 8.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(Label)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
					.ColorAndOpacity(Muted())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SAssignNew(OutValue, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 36))
					.ColorAndOpacity(FLinearColor::White)
					.Text(NSLOCTEXT("SpaceshipCrew", "Power_Dash", "—"))
				]
			];
	}

	TSharedPtr<STextBlock> OutputValue;
	TSharedPtr<STextBlock> PoolValue;
	TSharedPtr<STextBlock> StatusText;
};

UElectricityPanelWidget::UElectricityPanelWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bHasScriptImplementedTick = true;
}

void UElectricityPanelWidget::SetPanelActor(AActor* InPanelActor)
{
	PanelActor = InPanelActor;
	RefreshFromShip();
}

TSharedRef<SWidget> UElectricityPanelWidget::RebuildWidget()
{
	Root.Reset();
	TSharedRef<SElectricityPanelRoot> Panel = SAssignNew(Root, SElectricityPanelRoot);
	Panel->OnModuleClicked().BindUObject(this, &UElectricityPanelWidget::HandleToggle);
	Panel->OnPreviewPool().BindLambda([this](const FName ModuleInstanceId, float& OutPool)
	{
		const UWorld* World = GetWorld();
		const UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
		return Power && Power->PreviewTogglePool(ModuleInstanceId, OutPool);
	});

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			Panel
		];
}

void UElectricityPanelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetAnchorsInViewport(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
	SetAlignmentInViewport(FVector2D::ZeroVector);
}

void UElectricityPanelWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshFromShip();
}

void UElectricityPanelWidget::RefreshFromShip()
{
	if (!Root.IsValid())
	{
		return;
	}

	const UWorld* World = GetWorld();
	const AActor* Panel = PanelActor.Get();
	const UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound())
	{
		Root->SetReadout(0.0f, 0.0f, FPowerGridSimulation::EMode::Nominal, 0.0f, 0.0f, false);
		Root->SetModules({}, false);
		return;
	}

	if (const UShipOxygenSubsystem* Oxygen = World->GetSubsystem<UShipOxygenSubsystem>())
	{
		int32 DeckZ = 0;
		if (Panel && Oxygen->GetDeckZAtLocation(Panel->GetActorLocation(), DeckZ))
		{
			Root->SetPreferredDeck(DeckZ);
		}
	}

	TArray<FShipPowerModuleView> Modules;
	Power->GetModules(Modules);
	Root->SetReadout(
		Power->GetReactorOutput(),
		Power->GetCombatPool(),
		Power->GetMode(),
		Power->GetBreakdownPercent(),
		Power->GetHeat(),
		true);
	Root->SetModules(MoveTemp(Modules), true);
}

void UElectricityPanelWidget::HandleToggle(const FName ModuleInstanceId)
{
	if (UWorld* World = GetWorld())
	{
		if (UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>())
		{
			Power->TryToggleModulePower(ModuleInstanceId);
		}
	}
	RefreshFromShip();
}

UElectricityPanelScreenWidget::UElectricityPanelScreenWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UElectricityPanelScreenWidget::SetPanelActor(AActor* InPanelActor)
{
	PanelActor = InPanelActor;
}

TSharedRef<SWidget> UElectricityPanelScreenWidget::RebuildWidget()
{
	Face.Reset();
	return SAssignNew(Face, SElectricityPanelFace);
}

void UElectricityPanelScreenWidget::RefreshFromShip()
{
	if (!Face.IsValid())
	{
		return;
	}

	const UWorld* World = GetWorld();
	const UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound())
	{
		Face->SetReadout(0.0f, 0.0f, FPowerGridSimulation::EMode::Nominal, 0.0f, 0.0f, false);
		return;
	}

	Face->SetReadout(
		Power->GetReactorOutput(),
		Power->GetCombatPool(),
		Power->GetMode(),
		Power->GetBreakdownPercent(),
		Power->GetHeat(),
		true);
}
