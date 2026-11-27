#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ScenarioRadioWidget.generated.h"

/** Одна реплика в карточке эфира. Порядок в массиве — порядок на экране. */
struct FScenarioRadioEntry
{
	FText Speaker;
	FText Text;
	FLinearColor SpeakerColor = FLinearColor::White;
};

/** Карточка эфира внизу экрана: реплики по очереди, затем ожидаемое действие. */
UCLASS()
class SPACESHIPCREW_API UScenarioRadioWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetRadio(const TArray<FScenarioRadioEntry>& Lines, const FText& InStatus, const FText& InProgress);

	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void Refresh();
	TSharedRef<SWidget> MakeSpeechRow(const FText& Speaker, const FText& Text, const FLinearColor& SpeakerColor) const;

	TArray<FScenarioRadioEntry> Lines;
	FText Status;
	FText Progress;

	TSharedPtr<class SVerticalBox> LineBox;
	TSharedPtr<class SBox> ActionBox;
	TSharedPtr<class STextBlock> ProgressText;
};
