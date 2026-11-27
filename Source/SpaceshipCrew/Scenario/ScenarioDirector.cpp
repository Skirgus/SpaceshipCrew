#include "ScenarioDirector.h"

#include "Kismet/GameplayStatics.h"
#include "Menu/SpaceshipCrewLevelTravel.h"
#include "ScenarioDefinition.h"
#include "ScenarioRadioWidget.h"
#include "Components/CanvasPanelSlot.h"
#include "ShipBuilder/ShipBuilderDraftTypes.h"
#include "ShipBuilder/ShipBuilderGridConstants.h"
#include "ShipModule/ShipModuleCatalog.h"
#include "ShipModule/ShipModuleDefinition.h"

void UScenarioDirector::Start(
	UScenarioDefinition* Definition,
	const FShipBuilderDraftConfig& Draft,
	const UShipModuleCatalog& Catalog,
	AActor* Hull)
{
	Scenario = Definition;
	HullActor = Hull;
	Placements.Reset();
	StepIndex = 0;
	StepAge = 0.0f;
	bRunning = false;

	for (const FShipBuilderPlacedModule& Placed : Draft.PlacedModules)
	{
		const UShipModuleDefinition* Def = Catalog.FindModuleById(Placed.ModuleId);
		if (!Def)
		{
			continue;
		}
		Placements.Add(
			Placed.InstanceId,
			SpaceshipCrew_BuildModuleWorldPlacement(
				Placed,
				*Def,
				ShipBuilderGrid::PanelUnitXY,
				ShipBuilderGrid::PanelUnitZ));
	}

	if (!Scenario || Scenario->Steps.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("Scenario: nothing to play"));
		return;
	}

	bRunning = true;
	EnterStep();
}

bool UScenarioDirector::GetPlacement(const FName ModuleId, FShipBuilderModuleWorldPlacement& OutPlacement) const
{
	if (const FShipBuilderModuleWorldPlacement* Found = Placements.Find(ModuleId))
	{
		OutPlacement = *Found;
		return true;
	}
	return false;
}

void UScenarioDirector::Tick(const float DeltaTime)
{
	if (!bRunning || !Scenario || !Scenario->Steps.IsValidIndex(StepIndex))
	{
		return;
	}

	UWorld* World = GetWorld();
	FScenarioStep& Step = Scenario->Steps[StepIndex];
	StepAge += DeltaTime;
	for (UScenarioFact* Fact : Step.Create)
	{
		if (Fact)
		{
			Fact->TickFact(World, DeltaTime);
		}
	}

	ShowStep();

	const bool bConfirm = Step.Done && Step.Done->IsA<UScenarioCondition_Confirm>();
	const bool bDone = Step.Done && Step.Done->IsTrue(World);
	const bool bReadable = bConfirm || StepAge >= 1.2f;
	if (!bReadable || !bDone)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("Scenario: step '%s' done"), *Step.Id.ToString());
	if (Step.bReturnToMenu)
	{
		bRunning = false;
		ReturnToMenu();
		return;
	}

	++StepIndex;
	if (!Scenario->Steps.IsValidIndex(StepIndex))
	{
		bRunning = false;
		return;
	}
	EnterStep();
}

void UScenarioDirector::EnterStep()
{
	StepAge = 0.0f;
	if (Scenario && Scenario->Steps.IsValidIndex(StepIndex))
	{
		UE_LOG(LogTemp, Log, TEXT("Scenario: step %d '%s'"),
			StepIndex,
			*Scenario->Steps[StepIndex].Id.ToString());
	}
	ShowStep();
}

void UScenarioDirector::ShowStep() const
{
	UWorld* World = GetWorld();
	if (!World || !Scenario || !Scenario->Steps.IsValidIndex(StepIndex))
	{
		return;
	}

	APlayerController* Controller = World->GetFirstPlayerController();
	if (!Controller)
	{
		return;
	}

	UScenarioRadioWidget* Widget = RadioWidget;
	if (!Widget)
	{
		Widget = CreateWidget<UScenarioRadioWidget>(Controller, UScenarioRadioWidget::StaticClass());
		if (!Widget)
		{
			return;
		}
		Widget->AddToViewport(20);
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			CanvasSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
			CanvasSlot->SetOffsets(FMargin(0.0f));
			CanvasSlot->SetAlignment(FVector2D::ZeroVector);
		}
		const_cast<UScenarioDirector*>(this)->RadioWidget = Widget;
	}

	const FScenarioStep& Step = Scenario->Steps[StepIndex];
	TArray<FScenarioRadioEntry> Lines;
	Lines.Reserve(Step.Lines.Num());
	for (const FScenarioLine& Line : Step.Lines)
	{
		const bool bDispatcher = Line.Speaker == EScenarioSpeaker::Dispatcher;
		FScenarioRadioEntry Entry;
		Entry.Speaker = bDispatcher
			? NSLOCTEXT("SpaceshipCrew", "ScenarioSpeakerDispatcher", "Диспетчер")
			: NSLOCTEXT("SpaceshipCrew", "ScenarioSpeakerCaptain", "Капитан");
		Entry.Text = Line.Text;
		Entry.SpeakerColor = bDispatcher
			? FLinearColor(0.96f, 0.72f, 0.32f)
			: FLinearColor(0.55f, 0.86f, 0.96f);
		Lines.Add(Entry);
	}

	const FText Status = Step.Done ? Step.Done->GetStatus(World) : FText::GetEmpty();
	Widget->SetRadio(
		Lines,
		Status,
		FText::FromString(FString::Printf(TEXT("Шаг %d из %d"), StepIndex + 1, Scenario->Steps.Num())));
}

void UScenarioDirector::ReturnToMenu()
{
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::OpenLevel(
			World,
			FName(SpaceshipCrewLevelTravel::GetPlayMapPackagePath()),
			true,
			SpaceshipCrewLevelTravel::GetMainMenuGameOptions());
	}
}

TStatId UScenarioDirector::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UScenarioDirector, STATGROUP_Tickables);
}
