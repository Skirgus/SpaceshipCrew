#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Crew/FireExtinguisher.h"
#include "Crew/ModuleDamage.h"
#include "Crew/ServiceTool.h"
#include "Crew/WiringFault.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ShipBuilder/ShipBuilderDraftTypes.h"
#include "ShipModule/PowerGridSimulation.h"
#include "ShipModule/ShipModuleCatalog.h"
#include "ShipModule/ShipModuleDefinition.h"
#include "ShipModule/ShipPowerSubsystem.h"

namespace WiringFaultToolTestPrivate
{
	struct FTestWorld
	{
		UWorld* World = nullptr;

		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("WiringFaultToolTest"));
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
		const float BaseDraw)
	{
		UShipModuleDefinition* Definition = NewObject<UShipModuleDefinition>(Catalog);
		Definition->ModuleId = ModuleId;
		Definition->ModuleType = Type;
		Definition->DisplayName = FText::FromName(ModuleId);
		Definition->Mass = 100.0f;
		Definition->bHasInterior = true;
		Definition->PowerBaseDraw = BaseDraw;
		Catalog->RegisterDefinitionForAutomation(Definition);
		return Definition;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FWiringFaultToolTest,
	"SpaceshipCrew.Power.FaultTools",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FWiringFaultToolTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace WiringFaultToolTestPrivate;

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

	UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage());
	UShipModuleCatalog* Catalog = NewObject<UShipModuleCatalog>(GameInstance);
	MakeModule(Catalog, TEXT("PwrReactor"), EShipModuleType::Reactor, 0.0f);
	MakeModule(Catalog, TEXT("PwrHall"), EShipModuleType::Corridor, 4.0f);
	MakeModule(Catalog, TEXT("PwrShields"), EShipModuleType::ShieldGenerator, 25.0f);

	FShipBuilderDraftConfig Draft;
	Draft.PlacedModules = {
		[]()
		{
			FShipBuilderPlacedModule Placed;
			Placed.InstanceId = TEXT("Reactor");
			Placed.ModuleId = TEXT("PwrReactor");
			return Placed;
		}(),
		[]()
		{
			FShipBuilderPlacedModule Placed;
			Placed.InstanceId = TEXT("Hall");
			Placed.ModuleId = TEXT("PwrHall");
			return Placed;
		}(),
		[]()
		{
			FShipBuilderPlacedModule Placed;
			Placed.InstanceId = TEXT("Shields");
			Placed.ModuleId = TEXT("PwrShields");
			return Placed;
		}(),
	};
	auto Connect = [](const TCHAR* ModuleA, const TCHAR* ModuleB)
	{
		FShipBuilderDraftConnection Connection;
		Connection.ModuleAInstanceId = ModuleA;
		Connection.ModuleBInstanceId = ModuleB;
		return Connection;
	};
	Draft.Connections = {
		Connect(TEXT("Reactor"), TEXT("Hall")),
		Connect(TEXT("Hall"), TEXT("Shields")),
	};
	Power->BindShip(Draft, *Catalog, nullptr);

	AWiringFault* Fault = World->SpawnActor<AWiringFault>();
	AHullBreach* Breach = World->SpawnActor<AHullBreach>();
	AServiceTool* Service = World->SpawnActor<AServiceTool>();
	AFireExtinguisher* Extinguisher = World->SpawnActor<AFireExtinguisher>();
	if (!TestNotNull(TEXT("Wiring fault"), Fault)
		|| !TestNotNull(TEXT("Hull breach"), Breach)
		|| !TestNotNull(TEXT("Service tool"), Service)
		|| !TestNotNull(TEXT("Extinguisher"), Extinguisher))
	{
		return false;
	}

	Breach->Configure(TEXT("Hall"), 5);
	Fault->Configure(TEXT("Hall"));
	TestEqual(TEXT("The breach starts open"), Breach->GetSeverity(), 5);
	TestFalse(TEXT("The service tool is not a torch"), Service->bRepairsModuleDamage);
	TestFalse(TEXT("The extinguisher is not a torch"), Extinguisher->bRepairsModuleDamage);
	TestTrue(TEXT("The service tool accepts the harness"), Service->CanAffectTarget(Fault));
	TestFalse(TEXT("The service tool does not accept a hull breach"), Service->CanAffectTarget(Breach));
	TestTrue(TEXT("The extinguisher accepts the harness"), Extinguisher->CanAffectTarget(Fault));
	TestFalse(TEXT("The extinguisher does not accept a hull breach"), Extinguisher->CanAffectTarget(Breach));
	TestTrue(TEXT("Vented repair is slower"), FMath::IsNearlyEqual(AServiceTool::RepairRateScale(true), AServiceTool::VacuumRepairRate));
	TestTrue(TEXT("Air repair is full speed"), FMath::IsNearlyEqual(AServiceTool::RepairRateScale(false), 1.0f));

	TestTrue(TEXT("The harness is marked broken"), Power->SetWiringBroken(TEXT("Hall"), true) && Power->IsSparking(TEXT("Hall")));
	Power->Tick(FPowerGridSimulation::SparkIgniteSeconds);
	TestTrue(TEXT("The harness catches fire"), Power->IsModuleOnFire(TEXT("Hall")));
	TestFalse(TEXT("Service does not repair a burning harness"), Fault->ApplyService(5.0f, 1.0f));
	TestTrue(TEXT("The burning harness is still broken"), Power->IsWiringBroken(TEXT("Hall")) && Power->IsModuleOnFire(TEXT("Hall")));
	TestEqual(TEXT("Service on a fire does not seal the breach"), Breach->GetSeverity(), 5);

	TestTrue(TEXT("The extinguisher puts the harness fire out"),
		Fault->ApplyExtinguish(FPowerGridSimulation::ExtinguishSeconds)
		&& !Power->IsModuleOnFire(TEXT("Hall"))
		&& Power->IsWiringBroken(TEXT("Hall")));
	TestEqual(TEXT("The extinguisher does not seal the breach"), Breach->GetSeverity(), 5);

	TestTrue(TEXT("The service tool removes the harness"),
		Fault->ApplyService(FPowerGridSimulation::ServiceRepairSeconds, 1.0f)
		&& !Power->IsWiringBroken(TEXT("Hall"))
		&& Power->IsModuleSupplied(TEXT("Shields")));
	TestEqual(TEXT("The service tool still does not seal the breach"), Breach->GetSeverity(), 5);

	return true;
}

#endif
