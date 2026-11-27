#include "ScenarioRadioWidget.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor PanelColor(0.02f, 0.04f, 0.06f, 0.55f);
	const FLinearColor EdgeColor(0.55f, 0.75f, 0.80f, 0.40f);
	const FLinearColor ActionColor(0.96f, 0.78f, 0.28f);
	const FLinearColor BodyColor(0.93f, 0.95f, 0.96f);
	const FLinearColor MutedColor(0.62f, 0.72f, 0.78f);

	const FSlateBrush* SolidBrush()
	{
		return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	}
}

void UScenarioRadioWidget::SetRadio(
	const TArray<FScenarioRadioEntry>& InLines,
	const FText& InStatus,
	const FText& InProgress)
{
	Lines = InLines;
	Status = InStatus;
	Progress = InProgress;
	Refresh();
}

TSharedRef<SWidget> UScenarioRadioWidget::MakeSpeechRow(
	const FText& Speaker,
	const FText& Text,
	const FLinearColor& SpeakerColor) const
{
	const FSlateFontInfo SpeakerFont = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 11);
	const FSlateFontInfo BodyFont = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 14);
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0.0f, 2.0f, 16.0f, 0.0f)
		.VAlign(VAlign_Top)
		[
			SNew(SBox)
			.WidthOverride(96.0f)
			[
				SNew(STextBlock)
				.Font(SpeakerFont)
				.ColorAndOpacity(SpeakerColor)
				.Text(Speaker)
			]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Top)
		[
			SNew(STextBlock)
			.Font(BodyFont)
			.ColorAndOpacity(BodyColor)
			.AutoWrapText(true)
			.Text(Text)
		];
}

TSharedRef<SWidget> UScenarioRadioWidget::RebuildWidget()
{
	const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12);

	TSharedRef<SWidget> Panel = SNew(SBorder)
		.BorderImage(SolidBrush())
		.BorderBackgroundColor(EdgeColor)
		.Padding(1.0f)
		[
			SNew(SBorder)
			.BorderImage(SolidBrush())
			.BorderBackgroundColor(PanelColor)
			.Padding(FMargin(14.0f, 8.0f, 14.0f, 10.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 4.0f)
				.HAlign(HAlign_Right)
				[
					SAssignNew(ProgressText, STextBlock)
					.Font(SmallFont)
					.ColorAndOpacity(MutedColor)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SAssignNew(LineBox, SVerticalBox)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 8.0f, 0.0f, 0.0f)
				[
					SAssignNew(ActionBox, SBox)
				]
			]
		];

	TSharedRef<SWidget> Root = SNew(SBox)
		.Visibility(EVisibility::HitTestInvisible)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(24.0f, 0.0f, 24.0f, 118.0f))
		[
			SNew(SBox)
			.WidthOverride(640.0f)
			[
				Panel
			]
		];

	Refresh();
	return Root;
}

void UScenarioRadioWidget::Refresh()
{
	if (!LineBox.IsValid() || !ActionBox.IsValid())
	{
		return;
	}

	if (ProgressText.IsValid())
	{
		ProgressText->SetText(Progress);
	}

	LineBox->ClearChildren();
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		const FScenarioRadioEntry& Entry = Lines[Index];
		LineBox->AddSlot()
			.AutoHeight()
			.Padding(0.0f, Index == 0 ? 0.0f : 6.0f, 0.0f, 0.0f)
			[
				MakeSpeechRow(Entry.Speaker, Entry.Text, Entry.SpeakerColor)
			];
	}

	const bool bHasAction = !Status.IsEmpty();
	ActionBox->SetVisibility(bHasAction ? EVisibility::Visible : EVisibility::Collapsed);
	if (!bHasAction)
	{
		ActionBox->SetContent(SNullWidget::NullWidget);
		return;
	}

	ActionBox->SetContent(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 6.0f)
		[
			SNew(SBox)
			.HeightOverride(1.0f)
			[
				SNew(SBorder)
				.BorderImage(SolidBrush())
				.BorderBackgroundColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.16f))
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			MakeSpeechRow(
				NSLOCTEXT("SpaceshipCrew", "ScenarioYourTurn", "Ваш ход"),
				Status,
				ActionColor)
		]);
}
