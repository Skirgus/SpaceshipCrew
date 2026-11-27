#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Crew/EquippableItem.h"
#include "Crew/ModuleDamage.h"
#include "ShipModule/OxygenAtmosphere.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FModuleDamageRepairTest,
	"SpaceshipCrew.Damage.RepairLeak",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::SmokeFilter)

bool FModuleDamageRepairTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	TestTrue(TEXT("Severity 5 leaks like twelve people"), FMath::IsNearlyEqual(AModuleDamage::LeakRateForSeverity(5), 12.0f));
	TestTrue(TEXT("Severity 3 leaks at 4"), FMath::IsNearlyEqual(AModuleDamage::LeakRateForSeverity(3), 4.0f));
	TestTrue(TEXT("Severity 1 leaks like one person"), FMath::IsNearlyEqual(AModuleDamage::LeakRateForSeverity(1), 1.0f));
	TestTrue(TEXT("Repaired breach does not leak"), FMath::IsNearlyEqual(AModuleDamage::LeakRateForSeverity(0), 0.0f));

	{
		int32 Severity = 5;
		float Progress = 0.0f;
		TestFalse(TEXT("Partial contact keeps the level"), AModuleDamage::AdvanceRepair(Severity, Progress, 1.25f, 2.5f));
		TestEqual(TEXT("Still severity 5"), Severity, 5);
		TestTrue(TEXT("Half a level is stored"), FMath::IsNearlyEqual(Progress, 0.5f));
		TestTrue(TEXT("The rest of the level drops severity"), AModuleDamage::AdvanceRepair(Severity, Progress, 1.25f, 2.5f));
		TestEqual(TEXT("Severity is 4"), Severity, 4);
		TestTrue(TEXT("Recorded leak slowed"), AModuleDamage::LeakRateForSeverity(Severity) < 12.0f);
	}

	{
		int32 Severity = 5;
		float Progress = 0.0f;
		TestTrue(TEXT("Full repair clears the breach"), AModuleDamage::AdvanceRepair(Severity, Progress, 12.5f, 2.5f));
		TestEqual(TEXT("Severity is 0"), Severity, 0);
		TestTrue(TEXT("Progress resets"), FMath::IsNearlyEqual(Progress, 0.0f));
		TestFalse(TEXT("A sealed breach ignores the torch"), AModuleDamage::AdvanceRepair(Severity, Progress, 5.0f, 2.5f));
		TestEqual(TEXT("Severity stays 0"), Severity, 0);
		TestTrue(TEXT("Sealed breach publishes no leak"), FMath::IsNearlyEqual(AModuleDamage::LeakRateForSeverity(Severity), 0.0f));
	}

	{
		FOxygenAtmosphereSimulation::FRoom Room;
		Room.Id = TEXT("Bay");
		Room.Volume = 1.0f;
		FOxygenAtmosphereSimulation Sim;
		Sim.Initialize({ Room }, {}, 10.0f, 1.0f);
		Sim.SetBreachDrain(TEXT("Bay"), AModuleDamage::LeakRateForSeverity(5));
		Sim.Tick(0.5f);
		const FOxygenAtmosphereSimulation::FRoom* Bay = Sim.FindRoom(TEXT("Bay"));
		TestTrue(TEXT("A sealed bay loses its own air and not the tank"), Bay
			&& FMath::IsNearlyEqual(Bay->Oxygen, 4.0f, 0.02f)
			&& FMath::IsNearlyEqual(Sim.GetTankStored(), 10.0f, 0.02f));

		Sim.Tick(0.5f);
		Bay = Sim.FindRoom(TEXT("Bay"));
		TestTrue(TEXT("The bay can empty while the tank stays full"), Bay
			&& FMath::IsNearlyEqual(Bay->Oxygen, 0.0f, 0.02f)
			&& FMath::IsNearlyEqual(Sim.GetTankStored(), 10.0f, 0.02f));

		Sim.SetBreachDrain(TEXT("Bay"), AModuleDamage::LeakRateForSeverity(0));
		Sim.Tick(1.0f);
		Bay = Sim.FindRoom(TEXT("Bay"));
		TestTrue(TEXT("Once the hole is gone the tank refills the bay"), Bay
			&& FMath::IsNearlyEqual(Bay->Oxygen, 10.0f, 0.02f)
			&& FMath::IsNearlyEqual(Sim.GetTankStored(), 0.0f, 0.02f));
	}

	{
		constexpr float BurnSeconds = 6.25f;
		constexpr float CooldownSeconds = 6.25f;
		float Burn = BurnSeconds;
		float Cooldown = 0.0f;
		bool bOverheated = false;

		TestFalse(TEXT("Most of a half-hole leaves charge"),
			AEquippableItem::AdvanceRepairDuty(Burn, Cooldown, bOverheated, 6.0f, true, BurnSeconds, CooldownSeconds));
		TestTrue(TEXT("Charge left for the rest of the half-hole"), FMath::IsNearlyEqual(Burn, 0.25f));
		TestFalse(TEXT("Released torch keeps its charge"),
			AEquippableItem::AdvanceRepairDuty(Burn, Cooldown, bOverheated, 3.0f, false, BurnSeconds, CooldownSeconds));
		TestTrue(TEXT("Idle did not refill or drain"), FMath::IsNearlyEqual(Burn, 0.25f));
		TestTrue(TEXT("The last of the half-hole overheats"),
			AEquippableItem::AdvanceRepairDuty(Burn, Cooldown, bOverheated, 0.25f, true, BurnSeconds, CooldownSeconds));
		TestTrue(TEXT("Overheated"), bOverheated);
		TestTrue(TEXT("Cooldown is the full rest"), FMath::IsNearlyEqual(Cooldown, CooldownSeconds));
		TestFalse(TEXT("Heat does not come back early"),
			AEquippableItem::AdvanceRepairDuty(Burn, Cooldown, bOverheated, 6.0f, false, BurnSeconds, CooldownSeconds));
		TestTrue(TEXT("Still overheated"), bOverheated);
		TestFalse(TEXT("Cooling finishes the rest"),
			AEquippableItem::AdvanceRepairDuty(Burn, Cooldown, bOverheated, 0.25f, false, BurnSeconds, CooldownSeconds));
		TestFalse(TEXT("Ready again"), bOverheated);
		TestTrue(TEXT("Charge is full after cooling"), FMath::IsNearlyEqual(Burn, BurnSeconds));
	}

	return true;
}

#endif
