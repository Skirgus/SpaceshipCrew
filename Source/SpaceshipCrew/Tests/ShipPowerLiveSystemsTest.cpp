// Автотест: снятый или отрезанный модуль глушит откачку и оставляет только дежурный свет.
// Сосед за кликом остаётся запитан. Дверь панели смотрит на тот же признак.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ShipBuilder/ShipBuilderDraftTypes.h"
#include "ShipModule/ShipModuleCatalog.h"
#include "ShipModule/ShipModuleDefinition.h"
#include "ShipModule/ShipOxygenSubsystem.h"
#include "ShipModule/ShipPowerSubsystem.h"

namespace ShipPowerLiveSystemsTestPrivate
{
	struct FTestWorld
	{
		UWorld* World = nullptr;

		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ShipPowerLiveSystemsTest"));
			if (World)
			{
				World->AddToRoot();
			}
		}

		~FTestWorld()
		{
			if (World)
			{
				World->RemoveFromRoot();
				World->DestroyWorld(false);
				World = nullptr;
			}
		}
	};

	static UShipModuleDefinition* MakeModule(
		UShipModuleCatalog* Catalog,
		const FName ModuleId,
		const EShipModuleType Type,
		const float BaseDraw,
		const bool bHasInterior)
	{
		UShipModuleDefinition* Definition = NewObject<UShipModuleDefinition>(Catalog);
		Definition->ModuleId = ModuleId;
		Definition->ModuleType = Type;
		Definition->DisplayName = FText::FromName(ModuleId);
		Definition->Mass = 100.0f;
		Definition->bHasInterior = bHasInterior;
		Definition->PowerBaseDraw = BaseDraw;
		Catalog->RegisterDefinitionForAutomation(Definition);
		return Definition;
	}

	static FShipBuilderPlacedModule Place(
		const TCHAR* InstanceId,
		const FName ModuleId,
		const FIntVector& GridPos)
	{
		FShipBuilderPlacedModule Placed;
		Placed.InstanceId = FName(InstanceId);
		Placed.ModuleId = ModuleId;
		Placed.GridPos = GridPos;
		return Placed;
	}

	static FShipBuilderDraftConnection Connect(const TCHAR* ModuleA, const TCHAR* ModuleB)
	{
		FShipBuilderDraftConnection Connection;
		Connection.ModuleAInstanceId = FName(ModuleA);
		Connection.ModuleBInstanceId = FName(ModuleB);
		Connection.ModuleASocketName = FName(TEXT("Front_X0_Y0_Z0"));
		Connection.ModuleBSocketName = FName(TEXT("Back_X0_Y0_Z0"));
		return Connection;
	}

	static bool LightingIs(
		const UShipPowerSubsystem& Power,
		const TCHAR* InstanceId,
		const bool bWantMain,
		const bool bWantEmergency)
	{
		bool bMain = false;
		bool bEmergency = false;
		const bool bHasLamps = Power.GetCompartmentLighting(FName(InstanceId), bMain, bEmergency);
		return bHasLamps && bMain == bWantMain && bEmergency == bWantEmergency;
	}

	static float ModuleOxygen(const UShipOxygenSubsystem& Oxygen, const TCHAR* InstanceId)
	{
		TArray<FShipOxygenModuleView> Modules;
		Oxygen.GetSchematic(Modules);
		const FName Id(InstanceId);
		const FShipOxygenModuleView* View = Modules.FindByPredicate(
			[Id](const FShipOxygenModuleView& Module)
			{
				return Module.InstanceId == Id;
			});
		return View ? View->Oxygen : -1.0f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShipPowerLiveSystemsTest,
	"SpaceshipCrew.Power.DoorsPumpLights",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FShipPowerLiveSystemsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace ShipPowerLiveSystemsTestPrivate;

	FTestWorld TestWorld;
	UWorld* World = TestWorld.World;
	if (!TestNotNull(TEXT("Game world"), World))
	{
		return false;
	}

	UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>();
	UShipOxygenSubsystem* Oxygen = World->GetSubsystem<UShipOxygenSubsystem>();
	if (!TestNotNull(TEXT("Power subsystem"), Power) || !TestNotNull(TEXT("Oxygen subsystem"), Oxygen))
	{
		return false;
	}

	TestTrue(TEXT("Unbound ship does not lock doors or pumping"), Power->CanModuleRunLocalSystems(TEXT("Hall")));

	UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage());
	UShipModuleCatalog* Catalog = NewObject<UShipModuleCatalog>(GameInstance);
	MakeModule(Catalog, TEXT("LiveReactor"), EShipModuleType::Reactor, 0.0f, true);
	MakeModule(Catalog, TEXT("LiveHall"), EShipModuleType::Corridor, 4.0f, true);
	MakeModule(Catalog, TEXT("LiveCabin"), EShipModuleType::PassengerCabin, 4.0f, true);
	MakeModule(Catalog, TEXT("LiveTank"), EShipModuleType::OxygenTank, 2.0f, false);

	FShipBuilderDraftConfig Draft;
	Draft.PlacedModules = {
		Place(TEXT("Reactor"), TEXT("LiveReactor"), FIntVector(0, 0, 0)),
		Place(TEXT("Hall"), TEXT("LiveHall"), FIntVector(1, 0, 0)),
		Place(TEXT("Cabin"), TEXT("LiveCabin"), FIntVector(2, 0, 0)),
		Place(TEXT("Tank"), TEXT("LiveTank"), FIntVector(1, 0, 1)),
	};
	Draft.Connections = {
		Connect(TEXT("Reactor"), TEXT("Hall")),
		Connect(TEXT("Hall"), TEXT("Cabin")),
		Connect(TEXT("Hall"), TEXT("Tank")),
	};

	Power->BindShip(Draft, *Catalog, nullptr);
	TestTrue(TEXT("Supplied interiors burn the main lamps"),
		LightingIs(*Power, TEXT("Reactor"), true, false)
		&& LightingIs(*Power, TEXT("Hall"), true, false)
		&& LightingIs(*Power, TEXT("Cabin"), true, false));

	bool bTankMain = true;
	bool bTankEmergency = true;
	TestFalse(TEXT("A module without volume has no lamps"),
		Power->GetCompartmentLighting(TEXT("Tank"), bTankMain, bTankEmergency));
	TestFalse(TEXT("A volumeless module does not report a main lamp"), bTankMain);
	TestFalse(TEXT("A volumeless module does not report an emergency lamp"), bTankEmergency);

	TestTrue(TEXT("Clicking the corridor off leaves the cabin behind it running"),
		Power->TryToggleModulePower(TEXT("Hall"))
		&& !Power->CanModuleRunLocalSystems(TEXT("Hall"))
		&& Power->CanModuleRunLocalSystems(TEXT("Cabin"))
		&& Power->CanModuleRunLocalSystems(TEXT("Reactor"))
		&& LightingIs(*Power, TEXT("Hall"), false, true)
		&& LightingIs(*Power, TEXT("Cabin"), true, false)
		&& LightingIs(*Power, TEXT("Reactor"), true, false));

	TestTrue(TEXT("Turning the corridor back on restores its main light"),
		Power->TryToggleModulePower(TEXT("Hall"))
		&& Power->CanModuleRunLocalSystems(TEXT("Hall"))
		&& LightingIs(*Power, TEXT("Hall"), true, false));

	TestTrue(TEXT("A break feeds the torn corridor and cuts the cabin past it"),
		Power->SetWiringBroken(TEXT("Hall"), true)
		&& Power->IsSparking(TEXT("Hall"))
		&& Power->CanModuleRunLocalSystems(TEXT("Hall"))
		&& !Power->CanModuleRunLocalSystems(TEXT("Cabin"))
		&& LightingIs(*Power, TEXT("Hall"), true, false)
		&& LightingIs(*Power, TEXT("Cabin"), false, true)
		&& LightingIs(*Power, TEXT("Reactor"), true, false));

	TestTrue(TEXT("Cutting power on the torn corridor kills the spark and leaves the emergency lamp"),
		Power->TryToggleModulePower(TEXT("Hall"))
		&& !Power->IsSparking(TEXT("Hall"))
		&& Power->IsWiringBroken(TEXT("Hall"))
		&& !Power->CanModuleRunLocalSystems(TEXT("Hall"))
		&& LightingIs(*Power, TEXT("Hall"), false, true)
		&& LightingIs(*Power, TEXT("Cabin"), false, true));

	UShipModuleCatalog* PumpCatalog = NewObject<UShipModuleCatalog>(GameInstance);
	MakeModule(PumpCatalog, TEXT("PumpReactor"), EShipModuleType::Reactor, 0.0f, false);
	MakeModule(PumpCatalog, TEXT("PumpHall"), EShipModuleType::Corridor, 4.0f, true);
	UShipModuleDefinition* PumpTank = MakeModule(
		PumpCatalog, TEXT("PumpTank"), EShipModuleType::OxygenTank, 0.0f, false);
	PumpTank->OxygenCapacity = 1000.0f;

	FShipBuilderDraftConfig PumpDraft;
	PumpDraft.PlacedModules = {
		Place(TEXT("Reactor"), TEXT("PumpReactor"), FIntVector(0, 0, 0)),
		Place(TEXT("Hall"), TEXT("PumpHall"), FIntVector(1, 0, 0)),
		Place(TEXT("Tank"), TEXT("PumpTank"), FIntVector(1, 0, 1)),
	};
	PumpDraft.Connections = {
		Connect(TEXT("Reactor"), TEXT("Hall")),
		Connect(TEXT("Hall"), TEXT("Tank")),
	};

	Power->BindShip(PumpDraft, *PumpCatalog, nullptr);
	Oxygen->BindShip(PumpDraft, *PumpCatalog, nullptr);
	const float Before = ModuleOxygen(*Oxygen, TEXT("Hall"));
	TestTrue(TEXT("A supplied isolated room can be pumped"),
		Before > 1.0f && Oxygen->TryTogglePump(TEXT("Hall")) && ModuleOxygen(*Oxygen, TEXT("Hall")) < Before);

	const float AfterPump = ModuleOxygen(*Oxygen, TEXT("Hall"));
	TestTrue(TEXT("An unpowered room does not pump"),
		Power->TryToggleModulePower(TEXT("Hall"))
		&& !Power->CanModuleRunLocalSystems(TEXT("Hall"))
		&& !Oxygen->TryTogglePump(TEXT("Hall"))
		&& FMath::IsNearlyEqual(ModuleOxygen(*Oxygen, TEXT("Hall")), AfterPump, 0.02f));

	TestTrue(TEXT("Powering the room lets the pump run again"),
		Power->TryToggleModulePower(TEXT("Hall"))
		&& Power->CanModuleRunLocalSystems(TEXT("Hall"))
		&& Oxygen->TryTogglePump(TEXT("Hall"))
		&& ModuleOxygen(*Oxygen, TEXT("Hall")) > AfterPump + 1.0f);

	FShipBuilderDraftConfig CutDraft = PumpDraft;
	CutDraft.PlacedModules.Add(Place(TEXT("Cabin"), TEXT("PumpHall"), FIntVector(2, 0, 0)));
	CutDraft.Connections.Add(Connect(TEXT("Hall"), TEXT("Cabin")));
	Power->BindShip(CutDraft, *PumpCatalog, nullptr);
	TestTrue(TEXT("A module past a break cannot run its local systems"),
		Power->SetWiringBroken(TEXT("Hall"), true)
		&& Power->CanModuleRunLocalSystems(TEXT("Hall"))
		&& !Power->CanModuleRunLocalSystems(TEXT("Cabin"))
		&& LightingIs(*Power, TEXT("Hall"), true, false)
		&& LightingIs(*Power, TEXT("Cabin"), false, true));

	return true;
}

#endif
