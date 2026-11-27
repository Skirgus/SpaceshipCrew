#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ShipModule/PowerGridSimulation.h"

namespace PowerGridTestPrivate
{
	static bool Near(const float A, const float B)
	{
		return FMath::IsNearlyEqual(A, B, 0.02f);
	}

	static FPowerGridSimulation::FEquipmentDraw Draw(const float Units)
	{
		FPowerGridSimulation::FEquipmentDraw Equipment;
		Equipment.Units = Units;
		return Equipment;
	}

	static FPowerGridSimulation::FModule Module(
		const TCHAR* Id,
		const EShipModuleType Type,
		const float BaseDraw,
		const TArray<FPowerGridSimulation::FEquipmentDraw>& Equipment)
	{
		FPowerGridSimulation::FModule Result;
		Result.Id = Id;
		Result.Type = Type;
		Result.BaseDraw = BaseDraw;
		Result.Equipment = Equipment;
		return Result;
	}

	static bool FillPool(FPowerGridSimulation& Sim)
	{
		return Sim.TrySetCaptainShares(Sim.GetCombatPool(), 0.0f, 0.0f);
	}

	static FPowerGridSimulation::FLink Link(const TCHAR* ModuleA, const TCHAR* ModuleB, const bool bDoorClosed = false)
	{
		FPowerGridSimulation::FLink Result;
		Result.ModuleA = ModuleA;
		Result.ModuleB = ModuleB;
		Result.bDoorClosed = bDoorClosed;
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPowerGridSimulationTest,
	"SpaceshipCrew.Power.Grid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::SmokeFilter)

bool FPowerGridSimulationTest::RunTest(const FString& Parameters)
{
	using namespace PowerGridTestPrivate;
	using EMode = FPowerGridSimulation::EMode;
	using EChannel = FPowerGridSimulation::EChannel;
	using ECondition = FPowerGridSimulation::ECondition;

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({});
		TestTrue(TEXT("Nominal ceiling is the intact reactor output"), Near(Sim.GetReactorOutput(), FPowerGridSimulation::NominalOutput));

		Sim.SetMode(EMode::Idle);
		TestTrue(TEXT("Idle output is below nominal"), Sim.GetReactorOutput() < FPowerGridSimulation::NominalOutput
			&& Near(Sim.GetReactorOutput(), FPowerGridSimulation::IdleOutput));

		Sim.SetMode(EMode::Boost);
		TestTrue(TEXT("Boost output is above nominal"), Sim.GetReactorOutput() > FPowerGridSimulation::NominalOutput
			&& Near(Sim.GetReactorOutput(), FPowerGridSimulation::BoostOutput));

		Sim.SetMode(EMode::Overload);
		TestTrue(TEXT("Overload output is above boost"), Sim.GetReactorOutput() > FPowerGridSimulation::BoostOutput
			&& Near(Sim.GetReactorOutput(), FPowerGridSimulation::OverloadOutput));
		TestFalse(TEXT("Entering overload on an intact cold reactor does not ignite"), Sim.IsReactorOnFire());

		Sim.SetMode(EMode::Shutdown);
		TestTrue(TEXT("Shutdown output is zero"), Near(Sim.GetReactorOutput(), 0.0f) && Sim.GetMode() == EMode::Shutdown);
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({});
		Sim.SetReactorIntegrity(100.0f - 29.0f);
		TestTrue(TEXT("Below 30% breakdown the nominal output stays full"), Near(Sim.GetReactorOutput(), FPowerGridSimulation::NominalOutput)
			&& Sim.GetCondition() == ECondition::Normal);

		Sim.SetReactorIntegrity(100.0f - FPowerGridSimulation::FullOutputBreakdownPercent);
		TestTrue(TEXT("At 30% breakdown the reactor still gives the full nominal"), Near(Sim.GetReactorOutput(), FPowerGridSimulation::NominalOutput)
			&& Sim.GetCondition() == ECondition::Weakened);

		const float Breakdown = 65.0f;
		const float Coefficient = (100.0f - Breakdown) / 70.0f;
		Sim.SetReactorIntegrity(100.0f - Breakdown);
		Sim.SetMode(EMode::Nominal);
		TestTrue(TEXT("Past 30% nominal output follows (100 - breakdown) / 70"), Near(Sim.GetReactorOutput(), FPowerGridSimulation::NominalOutput * Coefficient)
			&& Near(Coefficient, 0.5f));
		Sim.SetMode(EMode::Boost);
		TestTrue(TEXT("Boost multiplies the sagged ceiling"), Near(Sim.GetReactorOutput(), FPowerGridSimulation::BoostOutput * Coefficient)
			&& !Sim.IsReactorOnFire());

		Sim.SetReactorIntegrity(100.0f - FPowerGridSimulation::CriticalBreakdownPercent);
		TestTrue(TEXT("60% breakdown is critical and still on the same curve"), Sim.GetCondition() == ECondition::Critical
			&& Near(Sim.GetReactorOutput(), FPowerGridSimulation::BoostOutput * ((100.0f - 60.0f) / 70.0f)));

		Sim.SetReactorIntegrity(0.0f);
		Sim.SetMode(EMode::Nominal);
		TestTrue(TEXT("At 100% breakdown output is zero"), Near(Sim.GetReactorOutput(), 0.0f)
			&& Sim.GetCondition() == ECondition::Offline
			&& !Sim.IsReactorOnFire());
	}

	{
		const FPowerGridSimulation::FModule EmptyCabin = Module(TEXT("Cabin"), EShipModuleType::PassengerCabin, 4.0f, {});
		const FPowerGridSimulation::FModule Lab = Module(TEXT("Lab"), EShipModuleType::ScienceLab, 4.0f, { Draw(6.0f), Draw(9.0f) });
		FPowerGridSimulation Sim;
		Sim.Initialize({ EmptyCabin, Lab });
		TestTrue(TEXT("Empty cabin draws only its base"), Near(Sim.GetModuleConsumption(TEXT("Cabin")), 4.0f));
		TestTrue(TEXT("Module draw is base plus each equipment placement"), Near(Sim.GetModuleConsumption(TEXT("Lab")), 19.0f));

		TestTrue(TEXT("Click cuts the module"), Sim.TryToggleModulePower(TEXT("Lab")));
		TestTrue(TEXT("Click zeros base and equipment"), Near(Sim.GetModuleConsumption(TEXT("Lab")), 0.0f) && !Sim.IsModulePowered(TEXT("Lab")));
		TestTrue(TEXT("Neighbor cabin stays powered"), Sim.IsModulePowered(TEXT("Cabin")) && Near(Sim.GetModuleConsumption(TEXT("Cabin")), 4.0f));
		TestTrue(TEXT("Click again restores the placement draw"), Sim.TryToggleModulePower(TEXT("Lab")) && Near(Sim.GetModuleConsumption(TEXT("Lab")), 19.0f));
	}

	{
		const FPowerGridSimulation::FModule Reactor = Module(TEXT("Reactor"), EShipModuleType::Reactor, 50.0f, { Draw(10.0f) });
		const FPowerGridSimulation::FModule Bridge = Module(TEXT("Bridge"), EShipModuleType::Bridge, 10.0f, { Draw(5.0f) });
		const FPowerGridSimulation::FModule Lab = Module(TEXT("Lab"), EShipModuleType::ScienceLab, 8.0f, { Draw(12.0f) });
		const FPowerGridSimulation::FModule Hall = Module(TEXT("Hall"), EShipModuleType::Corridor, 3.0f, { Draw(2.0f) });
		const FPowerGridSimulation::FModule Shields = Module(TEXT("Shields"), EShipModuleType::ShieldGenerator, 5.0f, { Draw(20.0f) });
		const FPowerGridSimulation::FModule Turret = Module(TEXT("Turret"), EShipModuleType::Turret, 4.0f, { Draw(16.0f) });
		const FPowerGridSimulation::FModule Engine = Module(TEXT("Engine"), EShipModuleType::Engine, 10.0f, { Draw(25.0f) });

		FPowerGridSimulation Sim;
		Sim.Initialize({ Reactor, Bridge, Lab, Hall, Shields, Turret, Engine });

		TestTrue(TEXT("Reactor draw is visible and is not subtracted from the pool"), Near(Sim.GetModuleConsumption(TEXT("Reactor")), 60.0f)
			&& Near(Sim.GetCombatPool(), 60.0f));
		TestTrue(TEXT("Bridge, lab and corridor are the non-combat bill"), Near(Sim.GetModuleConsumption(TEXT("Bridge")), 15.0f)
			&& Near(Sim.GetModuleConsumption(TEXT("Lab")), 20.0f)
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 5.0f));

		TestTrue(TEXT("Captain splits the pool across three shares"), Sim.TrySetCaptainShares(25.0f, 15.0f, 20.0f));
		TestTrue(TEXT("The three shares stay as set"), Near(Sim.GetCaptainShare(EChannel::Shields), 25.0f)
			&& Near(Sim.GetCaptainShare(EChannel::Weapons), 15.0f)
			&& Near(Sim.GetCaptainShare(EChannel::Engines), 20.0f));
		TestFalse(TEXT("Shares cannot exceed the pool"), Sim.TrySetCaptainShares(60.0f, 60.0f, 60.0f));
		TestTrue(TEXT("A rejected split leaves the previous shares"), Near(Sim.GetCaptainShare(EChannel::Shields), 25.0f)
			&& Near(Sim.GetCaptainShare(EChannel::Engines), 20.0f));
		TestTrue(TEXT("Shield share covers the shield bill"), Near(Sim.GetChannelDeficit(EChannel::Shields), 0.0f));
		TestTrue(TEXT("The same weapon share is short of the turret bill"), Near(Sim.GetChannelConsumption(EChannel::Weapons), 20.0f)
			&& Near(Sim.GetChannelDeficit(EChannel::Weapons), 5.0f));
		TestTrue(TEXT("Engine share is short of the engine bill"), Near(Sim.GetChannelDeficit(EChannel::Engines), 15.0f));

		FPowerGridSimulation Shrinking;
		Shrinking.Initialize({});
		TestTrue(TEXT("Full nominal pool accepts a three-way split"), Shrinking.TrySetCaptainShares(40.0f, 30.0f, 30.0f));
		Shrinking.SetReactorIntegrity(35.0f);
		TestTrue(TEXT("A sagged pool scales the three shares down so they still fit"), Near(Shrinking.GetReactorOutput(), 50.0f)
			&& Near(Shrinking.GetCaptainShare(EChannel::Shields), 20.0f)
			&& Near(Shrinking.GetCaptainShare(EChannel::Weapons), 15.0f)
			&& Near(Shrinking.GetCaptainShare(EChannel::Engines), 15.0f));

		const float PoolBeforeClick = Sim.GetCombatPool();
		TestTrue(TEXT("Click zeros the corridor"), Sim.TryToggleModulePower(TEXT("Hall")));
		TestTrue(TEXT("Clicked corridor draws nothing"), Near(Sim.GetModuleConsumption(TEXT("Hall")), 0.0f));
		TestTrue(TEXT("Click does not cut the lab behind it"), Sim.IsModulePowered(TEXT("Lab"))
			&& Near(Sim.GetModuleConsumption(TEXT("Lab")), 20.0f)
			&& Sim.IsModulePowered(TEXT("Shields"))
			&& Near(Sim.GetModuleConsumption(TEXT("Shields")), 25.0f));
		TestTrue(TEXT("Cutting a non-combat module returns its draw to the pool"), Near(Sim.GetCombatPool(), PoolBeforeClick + 5.0f));

		TestFalse(TEXT("Bridge click is refused"), Sim.TryToggleModulePower(TEXT("Bridge")));
		TestFalse(TEXT("Reactor click is refused"), Sim.TryToggleModulePower(TEXT("Reactor")));
		TestTrue(TEXT("Bridge and reactor stay powered with the same draw"), Sim.IsModulePowered(TEXT("Bridge"))
			&& Sim.IsModulePowered(TEXT("Reactor"))
			&& Near(Sim.GetModuleConsumption(TEXT("Bridge")), 15.0f)
			&& Near(Sim.GetModuleConsumption(TEXT("Reactor")), 60.0f)
			&& Sim.GetMode() == EMode::Nominal
			&& !Sim.IsReactorOnFire());

		const float PoolWithEngine = Sim.GetCombatPool();
		TestTrue(TEXT("Click zeros the engine"), Sim.TryToggleModulePower(TEXT("Engine")));
		TestTrue(TEXT("A cut engine drops out of the channel bill and does not change the pool"), Near(Sim.GetModuleConsumption(TEXT("Engine")), 0.0f)
			&& Near(Sim.GetChannelConsumption(EChannel::Engines), 0.0f)
			&& Near(Sim.GetCombatPool(), PoolWithEngine)
			&& Sim.IsModulePowered(TEXT("Hall")) == false
			&& Sim.IsModulePowered(TEXT("Turret")));
	}

	{
		const FPowerGridSimulation::FModule Engine = Module(TEXT("Engine"), EShipModuleType::Engine, 10.0f, { Draw(20.0f) });
		const FPowerGridSimulation::FModule EngineB = Module(TEXT("EngineB"), EShipModuleType::Engine, 8.0f, { Draw(12.0f) });
		FPowerGridSimulation One;
		One.Initialize({ Engine });
		TestTrue(TEXT("One engine share can cover one engine"), One.TrySetCaptainShares(0.0f, 0.0f, 30.0f)
			&& Near(One.GetChannelDeficit(EChannel::Engines), 0.0f));

		FPowerGridSimulation Two;
		Two.Initialize({ Engine, EngineB });
		TestTrue(TEXT("A second engine makes the same share short"), Two.TrySetCaptainShares(0.0f, 0.0f, 30.0f)
			&& Near(Two.GetChannelConsumption(EChannel::Engines), 50.0f)
			&& Near(Two.GetChannelDeficit(EChannel::Engines), 20.0f));
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({});
		Sim.SetMode(EMode::Overload);
		TestTrue(TEXT("Overload test allocates the whole pool"), FillPool(Sim));
		Sim.Tick(1.0f);
		TestTrue(TEXT("A short overload of an intact reactor stays below the fire heat"), Sim.GetHeat() < FPowerGridSimulation::FireHeatThreshold
			&& Sim.GetBreakdownPercent() < FPowerGridSimulation::FullOutputBreakdownPercent
			&& !Sim.IsReactorOnFire()
			&& Near(Sim.GetReactorOutput(), FPowerGridSimulation::OverloadOutput));

		Sim.Tick(2.0f);
		TestTrue(TEXT("A long overload of an intact reactor ignites and stops it"),
			Sim.IsReactorOnFire() && Sim.IsScrammed()
			&& Sim.GetMode() == EMode::Shutdown
			&& Near(Sim.GetReactorOutput(), 0.0f));
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({});
		Sim.SetMode(EMode::Overload);
		Sim.Tick(3.0f);
		TestFalse(TEXT("The same long overload with the pool left unallocated does not ignite"), Sim.IsReactorOnFire());
		TestTrue(TEXT("Unallocated pool cools the overload"), Near(Sim.GetHeat(), 0.0f));
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({});
		Sim.SetReactorIntegrity(100.0f - 29.0f);
		Sim.SetMode(EMode::Overload);
		TestFalse(TEXT("Overload below 30% breakdown does not ignite at once"), Sim.IsReactorOnFire());

		Sim.SetReactorIntegrity(100.0f - FPowerGridSimulation::FullOutputBreakdownPercent);
		TestTrue(TEXT("Any overload at 30% breakdown ignites"), Sim.IsReactorOnFire() && Near(Sim.GetHeat(), 0.0f));
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({ Module(TEXT("Reactor"), EShipModuleType::Reactor, 0.0f, {}) });
		Sim.SetReactorIntegrity(70.0f);
		Sim.SetMode(EMode::Overload);
		TestTrue(TEXT("Fire stops the reactor at once"),
			Sim.IsReactorOnFire() && Sim.IsScrammed()
			&& Sim.GetMode() == EMode::Shutdown
			&& Near(Sim.GetReactorOutput(), 0.0f));
		Sim.SetMode(EMode::Nominal);
		TestTrue(TEXT("A burning reactor cannot be started"),
			Sim.IsScrammed() && Sim.GetMode() == EMode::Shutdown);
		TestTrue(TEXT("Extinguishing a cracked reactor leaves the stop in place"),
			Sim.ApplyExtinguish(TEXT("Reactor"), FPowerGridSimulation::ExtinguishSeconds)
			&& !Sim.IsReactorOnFire() && Sim.IsScrammed());
		Sim.Tick(FPowerGridSimulation::ShutdownZeroSeconds + FPowerGridSimulation::ShutdownRecoverSeconds + 1.0f);
		TestTrue(TEXT("The stop does not recover to idle while the reactor is unrepaired"),
			Sim.IsScrammed() && Sim.GetMode() == EMode::Shutdown && Near(Sim.GetReactorOutput(), 0.0f));
		Sim.SetMode(EMode::Boost);
		TestTrue(TEXT("A start is still refused before the repair"), Sim.GetMode() == EMode::Shutdown);
		TestTrue(TEXT("Service below 30% breakdown clears the stop"),
			Sim.ApplyServiceRepair(TEXT("Reactor"), 2.0f)
			&& Sim.GetBreakdownPercent() < FPowerGridSimulation::FullOutputBreakdownPercent
			&& !Sim.IsScrammed()
			&& Sim.GetMode() == EMode::Shutdown);
		Sim.SetMode(EMode::Nominal);
		TestTrue(TEXT("A repaired reactor can be started"),
			Sim.GetMode() == EMode::Nominal && Sim.GetReactorOutput() > 0.0f);
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({});
		Sim.SetMode(EMode::Boost);
		TestTrue(TEXT("Boost test allocates the whole pool"), FillPool(Sim));
		Sim.Tick(3.0f);
		TestFalse(TEXT("Boost on an intact reactor does not ignite"), Sim.IsReactorOnFire());
		TestTrue(TEXT("Boost heats slower than overload"), Sim.GetHeat() < FPowerGridSimulation::OverloadHeatPerSecond);

		Sim.SetMode(EMode::Overload);
		TestTrue(TEXT("Shares refill the larger overload pool"), FillPool(Sim));
		Sim.Tick(1.0f);
		const float Heated = Sim.GetHeat();
		Sim.SetMode(EMode::Nominal);
		TestTrue(TEXT("Nominal keeps the pool allocated"), FillPool(Sim));
		Sim.Tick(1.0f);
		TestTrue(TEXT("Nominal does not add heat"), Near(Sim.GetHeat(), Heated));

		Sim.SetMode(EMode::Idle);
		TestTrue(TEXT("Idle keeps the smaller pool allocated"), FillPool(Sim));
		Sim.Tick(1.0f);
		TestTrue(TEXT("Idle sheds heat"), Sim.GetHeat() < Heated);
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({});
		Sim.SetMode(EMode::Overload);
		TestTrue(TEXT("Shutdown setup allocates the pool"), FillPool(Sim));
		Sim.Tick(2.0f);
		TestTrue(TEXT("Heat is still under the fire line before shutdown"), !Sim.IsReactorOnFire()
			&& Sim.GetHeat() < FPowerGridSimulation::FireHeatThreshold);
		const float HeatBeforeShutdown = Sim.GetHeat();

		Sim.SetMode(EMode::Shutdown);
		TestTrue(TEXT("Shutdown holds output at zero"), Near(Sim.GetReactorOutput(), 0.0f));
		Sim.Tick(0.25f);
		TestTrue(TEXT("Shutdown dumps heat and does not ignite"), Sim.GetHeat() < HeatBeforeShutdown
			&& !Sim.IsReactorOnFire()
			&& Near(Sim.GetReactorOutput(), 0.0f));
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({});
		Sim.SetMode(EMode::Shutdown);
		Sim.Tick(FPowerGridSimulation::ShutdownZeroSeconds);
		TestTrue(TEXT("The zero window keeps output at zero"), Sim.GetMode() == EMode::Shutdown && Near(Sim.GetReactorOutput(), 0.0f));
		Sim.Tick(FPowerGridSimulation::ShutdownRecoverSeconds * 0.5f);
		TestTrue(TEXT("Output climbs back toward idle through the recovery window"), Sim.GetMode() == EMode::Shutdown
			&& Near(Sim.GetReactorOutput(), FPowerGridSimulation::IdleOutput * 0.5f));
		Sim.Tick(FPowerGridSimulation::ShutdownRecoverSeconds * 0.5f);
		TestTrue(TEXT("After the window the reactor is idle"), Sim.GetMode() == EMode::Idle
			&& Near(Sim.GetReactorOutput(), FPowerGridSimulation::IdleOutput)
			&& !Sim.IsReactorOnFire());
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPowerGridWiringTest,
	"SpaceshipCrew.Power.Wiring",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::SmokeFilter)

bool FPowerGridWiringTest::RunTest(const FString& Parameters)
{
	using namespace PowerGridTestPrivate;
	using EMode = FPowerGridSimulation::EMode;
	using EChannel = FPowerGridSimulation::EChannel;

	const float Short = FPowerGridSimulation::ShortCircuitDraw;
	const FPowerGridSimulation::FModule Reactor = Module(TEXT("Reactor"), EShipModuleType::Reactor, 0.0f, {});
	const FPowerGridSimulation::FModule Hall = Module(TEXT("Hall"), EShipModuleType::Corridor, 4.0f, {});
	const FPowerGridSimulation::FModule Side = Module(TEXT("Side"), EShipModuleType::Corridor, 3.0f, {});
	const FPowerGridSimulation::FModule Lab = Module(TEXT("Lab"), EShipModuleType::ScienceLab, 8.0f, { Draw(12.0f) });
	const FPowerGridSimulation::FModule Shields = Module(TEXT("Shields"), EShipModuleType::ShieldGenerator, 5.0f, { Draw(20.0f) });

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({ Reactor, Hall, Shields });
		Sim.SetLinks({
			Link(TEXT("Reactor"), TEXT("Hall"), true),
			Link(TEXT("Hall"), TEXT("Shields"), true)
		});

		TestTrue(TEXT("Closed doors stay closed"), Sim.IsDoorClosed(TEXT("Hall"), TEXT("Reactor"))
			&& Sim.IsDoorClosed(TEXT("Shields"), TEXT("Hall")));
		TestTrue(TEXT("A closed door does not cut current"), Sim.IsModuleSupplied(TEXT("Hall"))
			&& Sim.IsModuleSupplied(TEXT("Shields"))
			&& Near(Sim.GetModuleConsumption(TEXT("Shields")), 25.0f)
			&& Near(Sim.GetChannelConsumption(EChannel::Shields), 25.0f)
			&& !Sim.IsSparking(TEXT("Hall")));
		TestFalse(TEXT("Door state cannot be set on a missing joint"), Sim.SetDoorClosed(TEXT("Reactor"), TEXT("Shields"), true));
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({ Reactor, Hall, Lab, Shields });
		Sim.SetLinks({
			Link(TEXT("Reactor"), TEXT("Hall")),
			Link(TEXT("Hall"), TEXT("Lab")),
			Link(TEXT("Hall"), TEXT("Shields"))
		});

		const float LabDraw = Sim.GetModuleConsumption(TEXT("Lab"));
		const float ShieldDraw = Sim.GetModuleConsumption(TEXT("Shields"));
		TestTrue(TEXT("Click on an intact corridor"), Sim.TryToggleModulePower(TEXT("Hall")));
		TestTrue(TEXT("Click on an intact corridor does not cut neighbors"), !Sim.IsModuleSupplied(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 0.0f)
			&& Sim.IsModuleSupplied(TEXT("Lab"))
			&& Near(Sim.GetModuleConsumption(TEXT("Lab")), LabDraw)
			&& Sim.IsModuleSupplied(TEXT("Shields"))
			&& Near(Sim.GetModuleConsumption(TEXT("Shields")), ShieldDraw)
			&& Near(Sim.GetChannelConsumption(EChannel::Shields), ShieldDraw)
			&& !Sim.IsWiringBroken(TEXT("Hall")));
		TestTrue(TEXT("Putting the corridor back restores only its own draw"), Sim.TryToggleModulePower(TEXT("Hall"))
			&& Sim.IsModuleSupplied(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 4.0f));
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({ Reactor, Hall, Shields });
		Sim.SetLinks({
			Link(TEXT("Reactor"), TEXT("Hall")),
			Link(TEXT("Hall"), TEXT("Shields"))
		});

		const float PoolBeforeBreak = Sim.GetCombatPool();
		TestTrue(TEXT("The corridor break is accepted"), Sim.SetWiringBroken(TEXT("Hall"), true));
		TestTrue(TEXT("A break under current sparks and adds the short draw"), Sim.IsWiringBroken(TEXT("Hall"))
			&& Sim.IsSparking(TEXT("Hall"))
			&& Sim.IsModuleSupplied(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 4.0f + Short)
			&& Near(Sim.GetCombatPool(), PoolBeforeBreak - Short));
		TestTrue(TEXT("Shields behind the broken corridor are silent"), !Sim.IsModuleSupplied(TEXT("Shields"))
			&& Sim.IsModulePowered(TEXT("Shields"))
			&& !Sim.IsWiringBroken(TEXT("Shields"))
			&& !Sim.IsSparking(TEXT("Shields"))
			&& Near(Sim.GetModuleConsumption(TEXT("Shields")), 0.0f)
			&& Near(Sim.GetChannelConsumption(EChannel::Shields), 0.0f));

		TestTrue(TEXT("Click cuts the sparking corridor"), Sim.TryToggleModulePower(TEXT("Hall")));
		TestTrue(TEXT("Click kills the sparks and the short, and the break mark stays"), !Sim.IsSparking(TEXT("Hall"))
			&& !Sim.IsModuleSupplied(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 0.0f)
			&& Sim.IsWiringBroken(TEXT("Hall"))
			&& Near(Sim.GetCombatPool(), FPowerGridSimulation::NominalOutput));
		TestTrue(TEXT("Shields stay silent after the click"), !Sim.IsModuleSupplied(TEXT("Shields"))
			&& Near(Sim.GetChannelConsumption(EChannel::Shields), 0.0f));

		TestTrue(TEXT("Powering the broken corridor again brings the short back"), Sim.TryToggleModulePower(TEXT("Hall"))
			&& Sim.IsSparking(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 4.0f + Short)
			&& !Sim.IsModuleSupplied(TEXT("Shields")));

		Sim.SetMode(EMode::Shutdown);
		TestTrue(TEXT("Zero reactor output stops the spark"), !Sim.IsSparking(TEXT("Hall"))
			&& !Sim.IsModuleSupplied(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 0.0f)
			&& Sim.IsWiringBroken(TEXT("Hall")));
		Sim.SetMode(EMode::Nominal);
		TestTrue(TEXT("Output coming back relights the short"), Sim.IsSparking(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 4.0f + Short));

		TestFalse(TEXT("A missing module cannot be marked broken"), Sim.SetWiringBroken(TEXT("Missing"), true));
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({ Reactor, Hall, Side, Shields });
		Sim.SetLinks({
			Link(TEXT("Reactor"), TEXT("Hall")),
			Link(TEXT("Hall"), TEXT("Shields")),
			Link(TEXT("Reactor"), TEXT("Side")),
			Link(TEXT("Side"), TEXT("Shields"))
		});

		TestTrue(TEXT("Break the direct corridor"), Sim.SetWiringBroken(TEXT("Hall"), true));
		TestTrue(TEXT("A second path still feeds the shields"), Sim.IsSparking(TEXT("Hall"))
			&& Sim.IsModuleSupplied(TEXT("Side"))
			&& Sim.IsModuleSupplied(TEXT("Shields"))
			&& Near(Sim.GetModuleConsumption(TEXT("Shields")), 25.0f)
			&& Near(Sim.GetChannelConsumption(EChannel::Shields), 25.0f)
			&& Near(Sim.GetCombatPool(), FPowerGridSimulation::NominalOutput - (4.0f + Short) - 3.0f));

		TestTrue(TEXT("Break the bypass too"), Sim.SetWiringBroken(TEXT("Side"), true));
		TestTrue(TEXT("With both paths broken the shields go dark and both breaks spark"), Sim.IsSparking(TEXT("Hall"))
			&& Sim.IsSparking(TEXT("Side"))
			&& !Sim.IsModuleSupplied(TEXT("Shields"))
			&& Near(Sim.GetChannelConsumption(EChannel::Shields), 0.0f)
			&& Near(Sim.GetCombatPool(), FPowerGridSimulation::NominalOutput - (4.0f + Short) - (3.0f + Short)));

		TestTrue(TEXT("Clearing the bypass mark feeds the shields again"), Sim.SetWiringBroken(TEXT("Side"), false)
			&& !Sim.IsWiringBroken(TEXT("Side"))
			&& !Sim.IsSparking(TEXT("Side"))
			&& Sim.IsModuleSupplied(TEXT("Shields"))
			&& Near(Sim.GetModuleConsumption(TEXT("Side")), 3.0f));
	}

	{
		const FPowerGridSimulation::FModule LiveReactor = Module(TEXT("Reactor"), EShipModuleType::Reactor, 10.0f, {});
		FPowerGridSimulation Sim;
		Sim.Initialize({ LiveReactor, Hall });
		Sim.SetLinks({ Link(TEXT("Reactor"), TEXT("Hall")) });
		TestTrue(TEXT("A short on the reactor is accepted"), Sim.SetWiringBroken(TEXT("Reactor"), true));
		TestFalse(TEXT("A reactor short cannot be clicked off"), Sim.TryToggleModulePower(TEXT("Reactor")));
		TestTrue(TEXT("The reactor short sparks on top of its base and the click does nothing"), Sim.IsSparking(TEXT("Reactor"))
			&& Sim.IsWiringBroken(TEXT("Reactor"))
			&& Near(Sim.GetModuleConsumption(TEXT("Reactor")), 10.0f + Short));
		TestTrue(TEXT("The reactor short cuts the pool without the reactor base, and the hall behind it is dark"), Near(Sim.GetCombatPool(), FPowerGridSimulation::NominalOutput - Short)
			&& !Sim.IsModuleSupplied(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 0.0f));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPowerGridFaultTest,
	"SpaceshipCrew.Power.Faults",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::SmokeFilter)

bool FPowerGridFaultTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace PowerGridTestPrivate;

	const float Short = FPowerGridSimulation::ShortCircuitDraw;
	const FPowerGridSimulation::FModule Reactor = Module(TEXT("Reactor"), EShipModuleType::Reactor, 0.0f, {});
	const FPowerGridSimulation::FModule Hall = Module(TEXT("Hall"), EShipModuleType::Corridor, 4.0f, {});
	const FPowerGridSimulation::FModule Shields = Module(TEXT("Shields"), EShipModuleType::ShieldGenerator, 5.0f, { Draw(20.0f) });

	auto Wire = [&](FPowerGridSimulation& Sim)
	{
		Sim.Initialize({ Reactor, Hall, Shields });
		Sim.SetLinks({
			Link(TEXT("Reactor"), TEXT("Hall")),
			Link(TEXT("Hall"), TEXT("Shields"))
		});
		Sim.SetWiringBroken(TEXT("Hall"), true);
	};

	{
		FPowerGridSimulation Sim;
		Wire(Sim);
		TestTrue(TEXT("A fresh break sparks and is not yet on fire"), Sim.IsSparking(TEXT("Hall"))
			&& !Sim.IsModuleOnFire(TEXT("Hall"))
			&& !Sim.IsModuleSupplied(TEXT("Shields")));

		Sim.Tick(FPowerGridSimulation::SparkIgniteSeconds);
		TestTrue(TEXT("A spark left under power becomes fire and keeps the short"), Sim.IsModuleOnFire(TEXT("Hall"))
			&& !Sim.IsSparking(TEXT("Hall"))
			&& Sim.IsWiringBroken(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 4.0f + Short)
			&& !Sim.IsModuleSupplied(TEXT("Shields"))
			&& Near(Sim.GetEquipmentIntegrity(TEXT("Hall")), 98.0f));

		const float Burned = Sim.GetEquipmentIntegrity(TEXT("Hall"));
		TestFalse(TEXT("The service tool does nothing while the module is on fire"),
			Sim.ApplyServiceRepair(TEXT("Hall"), 5.0f));
		TestTrue(TEXT("Fire blocks the repair"), Sim.IsModuleOnFire(TEXT("Hall"))
			&& Sim.IsWiringBroken(TEXT("Hall"))
			&& Near(Sim.GetEquipmentIntegrity(TEXT("Hall")), Burned));

		TestTrue(TEXT("A short spray does not put the fire out"),
			Sim.ApplyExtinguish(TEXT("Hall"), FPowerGridSimulation::ExtinguishSeconds * 0.5f)
			&& Sim.IsModuleOnFire(TEXT("Hall"))
			&& Sim.IsWiringBroken(TEXT("Hall")));
		TestTrue(TEXT("The extinguisher puts the fire out and leaves the harness"),
			Sim.ApplyExtinguish(TEXT("Hall"), FPowerGridSimulation::ExtinguishSeconds * 0.5f)
			&& !Sim.IsModuleOnFire(TEXT("Hall"))
			&& Sim.IsWiringBroken(TEXT("Hall"))
			&& Sim.IsSparking(TEXT("Hall"))
			&& Near(Sim.GetEquipmentIntegrity(TEXT("Hall")), Burned));

		TestTrue(TEXT("Service repair clears the harness and restores the equipment"),
			Sim.ApplyServiceRepair(TEXT("Hall"), FPowerGridSimulation::ServiceRepairSeconds)
			&& !Sim.IsWiringBroken(TEXT("Hall"))
			&& !Sim.IsSparking(TEXT("Hall"))
			&& Sim.IsModuleSupplied(TEXT("Shields"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 4.0f)
			&& Near(Sim.GetModuleConsumption(TEXT("Shields")), 25.0f)
			&& Near(Sim.GetEquipmentIntegrity(TEXT("Hall")), 100.0f));
	}

	{
		FPowerGridSimulation Sim;
		Wire(Sim);
		Sim.Tick(4.0f);
		TestTrue(TEXT("Cutting power before ignition kills the spark and keeps the harness"),
			Sim.IsSparking(TEXT("Hall"))
			&& !Sim.IsModuleOnFire(TEXT("Hall"))
			&& Sim.TryToggleModulePower(TEXT("Hall"))
			&& !Sim.IsSparking(TEXT("Hall"))
			&& Sim.IsWiringBroken(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 0.0f));
		Sim.Tick(FPowerGridSimulation::SparkIgniteSeconds);
		TestTrue(TEXT("An unpowered break does not catch fire"), !Sim.IsModuleOnFire(TEXT("Hall"))
			&& Sim.IsWiringBroken(TEXT("Hall")));
		TestTrue(TEXT("Power coming back relights the spark without skipping to fire"),
			Sim.TryToggleModulePower(TEXT("Hall"))
			&& Sim.IsSparking(TEXT("Hall"))
			&& !Sim.IsModuleOnFire(TEXT("Hall")));
	}

	{
		FPowerGridSimulation Sim;
		Wire(Sim);
		Sim.Tick(FPowerGridSimulation::SparkIgniteSeconds);
		const float Burned = Sim.GetEquipmentIntegrity(TEXT("Hall"));
		TestTrue(TEXT("Cutting power leaves the fire and the harness"),
			Sim.TryToggleModulePower(TEXT("Hall"))
			&& !Sim.IsSparking(TEXT("Hall"))
			&& Sim.IsModuleOnFire(TEXT("Hall"))
			&& Sim.IsWiringBroken(TEXT("Hall"))
			&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 0.0f));
		Sim.Tick(1.0f);
		TestTrue(TEXT("Fire keeps eating equipment integrity after the power is cut"),
			Near(Sim.GetEquipmentIntegrity(TEXT("Hall")), Burned - FPowerGridSimulation::ModuleFireIntegrityLossPerSecond));
	}

	{
		FPowerGridSimulation Sim;
		Wire(Sim);
		bool bStillBroken = true;
		for (int32 Step = 0; Step < 7; ++Step)
		{
			bStillBroken = Sim.ApplyServiceRepair(TEXT("Hall"), 1.0f, 0.4f) && Sim.IsWiringBroken(TEXT("Hall"));
		}
		TestTrue(TEXT("A vented compartment has not finished the repair yet"), bStillBroken);
		TestTrue(TEXT("The same repair finishes once the slow steps add up"),
			Sim.ApplyServiceRepair(TEXT("Hall"), 1.0f, 0.4f)
			&& !Sim.IsWiringBroken(TEXT("Hall"))
			&& Sim.IsModuleSupplied(TEXT("Shields")));
	}

	{
		FPowerGridSimulation Sim;
		Sim.Initialize({ Reactor });
		Sim.SetLinks({});
		Sim.SetReactorIntegrity(40.0f);
		TestTrue(TEXT("Service repair raises reactor integrity"),
			Sim.ApplyServiceRepair(TEXT("Reactor"), 1.0f)
			&& Near(Sim.GetReactorIntegrity(), 65.0f)
			&& !Sim.IsWiringBroken(TEXT("Reactor")));
		TestFalse(TEXT("A missing module cannot be extinguished"), Sim.ApplyExtinguish(TEXT("Missing"), 2.0f));
		TestFalse(TEXT("A missing module cannot be serviced"), Sim.ApplyServiceRepair(TEXT("Missing"), 2.0f));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPowerGridPanelPreviewTest,
	"SpaceshipCrew.Power.PanelPreview",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::SmokeFilter)

bool FPowerGridPanelPreviewTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace PowerGridTestPrivate;

	const float Short = FPowerGridSimulation::ShortCircuitDraw;
	const FPowerGridSimulation::FModule Reactor = Module(TEXT("Reactor"), EShipModuleType::Reactor, 50.0f, { Draw(10.0f) });
	const FPowerGridSimulation::FModule Bridge = Module(TEXT("Bridge"), EShipModuleType::Bridge, 10.0f, { Draw(5.0f) });
	const FPowerGridSimulation::FModule Lab = Module(TEXT("Lab"), EShipModuleType::ScienceLab, 8.0f, { Draw(12.0f) });
	const FPowerGridSimulation::FModule Hall = Module(TEXT("Hall"), EShipModuleType::Corridor, 3.0f, { Draw(2.0f) });
	const FPowerGridSimulation::FModule Engine = Module(TEXT("Engine"), EShipModuleType::Engine, 10.0f, { Draw(25.0f) });

	FPowerGridSimulation Sim;
	Sim.Initialize({ Reactor, Bridge, Lab, Hall, Engine });
	Sim.SetLinks({
		Link(TEXT("Reactor"), TEXT("Bridge")),
		Link(TEXT("Reactor"), TEXT("Lab")),
		Link(TEXT("Reactor"), TEXT("Hall")),
		Link(TEXT("Reactor"), TEXT("Engine"))
	});

	const float Pool = Sim.GetCombatPool();
	TestTrue(TEXT("The sample pool is the nominal output minus bridge, lab and corridor"), Near(Pool, 60.0f));

	float Next = -1.0f;
	TestFalse(TEXT("Bridge has no disconnect preview"), Sim.PreviewTogglePool(TEXT("Bridge"), Next));
	TestFalse(TEXT("Reactor has no disconnect preview"), Sim.PreviewTogglePool(TEXT("Reactor"), Next));
	TestFalse(TEXT("A missing module has no preview"), Sim.PreviewTogglePool(TEXT("Missing"), Next));
	TestTrue(TEXT("A refused preview leaves the ship alone"), Sim.IsModulePowered(TEXT("Bridge"))
		&& Sim.IsModulePowered(TEXT("Reactor"))
		&& Sim.GetMode() == FPowerGridSimulation::EMode::Nominal
		&& Near(Sim.GetCombatPool(), Pool)
		&& Near(Sim.GetModuleConsumption(TEXT("Lab")), 20.0f));

	TestTrue(TEXT("Cutting the lab returns its draw to the pool"), Sim.PreviewTogglePool(TEXT("Lab"), Next)
		&& Near(Next, Pool + 20.0f));
	TestTrue(TEXT("Cutting the corridor returns its draw, including nothing extra"), Sim.PreviewTogglePool(TEXT("Hall"), Next)
		&& Near(Next, Pool + 5.0f));
	TestTrue(TEXT("Cutting an engine does not change the pool"), Sim.PreviewTogglePool(TEXT("Engine"), Next)
		&& Near(Next, Pool));
	TestTrue(TEXT("Preview does not click the module"), Sim.IsModulePowered(TEXT("Lab"))
		&& Sim.IsModulePowered(TEXT("Hall"))
		&& Sim.IsModulePowered(TEXT("Engine"))
		&& Near(Sim.GetCombatPool(), Pool)
		&& Sim.GetMode() == FPowerGridSimulation::EMode::Nominal);

	TestTrue(TEXT("The lab is actually cut"), Sim.TryToggleModulePower(TEXT("Lab")));
	TestTrue(TEXT("Turning the lab back on spends the same draw"), Sim.PreviewTogglePool(TEXT("Lab"), Next)
		&& Near(Next, Pool)
		&& Near(Sim.GetCombatPool(), Pool + 20.0f)
		&& !Sim.IsModulePowered(TEXT("Lab")));

	TestTrue(TEXT("A corridor short is accepted"), Sim.SetWiringBroken(TEXT("Hall"), true));
	const float ShortedPool = Sim.GetCombatPool();
	TestTrue(TEXT("The short is in the corridor bill and in the pool"), Sim.IsSparking(TEXT("Hall"))
		&& Near(Sim.GetModuleConsumption(TEXT("Hall")), 5.0f + Short)
		&& Near(ShortedPool, Pool + 20.0f - Short));
	TestTrue(TEXT("Cutting the sparking corridor returns base, equipment and the short"), Sim.PreviewTogglePool(TEXT("Hall"), Next)
		&& Near(Next, ShortedPool + 5.0f + Short));
	TestTrue(TEXT("The preview leaves the spark on"), Sim.IsSparking(TEXT("Hall"))
		&& Sim.IsWiringBroken(TEXT("Hall"))
		&& Sim.IsModulePowered(TEXT("Hall"))
		&& Near(Sim.GetCombatPool(), ShortedPool)
		&& Sim.GetMode() == FPowerGridSimulation::EMode::Nominal);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPowerGridModePreviewTest,
	"SpaceshipCrew.Power.ModePreview",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::SmokeFilter)

bool FPowerGridModePreviewTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace PowerGridTestPrivate;
	using EMode = FPowerGridSimulation::EMode;

	const FPowerGridSimulation::FModule Reactor = Module(TEXT("Reactor"), EShipModuleType::Reactor, 0.0f, {});
	const FPowerGridSimulation::FModule Hall = Module(TEXT("Hall"), EShipModuleType::Corridor, 10.0f, {});

	FPowerGridSimulation Sim;
	Sim.Initialize({ Reactor, Hall });
	Sim.SetLinks({ Link(TEXT("Reactor"), TEXT("Hall")) });
	TestTrue(TEXT("Mode preview starts from a full nominal pool"), FillPool(Sim));

	const float Pool = Sim.GetCombatPool();
	TestTrue(TEXT("The corridor is the only non-combat draw"), Near(Pool, FPowerGridSimulation::NominalOutput - 10.0f));

	FPowerGridSimulation::FModePreview Preview;
	Sim.PreviewMode(EMode::Nominal, Preview);
	TestTrue(TEXT("Preview of the current mode leaves the pool where it is"), Near(Preview.PoolDelta, 0.0f)
		&& Near(Preview.Output, FPowerGridSimulation::NominalOutput)
		&& Sim.GetMode() == EMode::Nominal);

	Sim.PreviewMode(EMode::Boost, Preview);
	const float BoostPool = FPowerGridSimulation::BoostOutput - 10.0f;
	const float BoostHeat = FPowerGridSimulation::BoostHeatPerSecond
		- (BoostPool - Pool) * FPowerGridSimulation::UnallocatedCoolPerUnitPerSecond;
	TestTrue(TEXT("Boost preview adds its extra output to the captain pool"), Near(Preview.Output, FPowerGridSimulation::BoostOutput)
		&& Near(Preview.Pool, BoostPool)
		&& Near(Preview.PoolDelta, BoostPool - Pool)
		&& Near(Preview.HeatPerSecond, BoostHeat));

	FPowerGridSimulation::FModePreview OverloadPreview;
	Sim.PreviewMode(EMode::Overload, OverloadPreview);
	const float OverloadPool = FPowerGridSimulation::OverloadOutput - 10.0f;
	const float OverloadHeat = FPowerGridSimulation::OverloadHeatPerSecond
		- (OverloadPool - Pool) * FPowerGridSimulation::UnallocatedCoolPerUnitPerSecond;
	TestTrue(TEXT("Overload preview raises the pool further and heats faster than boost"), Near(OverloadPreview.Pool, OverloadPool)
		&& Near(OverloadPreview.PoolDelta, OverloadPool - Pool)
		&& Near(OverloadPreview.HeatPerSecond, OverloadHeat)
		&& OverloadPreview.HeatPerSecond > Preview.HeatPerSecond);

	Sim.PreviewMode(EMode::Idle, Preview);
	TestTrue(TEXT("Idle preview returns output to the captain and cools"), Near(Preview.Output, FPowerGridSimulation::IdleOutput)
		&& Near(Preview.Pool, FPowerGridSimulation::IdleOutput - 10.0f)
		&& Near(Preview.PoolDelta, (FPowerGridSimulation::IdleOutput - 10.0f) - Pool)
		&& Near(Preview.HeatPerSecond, -FPowerGridSimulation::IdleCoolPerSecond));

	Sim.PreviewMode(EMode::Shutdown, Preview);
	TestTrue(TEXT("Shutdown preview drops the pool to zero and dumps heat"), Near(Preview.Output, 0.0f)
		&& Near(Preview.Pool, 0.0f)
		&& Near(Preview.PoolDelta, -Pool)
		&& Near(Preview.HeatPerSecond, -FPowerGridSimulation::ShutdownCoolPerSecond));

	TestTrue(TEXT("A mode preview does not switch the reactor or ignite it"), Sim.GetMode() == EMode::Nominal
		&& !Sim.IsReactorOnFire()
		&& Near(Sim.GetCombatPool(), Pool)
		&& Near(Sim.GetHeat(), 0.0f));

	Sim.SetReactorIntegrity(50.0f);
	Sim.PreviewMode(EMode::Overload, Preview);
	TestTrue(TEXT("Previewing overload on a weakened reactor does not start the fire"), !Sim.IsReactorOnFire()
		&& Sim.GetMode() == EMode::Nominal
		&& Preview.PoolDelta > 0.0f);
	Sim.SetMode(EMode::Overload);
	TestTrue(TEXT("The same overload, once chosen, ignites and stops the reactor"), Sim.IsReactorOnFire()
		&& Sim.IsScrammed()
		&& Sim.GetMode() == EMode::Shutdown
		&& Near(Sim.GetReactorOutput(), 0.0f));

	return true;
}

#endif
