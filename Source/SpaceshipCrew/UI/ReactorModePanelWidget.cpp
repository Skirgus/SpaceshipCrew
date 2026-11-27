#include "ReactorModePanelWidget.h"

#include "ShipModule/PowerGridSimulation.h"
#include "ShipModule/ShipPowerSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace ReactorModePanelPrivate
{
	using EMode = FPowerGridSimulation::EMode;

	static FLinearColor Cyan()
	{
		return FLinearColor(0.55f, 0.90f, 0.95f, 1.0f);
	}

	static FLinearColor Amber()
	{
		return FLinearColor(0.95f, 0.72f, 0.32f, 1.0f);
	}

	static FLinearColor Muted()
	{
		return FLinearColor(0.55f, 0.64f, 0.68f, 1.0f);
	}

	static FText Whole(const float Value)
	{
		return FText::AsNumber(FMath::RoundToInt(Value));
	}

	static FText Signed(const float Value)
	{
		const int32 Rounded = FMath::RoundToInt(Value);
		if (Rounded > 0)
		{
			return FText::Format(
				NSLOCTEXT("SpaceshipCrew", "ReactorPanel_Plus", "+{0}"),
				FText::AsNumber(Rounded));
		}
		return FText::AsNumber(Rounded);
	}

	static FText ModeLabel(const EMode Mode)
	{
		switch (Mode)
		{
		case EMode::Idle:
			return NSLOCTEXT("SpaceshipCrew", "ReactorMode_Idle", "Холостой");
		case EMode::Boost:
			return NSLOCTEXT("SpaceshipCrew", "ReactorMode_Boost", "Форсаж");
		case EMode::Overload:
			return NSLOCTEXT("SpaceshipCrew", "ReactorMode_Overload", "Перегрузка");
		case EMode::Shutdown:
			return NSLOCTEXT("SpaceshipCrew", "ReactorMode_Shutdown", "Останов");
		case EMode::Nominal:
		default:
			return NSLOCTEXT("SpaceshipCrew", "ReactorMode_Nominal", "Номинал");
		}
	}

	static FButtonStyle MakeButtonStyle(const FLinearColor& Normal, const FLinearColor& Hovered, const FLinearColor& Pressed)
	{
		FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
		// The stock hovered and pressed brushes are different 9-slices, and the
		// pressed padding sits one pixel lower. Either one shifts the label
		// when the pointer crosses from button to button.
		const FSlateBrush Face = Style.Normal;
		Style.Normal = Face;
		Style.Hovered = Face;
		Style.Pressed = Face;
		Style.Disabled = Face;
		Style.Normal.TintColor = FSlateColor(Normal);
		Style.Hovered.TintColor = FSlateColor(Hovered);
		Style.Pressed.TintColor = FSlateColor(Pressed);
		Style.Disabled.TintColor = FSlateColor(Normal);
		const FMargin Pad(12.0f, 8.0f);
		Style.NormalPadding = Pad;
		Style.PressedPadding = Pad;
		return Style;
	}
}

class SReactorModeFace : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SReactorModeFace) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
		using namespace ReactorModePanelPrivate;
		FSlateFontInfo KickerFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);
		KickerFont.LetterSpacing = 80;
		FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 18);

		ChildSlot
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.012f, 0.022f, 0.030f, 1.0f))
			.Padding(FMargin(10.0f, 8.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("SpaceshipCrew", "ReactorFace_Title", "РЕАКТОР"))
						.Font(TitleFont)
						.ColorAndOpacity(Cyan())
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SAssignNew(ModeText, STextBlock)
						.Font(KickerFont)
						.ColorAndOpacity(Muted())
						.Text(NSLOCTEXT("SpaceshipCrew", "ReactorFace_NoSignal", "Нет сигнала"))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 4.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						MakeCard(NSLOCTEXT("SpaceshipCrew", "ReactorFace_Output", "ВЫХОД"), OutputValue)
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						MakeCard(NSLOCTEXT("SpaceshipCrew", "ReactorFace_Pool", "ПУЛ"), PoolValue)
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						MakeCard(NSLOCTEXT("SpaceshipCrew", "ReactorFace_Breakdown", "ПОЛОМКА"), BreakdownValue)
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						MakeCard(NSLOCTEXT("SpaceshipCrew", "ReactorFace_Heat", "ТЕПЛО"), HeatValue)
					]
				]
			]
		];
	}

	void SetReadout(
		const float Output,
		const float Pool,
		const float Breakdown,
		const float Heat,
		const FPowerGridSimulation::EMode Mode,
		const bool bHasData)
	{
		using namespace ReactorModePanelPrivate;
		const FText Dash = NSLOCTEXT("SpaceshipCrew", "ReactorFace_Dash", "—");
		if (OutputValue.IsValid())
		{
			OutputValue->SetText(bHasData ? Whole(Output) : Dash);
		}
		if (PoolValue.IsValid())
		{
			PoolValue->SetText(bHasData ? Whole(Pool) : Dash);
		}
		if (BreakdownValue.IsValid())
		{
			BreakdownValue->SetText(bHasData
				? FText::Format(NSLOCTEXT("SpaceshipCrew", "ReactorFace_Percent", "{0}%"), Whole(Breakdown))
				: Dash);
		}
		if (HeatValue.IsValid())
		{
			HeatValue->SetText(bHasData ? Whole(Heat) : Dash);
		}
		if (ModeText.IsValid())
		{
			ModeText->SetText(bHasData ? ModeLabel(Mode) : NSLOCTEXT("SpaceshipCrew", "ReactorFace_NoSignal", "Нет сигнала"));
			ModeText->SetColorAndOpacity(Mode == FPowerGridSimulation::EMode::Overload || Mode == FPowerGridSimulation::EMode::Shutdown
				? Amber()
				: Muted());
		}
	}

private:
	TSharedRef<SWidget> MakeCard(const FText& Label, TSharedPtr<STextBlock>& OutValue)
	{
		using namespace ReactorModePanelPrivate;
		return SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.035f, 0.055f, 0.070f, 1.0f))
			.Padding(FMargin(8.0f, 4.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(Label)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(Muted())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SAssignNew(OutValue, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
					.ColorAndOpacity(FLinearColor::White)
					.Text(NSLOCTEXT("SpaceshipCrew", "ReactorFace_Dash", "—"))
				]
			];
	}

	TSharedPtr<STextBlock> OutputValue;
	TSharedPtr<STextBlock> PoolValue;
	TSharedPtr<STextBlock> BreakdownValue;
	TSharedPtr<STextBlock> HeatValue;
	TSharedPtr<STextBlock> ModeText;
};

class SReactorModeConsole : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SReactorModeConsole) {}
	SLATE_END_ARGS()

	DECLARE_DELEGATE_OneParam(FOnModeChosen, FPowerGridSimulation::EMode);
	DECLARE_DELEGATE_RetVal_TwoParams(bool, FOnPreviewMode, FPowerGridSimulation::EMode, FPowerGridSimulation::FModePreview&);

	void Construct(const FArguments&)
	{
		using namespace ReactorModePanelPrivate;
		using EMode = FPowerGridSimulation::EMode;

		const FLinearColor Base(0.05f, 0.07f, 0.09f, 1.0f);
		RestStyle = MakeButtonStyle(Base, Base + FLinearColor(0.06f, 0.10f, 0.10f, 0.0f), FLinearColor(0.16f, 0.42f, 0.46f, 1.0f));
		SelectedStyle = MakeButtonStyle(
			FLinearColor(0.12f, 0.38f, 0.42f, 1.0f),
			FLinearColor(0.16f, 0.46f, 0.50f, 1.0f),
			FLinearColor(0.20f, 0.52f, 0.56f, 1.0f));

		FSlateFontInfo KickerFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);
		KickerFont.LetterSpacing = 120;
		FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 28);

		ChildSlot
		[
			SNew(SBox)
			.WidthOverride(560.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.012f, 0.022f, 0.030f, 0.94f))
				.Padding(FMargin(22.0f, 18.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Kicker", "РЕЖИМ"))
						.Font(KickerFont)
						.ColorAndOpacity(Muted())
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 2.0f, 0.0f, 14.0f)
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Title", "РЕАКТОР"))
						.Font(TitleFont)
						.ColorAndOpacity(Cyan())
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							MakeCard(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Output", "ВЫХОД"), OutputValue)
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(6.0f, 0.0f, 0.0f, 0.0f)
						[
							MakeCard(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Pool", "ПУЛ"), PoolValue)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 14.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							MakeCard(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Breakdown", "ПОЛОМКА"), BreakdownValue)
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(6.0f, 0.0f, 0.0f, 0.0f)
						[
							MakeCard(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Heat", "ТЕПЛО"), HeatValue)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
					[
						SAssignNew(NowText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
						.ColorAndOpacity(Muted())
						.Text(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_NoSignal", "Нет сигнала"))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 6.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							MakeModeButton(EMode::Idle, IdleButton)
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(3.0f, 0.0f)
						[
							MakeModeButton(EMode::Nominal, NominalButton)
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(6.0f, 0.0f, 0.0f, 0.0f)
						[
							MakeModeButton(EMode::Boost, BoostButton)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 12.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							MakeModeButton(EMode::Overload, OverloadButton)
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(6.0f, 0.0f, 0.0f, 0.0f)
						[
							MakeModeButton(EMode::Shutdown, ShutdownButton)
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						// Two lines, reserved. The hint wraps and the hover
						// preview does not; a growing line recenters the whole
						// console and the buttons jump under the cursor.
						SNew(SBox)
						.HeightOverride(48.0f)
						.VAlign(VAlign_Top)
						[
							SAssignNew(PreviewText, STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
							.ColorAndOpacity(Cyan())
							.AutoWrapText(true)
							.Text(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Hint", "Наведите режим: сколько прибавится к пулу и как пойдёт тепло"))
						]
					]
				]
			]
		];

		PaintButtons();
	}

	FOnModeChosen& OnModeChosen() { return ModeChosen; }
	FOnPreviewMode& OnPreviewMode() { return PreviewMode; }

	void SetReadout(
		const float Output,
		const float Pool,
		const float Breakdown,
		const float Heat,
		const FPowerGridSimulation::EMode Mode,
		const bool bHasData,
		const bool bInScrammed)
	{
		using namespace ReactorModePanelPrivate;
		bBound = bHasData;
		bScrammed = bHasData && bInScrammed;
		CurrentMode = Mode;
		const FText Dash = NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Dash", "—");
		if (OutputValue.IsValid())
		{
			OutputValue->SetText(bHasData ? Whole(Output) : Dash);
		}
		if (PoolValue.IsValid())
		{
			PoolValue->SetText(bHasData ? Whole(Pool) : Dash);
		}
		if (BreakdownValue.IsValid())
		{
			BreakdownValue->SetText(bHasData
				? FText::Format(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Percent", "{0}%"), Whole(Breakdown))
				: Dash);
		}
		if (HeatValue.IsValid())
		{
			HeatValue->SetText(bHasData ? Whole(Heat) : Dash);
		}
		if (NowText.IsValid())
		{
			NowText->SetText(bHasData
				? FText::Format(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Now", "Сейчас: {0}"), ModeLabel(Mode))
				: NSLOCTEXT("SpaceshipCrew", "ReactorConsole_NoSignal", "Нет сигнала"));
		}
		PaintButtons();
		RefreshPreview();
	}

private:
	TSharedRef<SWidget> MakeCard(const FText& Label, TSharedPtr<STextBlock>& OutValue)
	{
		using namespace ReactorModePanelPrivate;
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
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
					.ColorAndOpacity(Muted())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SAssignNew(OutValue, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 28))
					.ColorAndOpacity(FLinearColor::White)
					.Text(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Dash", "—"))
				]
			];
	}

	TSharedRef<SWidget> MakeModeButton(const FPowerGridSimulation::EMode Mode, TSharedPtr<SButton>& OutButton)
	{
		using namespace ReactorModePanelPrivate;
		return SAssignNew(OutButton, SButton)
			.ButtonStyle(&RestStyle)
			.HAlign(HAlign_Center)
			.OnClicked(this, &SReactorModeConsole::Choose, Mode)
			.OnHovered(this, &SReactorModeConsole::Hover, Mode)
			.OnUnhovered(this, &SReactorModeConsole::Unhover, Mode)
			[
				SNew(STextBlock)
				.Text(ModeLabel(Mode))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
				.ColorAndOpacity(FLinearColor::White)
				.Justification(ETextJustify::Center)
			];
	}

	void PaintButtons()
	{
		using EMode = FPowerGridSimulation::EMode;
		ApplyButton(IdleButton, EMode::Idle);
		ApplyButton(NominalButton, EMode::Nominal);
		ApplyButton(BoostButton, EMode::Boost);
		ApplyButton(OverloadButton, EMode::Overload);
		ApplyButton(ShutdownButton, EMode::Shutdown);
	}

	void ApplyButton(const TSharedPtr<SButton>& Button, const FPowerGridSimulation::EMode Mode)
	{
		if (!Button.IsValid())
		{
			return;
		}
		const bool bSelected = bBound && CurrentMode == Mode;
		const bool bLocked = bScrammed && Mode != FPowerGridSimulation::EMode::Shutdown;
		Button->SetEnabled(!bLocked);
		Button->SetButtonStyle(bSelected ? &SelectedStyle : &RestStyle);
	}

	void Hover(const FPowerGridSimulation::EMode Mode)
	{
		HoveredMode = Mode;
		bHovering = true;
		RefreshPreview();
	}

	void Unhover(const FPowerGridSimulation::EMode Mode)
	{
		if (bHovering && HoveredMode == Mode)
		{
			bHovering = false;
			RefreshPreview();
		}
	}

	void RefreshPreview()
	{
		using namespace ReactorModePanelPrivate;
		if (!PreviewText.IsValid())
		{
			return;
		}
		if (!bBound)
		{
			PreviewText->SetText(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_NoSignal", "Нет сигнала"));
			return;
		}
		if (bScrammed)
		{
			PreviewText->SetText(NSLOCTEXT(
				"SpaceshipCrew",
				"ReactorConsole_Scram",
				"Пожар остановил реактор. Пока поломка не ниже 30%, включить нельзя."));
			PreviewText->SetColorAndOpacity(Amber());
			return;
		}
		if (!bHovering)
		{
			PreviewText->SetText(NSLOCTEXT(
				"SpaceshipCrew",
				"ReactorConsole_Hint",
				"Наведите режим: сколько прибавится к пулу и как пойдёт тепло"));
			return;
		}

		FPowerGridSimulation::FModePreview Preview;
		if (!PreviewMode.IsBound() || !PreviewMode.Execute(HoveredMode, Preview))
		{
			PreviewText->SetText(NSLOCTEXT("SpaceshipCrew", "ReactorConsole_NoSignal", "Нет сигнала"));
			return;
		}

		PreviewText->SetText(FText::Format(
			NSLOCTEXT("SpaceshipCrew", "ReactorConsole_Preview", "{0}: к пулу {1} · тепло {2}/с"),
			ModeLabel(HoveredMode),
			Signed(Preview.PoolDelta),
			Signed(Preview.HeatPerSecond)));
		PreviewText->SetColorAndOpacity(Preview.HeatPerSecond > 0.5f ? Amber() : Cyan());
	}

	FReply Choose(const FPowerGridSimulation::EMode Mode)
	{
		ModeChosen.ExecuteIfBound(Mode);
		return FReply::Handled();
	}

	FButtonStyle RestStyle;
	FButtonStyle SelectedStyle;
	bool bBound = false;
	bool bScrammed = false;
	bool bHovering = false;
	FPowerGridSimulation::EMode CurrentMode = FPowerGridSimulation::EMode::Nominal;
	FPowerGridSimulation::EMode HoveredMode = FPowerGridSimulation::EMode::Nominal;
	TSharedPtr<STextBlock> OutputValue;
	TSharedPtr<STextBlock> PoolValue;
	TSharedPtr<STextBlock> BreakdownValue;
	TSharedPtr<STextBlock> HeatValue;
	TSharedPtr<STextBlock> NowText;
	TSharedPtr<STextBlock> PreviewText;
	TSharedPtr<SButton> IdleButton;
	TSharedPtr<SButton> NominalButton;
	TSharedPtr<SButton> BoostButton;
	TSharedPtr<SButton> OverloadButton;
	TSharedPtr<SButton> ShutdownButton;
	FOnModeChosen ModeChosen;
	FOnPreviewMode PreviewMode;
};

UReactorModePanelWidget::UReactorModePanelWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bHasScriptImplementedTick = true;
}

void UReactorModePanelWidget::SetPanelActor(AActor* InPanelActor)
{
	PanelActor = InPanelActor;
	RefreshFromShip();
}

TSharedRef<SWidget> UReactorModePanelWidget::RebuildWidget()
{
	Root.Reset();
	TSharedRef<SReactorModeConsole> Console = SAssignNew(Root, SReactorModeConsole);
	Console->OnModeChosen().BindLambda([this](const FPowerGridSimulation::EMode Mode)
	{
		if (UWorld* World = GetWorld())
		{
			if (UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>())
			{
				Power->SetMode(Mode);
			}
		}
		RefreshFromShip();
	});
	Console->OnPreviewMode().BindLambda([this](const FPowerGridSimulation::EMode Mode, FPowerGridSimulation::FModePreview& Out)
	{
		const UWorld* World = GetWorld();
		const UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
		return Power && Power->PreviewMode(Mode, Out);
	});

	return SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			Console
		];
}

void UReactorModePanelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetAnchorsInViewport(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
	SetAlignmentInViewport(FVector2D::ZeroVector);
}

void UReactorModePanelWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshFromShip();
}

void UReactorModePanelWidget::RefreshFromShip()
{
	if (!Root.IsValid())
	{
		return;
	}

	const UWorld* World = GetWorld();
	const UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound())
	{
		Root->SetReadout(0.0f, 0.0f, 0.0f, 0.0f, FPowerGridSimulation::EMode::Nominal, false, false);
		return;
	}

	Root->SetReadout(
		Power->GetReactorOutput(),
		Power->GetCombatPool(),
		Power->GetBreakdownPercent(),
		Power->GetHeat(),
		Power->GetMode(),
		true,
		Power->IsReactorScrammed());
}

UReactorModePanelScreenWidget::UReactorModePanelScreenWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UReactorModePanelScreenWidget::RebuildWidget()
{
	Face.Reset();
	return SAssignNew(Face, SReactorModeFace);
}

void UReactorModePanelScreenWidget::RefreshFromShip()
{
	if (!Face.IsValid())
	{
		return;
	}

	const UWorld* World = GetWorld();
	const UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound())
	{
		Face->SetReadout(0.0f, 0.0f, 0.0f, 0.0f, FPowerGridSimulation::EMode::Nominal, false);
		return;
	}

	Face->SetReadout(
		Power->GetReactorOutput(),
		Power->GetCombatPool(),
		Power->GetBreakdownPercent(),
		Power->GetHeat(),
		Power->GetMode(),
		true);
}
