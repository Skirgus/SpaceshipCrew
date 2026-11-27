#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ShipModule/OxygenAtmosphere.h"

namespace OxygenAtmosphereTestPrivate
{
	static bool Near(const float A, const float B)
	{
		return FMath::IsNearlyEqual(A, B, 0.02f);
	}

	static FOxygenAtmosphereSimulation MakeTwoRoomShip(const bool bDoorOpen)
	{
		FOxygenAtmosphereSimulation::FRoom RoomA;
		RoomA.Id = TEXT("A");
		RoomA.Volume = 1.0f;
		FOxygenAtmosphereSimulation::FRoom RoomB;
		RoomB.Id = TEXT("B");
		RoomB.Volume = 1.0f;

		FOxygenAtmosphereSimulation::FLink Link;
		Link.ModuleA = TEXT("A");
		Link.ModuleB = TEXT("B");
		Link.bOpen = bDoorOpen;

		FOxygenAtmosphereSimulation Sim;
		Sim.Initialize({ RoomA, RoomB }, { Link }, 100.0f, 1.0f);
		return Sim;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FOxygenAtmosphereSimulationTest,
	"SpaceshipCrew.Oxygen.Atmosphere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::SmokeFilter)

bool FOxygenAtmosphereSimulationTest::RunTest(const FString& Parameters)
{
	using namespace OxygenAtmosphereTestPrivate;

	{
		FOxygenAtmosphereSimulation Sim = MakeTwoRoomShip(true);
		const FOxygenAtmosphereSimulation::FRoom* RoomA = Sim.FindRoom(TEXT("A"));
		const FOxygenAtmosphereSimulation::FRoom* RoomB = Sim.FindRoom(TEXT("B"));
		TestTrue(TEXT("Open ship splits the air by volume and keeps a tank reserve"), RoomA && RoomB
			&& Near(RoomA->Oxygen, 50.0f) && Near(RoomB->Oxygen, 50.0f)
			&& Near(Sim.GetTankStored(), 100.0f) && Near(Sim.GetTankCapacity(), 200.0f));

		Sim.SetCrewCount(TEXT("A"), 1);
		Sim.Tick(10.0f);
		RoomA = Sim.FindRoom(TEXT("A"));
		RoomB = Sim.FindRoom(TEXT("B"));
		TestTrue(TEXT("Crew drains the tank reserve before the rooms"), RoomA && RoomB
			&& Near(RoomA->Oxygen, 50.0f) && Near(RoomB->Oxygen, 50.0f)
			&& Near(Sim.GetTankStored(), 90.0f));
		TestTrue(TEXT("Time remaining includes the tank reserve"), Near(Sim.GetSecondsRemaining(TEXT("B")), 190.0f));

		for (int32 Step = 0; Step < 180; ++Step)
		{
			Sim.Tick(1.0f / 60.0f);
		}
		RoomA = Sim.FindRoom(TEXT("A"));
		RoomB = Sim.FindRoom(TEXT("B"));
		TestTrue(TEXT("Frame-sized breaths refill the rooms from the tank"), RoomA && RoomB
			&& Near(RoomA->Oxygen, 50.0f) && Near(RoomB->Oxygen, 50.0f)
			&& Near(Sim.GetTankStored(), 87.0f));

		float ZoneOxygen = 0.0f;
		float ZoneRate = 0.0f;
		float ZoneNominal = 0.0f;
		int32 ZoneCrew = 0;
		Sim.GetZone(TEXT("B"), ZoneOxygen, ZoneRate, ZoneCrew, ZoneNominal);
		TestTrue(TEXT("Zone status is the whole open ship"), Near(ZoneOxygen, 100.0f) && Near(ZoneRate, 1.0f)
			&& Near(ZoneNominal, 100.0f) && ZoneCrew == 1);
	}

	{
		FOxygenAtmosphereSimulation Sim = MakeTwoRoomShip(true);
		Sim.SetLinkOpen(TEXT("A"), TEXT("B"), false);
		Sim.SetCrewCount(TEXT("A"), 1);
		Sim.Tick(10.0f);
		const FOxygenAtmosphereSimulation::FRoom* RoomA = Sim.FindRoom(TEXT("A"));
		const FOxygenAtmosphereSimulation::FRoom* RoomB = Sim.FindRoom(TEXT("B"));
		TestTrue(TEXT("Closed door keeps both rooms while the tank pays"), RoomA && RoomB
			&& Near(RoomA->Oxygen, 50.0f) && Near(RoomB->Oxygen, 50.0f)
			&& Near(Sim.GetTankStored(), 90.0f));
		TestTrue(TEXT("Closed rooms are isolated"), Sim.IsIsolated(TEXT("A")) && Sim.IsIsolated(TEXT("B")));
		Sim.Tick(90.0f);
		Sim.Tick(10.0f);
		RoomA = Sim.FindRoom(TEXT("A"));
		RoomB = Sim.FindRoom(TEXT("B"));
		TestTrue(TEXT("After the reserve is gone only the occupied room drops"), RoomA && RoomB
			&& Near(RoomA->Oxygen, 40.0f) && Near(RoomB->Oxygen, 50.0f)
			&& Near(Sim.GetTankStored(), 0.0f));
	}

	{
		FOxygenAtmosphereSimulation Sim = MakeTwoRoomShip(true);
		TestFalse(TEXT("Open door blocks pumping"), Sim.TryTogglePump(TEXT("A")));
		Sim.SetLinkOpen(TEXT("A"), TEXT("B"), false);

		TestTrue(TEXT("Pump out fills the tank"), Sim.TryTogglePump(TEXT("A")));
		const FOxygenAtmosphereSimulation::FRoom* RoomA = Sim.FindRoom(TEXT("A"));
		const FOxygenAtmosphereSimulation::FRoom* RoomB = Sim.FindRoom(TEXT("B"));
		TestTrue(TEXT("Pumped room is empty and marked"), RoomA && RoomA->bPumpedOut && Near(RoomA->Oxygen, 0.0f));
		TestTrue(TEXT("Neighbor keeps its air"), RoomB && Near(RoomB->Oxygen, 50.0f));
		TestTrue(TEXT("Tank holds the reserve plus the pumped air"), Near(Sim.GetTankStored(), 150.0f));
		TestTrue(TEXT("Empty tank volume accepted the room"), Sim.GetTankStored() <= Sim.GetTankCapacity() + 0.02f);

		TestTrue(TEXT("Pump in returns air"), Sim.TryTogglePump(TEXT("A")));
		RoomA = Sim.FindRoom(TEXT("A"));
		TestTrue(TEXT("Room is refilled to its nominal share"), RoomA && !RoomA->bPumpedOut && Near(RoomA->Oxygen, 50.0f));
		TestTrue(TEXT("Reserve remains after the room is refilled"), Near(Sim.GetTankStored(), 100.0f));
	}

	{
		FOxygenAtmosphereSimulation Sim = MakeTwoRoomShip(false);
		TestTrue(TEXT("Pump before mix"), Sim.TryTogglePump(TEXT("A")));
		Sim.SetLinkOpen(TEXT("A"), TEXT("B"), true);
		const FOxygenAtmosphereSimulation::FRoom* RoomA = Sim.FindRoom(TEXT("A"));
		const FOxygenAtmosphereSimulation::FRoom* RoomB = Sim.FindRoom(TEXT("B"));
		TestTrue(TEXT("Opening a door floods the pumped room"), RoomA && RoomB
			&& !RoomA->bPumpedOut && Near(RoomA->Oxygen, 25.0f) && Near(RoomB->Oxygen, 25.0f));
	}

	{
		FOxygenAtmosphereSimulation Sim = MakeTwoRoomShip(true);
		Sim.SetBreachDrain(TEXT("A"), 10.0f);
		Sim.Tick(1.0f);
		const FOxygenAtmosphereSimulation::FRoom* RoomA = Sim.FindRoom(TEXT("A"));
		const FOxygenAtmosphereSimulation::FRoom* RoomB = Sim.FindRoom(TEXT("B"));
		TestTrue(TEXT("An open breach is paid by the tank"), RoomA && RoomB
			&& Near(RoomA->Oxygen, 50.0f) && Near(RoomB->Oxygen, 50.0f)
			&& Near(Sim.GetTankStored(), 90.0f));

		Sim.SetLinkOpen(TEXT("A"), TEXT("B"), false);
		Sim.Tick(1.0f);
		RoomA = Sim.FindRoom(TEXT("A"));
		RoomB = Sim.FindRoom(TEXT("B"));
		TestTrue(TEXT("A closed door keeps the leak inside the breached room"), RoomA && RoomB
			&& Near(RoomA->Oxygen, 40.0f) && Near(RoomB->Oxygen, 50.0f)
			&& Near(Sim.GetTankStored(), 90.0f));
	}

	{
		FOxygenAtmosphereSimulation::FRoom Room;
		Room.Id = TEXT("Bay");
		Room.Volume = 1.0f;
		FOxygenAtmosphereSimulation Sim;
		Sim.Initialize({ Room }, {}, 10.0f, 1.0f);
		Sim.SetExtraDrain(TEXT("Bay"), 2.0f);
		Sim.Tick(3.0f);
		const FOxygenAtmosphereSimulation::FRoom* Bay = Sim.FindRoom(TEXT("Bay"));
		TestTrue(TEXT("Fire drains the tank reserve before the room"), Bay
			&& Near(Bay->Oxygen, 10.0f) && Near(Sim.GetTankStored(), 4.0f));
		Sim.Tick(2.0f);
		Sim.Tick(1.0f);
		Bay = Sim.FindRoom(TEXT("Bay"));
		TestTrue(TEXT("Fire reaches the room after the reserve is gone"), Bay
			&& Near(Bay->Oxygen, 8.0f) && Near(Sim.GetTankStored(), 0.0f));
	}

	return true;
}

#endif
