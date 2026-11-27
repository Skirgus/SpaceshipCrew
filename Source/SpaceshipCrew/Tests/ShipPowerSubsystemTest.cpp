// Автотест: UShipPowerSubsystem на чертеже. Щиты без угрозы пробоину не ставят.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Crew/ModuleDamage.h"
#include "Crew/OxygenReadoutPanel.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ShipBuilder/ShipBuilderDraftTypes.h"
#include "ShipBuilder/ShipBuilderParameterEvaluator.h"
#include "ShipModule/DoorControlPanel.h"
#include "ShipModule/ShipModuleCatalog.h"
#include "ShipModule/ShipModuleDefinition.h"
#include "ShipModule/ShipModuleVisualOverride.h"
#include "ShipModule/ShipPowerSubsystem.h"

namespace ShipPowerSubsystemTestPrivate
{
	static bool Near(const float A, const float B)
	{
		return FMath::IsNearlyEqual(A, B, 0.02f);
	}

	struct FRestorePowerDraw
	{
		AUsableEquipment* Defaults = nullptr;
		float Previous = 0.0f;

		FRestorePowerDraw(UClass* Class, const float Draw)
		{
			Defaults = Class ? Cast<AUsableEquipment>(Class->GetDefaultObject()) : nullptr;
			if (Defaults)
			{
				Previous = Defaults->PowerDraw;
				Defaults->PowerDraw = Draw;
			}
		}

		~FRestorePowerDraw()
		{
			if (Defaults)
			{
				Defaults->PowerDraw = Previous;
			}
		}
	};

	struct FTestWorld
	{
		UWorld* World = nullptr;

		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ShipPowerSubsystemTest"));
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

	static UShipModuleCatalog* MakeCatalog()
	{
		UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage());
		return NewObject<UShipModuleCatalog>(GameInstance);
	}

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

	static void AddEquipment(UShipModuleDefinition* Definition, UClass* EquipmentClass)
	{
		UShipModuleVisualOverride* Visual = const_cast<UShipModuleVisualOverride*>(Definition->GetVisualOverride());
		if (!Visual)
		{
			Visual = NewObject<UShipModuleVisualOverride>(Definition);
			Definition->VisualOverride = Visual;
		}

		FShipModuleEquipmentPlacement Placement;
		Placement.EquipmentClass = EquipmentClass;
		Visual->EquipmentPlacements.Add(Placement);
	}

	static FShipBuilderPlacedModule Place(const TCHAR* InstanceId, const FName ModuleId)
	{
		FShipBuilderPlacedModule Placed;
		Placed.InstanceId = FName(InstanceId);
		Placed.ModuleId = ModuleId;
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

	static const FShipPowerModuleView* FindView(const TArray<FShipPowerModuleView>& Views, const TCHAR* InstanceId)
	{
		const FName Id(InstanceId);
		return Views.FindByPredicate([Id](const FShipPowerModuleView& View)
		{
			return View.InstanceId == Id;
		});
	}

	static double BuilderReactorOutput(const FShipBuilderDraftConfig& Draft, const UShipModuleCatalog& Catalog)
	{
		FShipBuilderParameterSnapshot Snapshot;
		FShipBuilderParameterEvaluator::ComputeSnapshot(Draft, Catalog, Snapshot);
		for (const FShipBuilderParameterEntry& Entry : Snapshot.Entries)
		{
			if (Entry.Id == ShipBuilderParameterIds::ReactorOutput)
			{
				return Entry.Value;
			}
		}
		return -1.0;
	}

	static int32 CountHullBreaches(UWorld* World)
	{
		int32 Count = 0;
		for (TActorIterator<AHullBreach> It(World); It; ++It)
		{
			++Count;
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShipPowerSubsystemTest,
	"SpaceshipCrew.Power.Subsystem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FShipPowerSubsystemTest::RunTest(const FString& Parameters)
{
	using namespace ShipPowerSubsystemTestPrivate;
	using EMode = FPowerGridSimulation::EMode;

	FRestorePowerDraw DoorDraw(ADoorControlPanel::StaticClass(), 6.0f);
	FRestorePowerDraw OxygenDraw(AOxygenReadoutPanel::StaticClass(), 9.0f);
	TestNotNull(TEXT("Door panel defaults"), DoorDraw.Defaults);
	TestNotNull(TEXT("Oxygen panel defaults"), OxygenDraw.Defaults);

	FTestWorld TestWorld;
	UWorld* World = TestWorld.World;
	if (!TestNotNull(TEXT("Game world"), World))
	{
		return false;
	}

	UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>();
	if (!TestNotNull(TEXT("Power subsystem"), Power))
	{
		return false;
	}

	UShipModuleCatalog* Catalog = MakeCatalog();
	MakeModule(Catalog, TEXT("PwrReactor"), EShipModuleType::Reactor, 7.0f, true);
	UShipModuleDefinition* Hall = MakeModule(Catalog, TEXT("PwrHall"), EShipModuleType::Corridor, 4.0f, true);
	MakeModule(Catalog, TEXT("PwrTank"), EShipModuleType::OxygenTank, 3.0f, false);
	MakeModule(Catalog, TEXT("PwrShields"), EShipModuleType::ShieldGenerator, 25.0f, false);
	MakeModule(Catalog, TEXT("PwrEngine"), EShipModuleType::Engine, 10.0f, false);
	AddEquipment(Hall, ADoorControlPanel::StaticClass());
	AddEquipment(Hall, AOxygenReadoutPanel::StaticClass());

	FShipBuilderDraftConfig Draft;
	Draft.PlacedModules = {
		Place(TEXT("Reactor"), TEXT("PwrReactor")),
		Place(TEXT("Hall"), TEXT("PwrHall")),
		Place(TEXT("Tank"), TEXT("PwrTank")),
		Place(TEXT("Shields"), TEXT("PwrShields")),
		Place(TEXT("Engine"), TEXT("PwrEngine")),
	};
	Draft.Connections = {
		Connect(TEXT("Reactor"), TEXT("Hall")),
		Connect(TEXT("Hall"), TEXT("Tank")),
		Connect(TEXT("Hall"), TEXT("Shields")),
		Connect(TEXT("Hall"), TEXT("Engine")),
	};

	Power->BindShip(Draft, *Catalog, nullptr);
	TestTrue(TEXT("Loaded ship is bound"), Power->IsBound());

	const double BuilderStub = BuilderReactorOutput(Draft, *Catalog);
	TestTrue(TEXT("Builder still reports 100 when a reactor is placed"), FMath::IsNearlyEqual(BuilderStub, 100.0));
	TestTrue(TEXT("Nominal flight output is the simulation ceiling"), Near(Power->GetReactorOutput(), FPowerGridSimulation::NominalOutput));

	Power->SetMode(EMode::Idle);
	TestTrue(TEXT("Flight does not substitute the builder stub of 100"),
		Near(Power->GetReactorOutput(), FPowerGridSimulation::IdleOutput)
		&& !Near(Power->GetReactorOutput(), static_cast<float>(BuilderStub)));

	Power->SetMode(EMode::Nominal);
	Power->SetReactorIntegrity(35.0f);
	const float Sagged = FPowerGridSimulation::NominalOutput * ((100.0f - 65.0f) / 70.0f);
	TestTrue(TEXT("Past 30% breakdown flight output sags with the reactor"), Near(Power->GetReactorOutput(), Sagged));
	Power->SetReactorIntegrity(100.0f);

	TArray<FShipPowerModuleView> Views;
	Power->GetModules(Views);
	TestEqual(TEXT("Every placed module is readable"), Views.Num(), 5);

	const FShipPowerModuleView* ReactorView = FindView(Views, TEXT("Reactor"));
	const FShipPowerModuleView* HallView = FindView(Views, TEXT("Hall"));
	const FShipPowerModuleView* TankView = FindView(Views, TEXT("Tank"));
	const FShipPowerModuleView* ShieldView = FindView(Views, TEXT("Shields"));
	const FShipPowerModuleView* EngineView = FindView(Views, TEXT("Engine"));
	TestNotNull(TEXT("Reactor view"), ReactorView);
	TestNotNull(TEXT("Hall view"), HallView);
	TestNotNull(TEXT("Tank view"), TankView);
	TestNotNull(TEXT("Shield view"), ShieldView);
	TestNotNull(TEXT("Engine view"), EngineView);
	if (!ReactorView || !HallView || !TankView || !ShieldView || !EngineView)
	{
		return false;
	}

	TestTrue(TEXT("Reactor consumption is visible and is not subtracted as a consumer"),
		Near(ReactorView->Consumption, 7.0f)
		&& Near(Power->GetModuleConsumption(TEXT("Reactor")), 7.0f)
		&& Near(Power->GetCombatPool(), 100.0f - (19.0f + 3.0f)));
	TestTrue(TEXT("Corridor consumption is base plus both instruments"), Near(HallView->Consumption, 19.0f));
	TestTrue(TEXT("A module without volume is on the grid"), !TankView->bHasInterior && Near(TankView->Consumption, 3.0f));
	TestTrue(TEXT("Shield generator without volume draws its base"), !ShieldView->bHasInterior && Near(ShieldView->Consumption, 25.0f));
	TestTrue(TEXT("Engine without volume draws its base"), !EngineView->bHasInterior && Near(EngineView->Consumption, 10.0f));

	TestTrue(TEXT("Cutting the corridor does not unpower the tank behind it"),
		Power->TryToggleModulePower(TEXT("Hall"))
		&& Near(Power->GetModuleConsumption(TEXT("Hall")), 0.0f)
		&& Power->IsModuleSupplied(TEXT("Tank"))
		&& Near(Power->GetModuleConsumption(TEXT("Tank")), 3.0f)
		&& Power->IsModuleSupplied(TEXT("Shields")));
	TestTrue(TEXT("Turning the corridor back on restores its draw"),
		Power->TryToggleModulePower(TEXT("Hall")) && Near(Power->GetModuleConsumption(TEXT("Hall")), 19.0f));

	TestTrue(TEXT("A break in the corridor cuts the tank and adds a short"),
		Power->SetWiringBroken(TEXT("Hall"), true)
		&& Near(Power->GetModuleConsumption(TEXT("Hall")), 19.0f + FPowerGridSimulation::ShortCircuitDraw)
		&& !Power->IsModuleSupplied(TEXT("Tank"))
		&& Near(Power->GetModuleConsumption(TEXT("Tank")), 0.0f)
		&& Power->IsModuleSupplied(TEXT("Reactor")));
	TestTrue(TEXT("Repairing the break feeds the tank again"),
		Power->SetWiringBroken(TEXT("Hall"), false)
		&& Power->IsModuleSupplied(TEXT("Tank"))
		&& Near(Power->GetCombatPool(), 78.0f));

	FPowerGridSimulation::FModePreview ModePreview;
	TestTrue(TEXT("The reactor panel preview adds boost output without leaving nominal"),
		Power->PreviewMode(EMode::Boost, ModePreview)
		&& Power->GetMode() == EMode::Nominal
		&& Near(ModePreview.PoolDelta, FPowerGridSimulation::BoostOutput - FPowerGridSimulation::NominalOutput)
		&& Near(Power->GetCombatPool(), 78.0f));

	FShipBuilderDraftConfig NoReactor = Draft;
	NoReactor.PlacedModules.RemoveAt(0);
	NoReactor.Connections.RemoveAt(0);
	Power->BindShip(NoReactor, *Catalog, nullptr);
	TestTrue(TEXT("A loaded ship without a reactor has no flight output"),
		Power->IsBound()
		&& Near(Power->GetReactorOutput(), 0.0f)
		&& Near(Power->GetCombatPool(), 0.0f)
		&& Near(Power->GetModuleConsumption(TEXT("Hall")), 0.0f));
	TestFalse(TEXT("A ship without a reactor has no mode preview"), Power->PreviewMode(EMode::Boost, ModePreview));
	TestTrue(TEXT("Builder stub is also zero without a reactor"),
		FMath::IsNearlyEqual(BuilderReactorOutput(NoReactor, *Catalog), 0.0));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShipPowerShieldsDoNotBreachTest,
	"SpaceshipCrew.Power.ShieldsDoNotBreach",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FShipPowerShieldsDoNotBreachTest::RunTest(const FString& Parameters)
{
	using namespace ShipPowerSubsystemTestPrivate;
	using EChannel = FPowerGridSimulation::EChannel;

	FTestWorld TestWorld;
	UWorld* World = TestWorld.World;
	if (!TestNotNull(TEXT("Game world"), World))
	{
		return false;
	}

	UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>();
	if (!TestNotNull(TEXT("Power subsystem"), Power))
	{
		return false;
	}

	UShipModuleCatalog* Catalog = MakeCatalog();
	MakeModule(Catalog, TEXT("PwrReactor"), EShipModuleType::Reactor, 0.0f, true);
	MakeModule(Catalog, TEXT("PwrHall"), EShipModuleType::Corridor, 4.0f, true);
	MakeModule(Catalog, TEXT("PwrShields"), EShipModuleType::ShieldGenerator, 25.0f, false);
	MakeModule(Catalog, TEXT("PwrEngine"), EShipModuleType::Engine, 10.0f, false);

	FShipBuilderDraftConfig Draft;
	Draft.PlacedModules = {
		Place(TEXT("Reactor"), TEXT("PwrReactor")),
		Place(TEXT("Hall"), TEXT("PwrHall")),
		Place(TEXT("Shields"), TEXT("PwrShields")),
		Place(TEXT("Engine"), TEXT("PwrEngine")),
	};
	Draft.Connections = {
		Connect(TEXT("Reactor"), TEXT("Hall")),
		Connect(TEXT("Hall"), TEXT("Shields")),
		Connect(TEXT("Shields"), TEXT("Engine")),
	};

	Power->BindShip(Draft, *Catalog, nullptr);
	TestEqual(TEXT("World starts without a hull breach"), CountHullBreaches(World), 0);
	TestTrue(TEXT("Unallocated shields are a deficit"),
		Power->TrySetCaptainShares(0.0f, 0.0f, 0.0f)
		&& Near(Power->GetChannelDeficit(EChannel::Shields), 25.0f));

	Power->Tick(10.0f);
	TestEqual(TEXT("Underfed shields do not open a hull breach"), CountHullBreaches(World), 0);

	TestTrue(TEXT("Shield generator can be switched off"), Power->TryToggleModulePower(TEXT("Shields")));
	TestTrue(TEXT("A switched-off generator draws nothing"),
		Near(Power->GetModuleConsumption(TEXT("Shields")), 0.0f)
		&& Near(Power->GetChannelDeficit(EChannel::Shields), 0.0f));
	Power->Tick(10.0f);
	TestEqual(TEXT("Disabled shields do not open a hull breach"), CountHullBreaches(World), 0);
	TestTrue(TEXT("Switching off the generator leaves the engine behind it fed"),
		Power->IsModuleSupplied(TEXT("Engine")) && Power->IsModuleSupplied(TEXT("Hall")));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
