#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "EngineerTrainingScenario.h"
#include "ScenarioDefinition.h"
#include "ScenarioFact.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FEngineerTrainingScenarioTest,
	"SpaceshipCrew.Scenario.EngineerTraining",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::SmokeFilter)

bool FEngineerTrainingScenarioTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	UScenarioDefinition* Scenario = NewObject<UScenarioDefinition>();
	UEngineerTrainingScenario::FillEngineerTraining(Scenario);
	TestEqual(TEXT("The lesson has a step for each beat"), Scenario->Steps.Num(), 19);

	const int32 IsolateIndex = Scenario->Steps.IndexOfByPredicate(
		[](const FScenarioStep& Step) { return Step.Id == TEXT("IsolateCargo"); });
	const int32 SealIndex = Scenario->Steps.IndexOfByPredicate(
		[](const FScenarioStep& Step) { return Step.Id == TEXT("SealBreach"); });
	TestTrue(TEXT("Cargo is sealed shut before the plate is welded"), IsolateIndex != INDEX_NONE && IsolateIndex < SealIndex);

	TSet<FName> Ids;
	for (const FScenarioStep& Step : Scenario->Steps)
	{
		TestFalse(TEXT("Step has an id"), Step.Id.IsNone());
		TestFalse(*FString::Printf(TEXT("Id %s is unique"), *Step.Id.ToString()), Ids.Contains(Step.Id));
		Ids.Add(Step.Id);
		TestNotNull(TEXT("Step waits on a condition"), Step.Done.Get());
		TestTrue(TEXT("Step says something"), Step.Lines.Num() > 0);
	}

	const FScenarioStep* Shutdown = Scenario->Steps.FindByPredicate(
		[](const FScenarioStep& Step) { return Step.Id == TEXT("Shutdown"); });
	TestNotNull(TEXT("Shutdown step exists"), Shutdown);
	if (Shutdown)
	{
		TestEqual(TEXT("Shutdown creates the breach"), Shutdown->Create.Num(), 1);
		const UScenarioFact_Breach* Breach = Cast<UScenarioFact_Breach>(Shutdown->Create[0]);
		TestNotNull(TEXT("The created fact is a breach"), Breach);
		if (Breach)
		{
			TestEqual(TEXT("The crane hits cargo"), Breach->ModuleId, FName(TEXT("TV_Cargo")));
			TestTrue(TEXT("The hole waits for the shutdown window"), Breach->bWaitForReactorShutdown);
		}
	}

	TestTrue(TEXT("The last step returns to the menu"), Scenario->Steps.Last().bReturnToMenu);
	return true;
}

#endif
