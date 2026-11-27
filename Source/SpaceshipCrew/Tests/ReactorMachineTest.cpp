#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Crew/FireExtinguisher.h"
#include "Crew/ModuleDamage.h"
#include "Crew/ReactorMachine.h"
#include "Crew/ServiceTool.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ShipBuilder/ShipBuilderDraftTypes.h"
#include "ShipModule/PowerGridSimulation.h"
#include "ShipModule/ShipModuleCatalog.h"
#include "ShipModule/ShipModuleDefinition.h"
#include "ShipModule/ShipPowerSubsystem.h"

namespace ReactorMachineTestPrivate
{
	struct FTestWorld
	{
		UWorld* World = nullptr;

		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ReactorMachineTest"));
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
		const EShipModuleType Type)
	{
		UShipModuleDefinition* Definition = NewObject<UShipModuleDefinition>(Catalog);
		Definition->ModuleId = ModuleId;
		Definition->ModuleType = Type;
		Definition->DisplayName = FText::FromName(ModuleId);
		Definition->Mass = 100.0f;
		Definition->bHasInterior = true;
		Definition->PowerBaseDraw = Type == EShipModuleType::Reactor ? 0.0f : 4.0f;
		Catalog->RegisterDefinitionForAutomation(Definition);
		return Definition;
	}

	static bool IsCalm(const FReactorMachineLook& Look)
	{
		return Look.bCoreLit
			&& Look.bCalmLamps
			&& !Look.bCoreWarm
			&& !Look.bCorePulse
			&& !Look.bUnevenGlow
			&& !Look.bAmberBeacons
			&& !Look.bWarningLamp
			&& !Look.bCrack
			&& !Look.bOpenPanels
			&& !Look.bSoot
			&& !Look.bCasingSparks
			&& !Look.bOnFire
			&& !Look.bShutdown
			&& !Look.bDead;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FReactorMachineMarkerTest,
	"SpaceshipCrew.Power.ReactorMarkers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FReactorMachineMarkerTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace ReactorMachineTestPrivate;
	using EMode = FPowerGridSimulation::EMode;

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
	MakeModule(Catalog, TEXT("PwrReactor"), EShipModuleType::Reactor);
	MakeModule(Catalog, TEXT("PwrHall"), EShipModuleType::Corridor);

	FShipBuilderDraftConfig Draft;
	FShipBuilderPlacedModule ReactorPlaced;
	ReactorPlaced.InstanceId = TEXT("Reactor");
	ReactorPlaced.ModuleId = TEXT("PwrReactor");
	FShipBuilderPlacedModule HallPlaced;
	HallPlaced.InstanceId = TEXT("Hall");
	HallPlaced.ModuleId = TEXT("PwrHall");
	Draft.PlacedModules = { ReactorPlaced, HallPlaced };
	FShipBuilderDraftConnection Connection;
	Connection.ModuleAInstanceId = TEXT("Reactor");
	Connection.ModuleBInstanceId = TEXT("Hall");
	Draft.Connections = { Connection };
	Power->BindShip(Draft, *Catalog, nullptr);

	AReactorMachine* Machine = World->SpawnActor<AReactorMachine>();
	AServiceTool* Service = World->SpawnActor<AServiceTool>();
	AFireExtinguisher* Extinguisher = World->SpawnActor<AFireExtinguisher>();
	AHullBreach* Breach = World->SpawnActor<AHullBreach>();
	if (!TestNotNull(TEXT("Reactor machine"), Machine)
		|| !TestNotNull(TEXT("Service tool"), Service)
		|| !TestNotNull(TEXT("Extinguisher"), Extinguisher)
		|| !TestNotNull(TEXT("Hull breach"), Breach))
	{
		return false;
	}

	Machine->Configure(TEXT("Reactor"));
	Breach->Configure(TEXT("Hall"), 5);
	TestTrue(TEXT("The service tool accepts the reactor machine"), Service->CanAffectTarget(Machine));
	TestTrue(TEXT("The extinguisher accepts the reactor machine"), Extinguisher->CanAffectTarget(Machine));
	TestFalse(TEXT("The service tool still ignores a hull breach"), Service->CanAffectTarget(Breach));
	TestFalse(TEXT("The extinguisher still ignores a hull breach"), Extinguisher->CanAffectTarget(Breach));

	auto Refresh = [Machine]()
	{
		Machine->Tick(0.0f);
		return Machine->GetLook();
	};

	Power->SetMode(EMode::Idle);
	TestTrue(TEXT("Idle on an intact reactor is a calm glow"), IsCalm(Refresh()));
	Power->SetMode(EMode::Nominal);
	TestTrue(TEXT("Nominal on an intact reactor is the same calm glow"), IsCalm(Refresh()));

	Power->SetMode(EMode::Boost);
	{
		const FReactorMachineLook Look = Refresh();
		TestTrue(TEXT("Boost makes the core brighter and warmer"),
			Look.bCoreLit && Look.bCoreWarm && !Look.bCorePulse && !Look.bAmberBeacons
			&& !Look.bCalmLamps && !Look.bCrack && !Look.bOnFire && !Look.bDead);
	}

	Power->SetMode(EMode::Overload);
	{
		const FReactorMachineLook Look = Refresh();
		TestTrue(TEXT("Overload pulses the core and lights the amber beacons"),
			Look.bCoreLit && Look.bCorePulse && Look.bAmberBeacons && !Look.bCoreWarm
			&& !Look.bOnFire && !Look.bCrack && !Look.bDead);
	}

	Power->SetMode(EMode::Shutdown);
	{
		const FReactorMachineLook Look = Refresh();
		TestTrue(TEXT("Shutdown darkens the core and leaves the casing intact"),
			Look.bShutdown && !Look.bCoreLit && !Look.bCalmLamps && !Look.bAmberBeacons
			&& !Look.bWarningLamp && !Look.bCrack && !Look.bOnFire && !Look.bDead);
	}

	Power->SetMode(EMode::Nominal);
	Power->SetReactorIntegrity(100.0f - 29.0f);
	TestTrue(TEXT("Breakdown under 30% still looks intact"), IsCalm(Refresh()));

	Power->SetReactorIntegrity(100.0f - FPowerGridSimulation::FullOutputBreakdownPercent);
	{
		const FReactorMachineLook Look = Refresh();
		TestTrue(TEXT("30% breakdown cracks the casing, uneven glow, warning lamp"),
			Look.bCoreLit && Look.bUnevenGlow && Look.bWarningLamp && Look.bCrack
			&& !Look.bCalmLamps && !Look.bOpenPanels && !Look.bSoot && !Look.bCasingSparks
			&& !Look.bOnFire && !Look.bDead);
	}

	Power->SetMode(EMode::Boost);
	Power->SetReactorIntegrity(100.0f - FPowerGridSimulation::CriticalBreakdownPercent);
	{
		const FReactorMachineLook Look = Refresh();
		TestTrue(TEXT("60% breakdown opens panels, adds soot and casing sparks, and still shows boost"),
			Look.bCoreLit && Look.bCoreWarm && Look.bUnevenGlow && Look.bWarningLamp && Look.bCrack
			&& Look.bOpenPanels && Look.bSoot && Look.bCasingSparks
			&& !Look.bOnFire && !Look.bDead && !Look.bAmberBeacons);
	}

	Power->SetMode(EMode::Nominal);
	Power->SetReactorIntegrity(0.0f);
	{
		const FReactorMachineLook Look = Refresh();
		TestTrue(TEXT("100% breakdown is a dead machine with no glow"),
			Look.bDead && !Look.bCoreLit && !Look.bCalmLamps && !Look.bCoreWarm && !Look.bCorePulse
			&& !Look.bAmberBeacons && !Look.bWarningLamp && !Look.bCasingSparks && !Look.bOnFire
			&& Look.bCrack && Look.bOpenPanels && Look.bSoot && !Look.bShutdown);
	}

	Power->SetReactorIntegrity(100.0f - FPowerGridSimulation::FullOutputBreakdownPercent);
	Power->SetMode(EMode::Overload);
	Machine->Tick(0.0f);
	const float BurnedIntegrity = Power->GetReactorIntegrity();
	TestTrue(TEXT("Overload at 30% breakdown puts the machine on fire and scrams it"),
		Power->IsReactorOnFire() && Power->IsReactorScrammed()
		&& Power->GetMode() == EMode::Shutdown
		&& FMath::IsNearlyZero(Power->GetReactorOutput())
		&& Machine->GetLook().bOnFire && Machine->GetLook().bCrack);
	Power->SetMode(EMode::Nominal);
	TestTrue(TEXT("A burning reactor ignores a start command"),
		Power->GetMode() == EMode::Shutdown && Power->IsReactorOnFire());
	TestFalse(TEXT("Service does not raise integrity while the reactor is on fire"),
		Machine->ApplyService(1.0f, 1.0f));
	TestTrue(TEXT("Integrity stays where the fire left it"),
		FMath::IsNearlyEqual(Power->GetReactorIntegrity(), BurnedIntegrity));
	TestTrue(TEXT("A short burst is accepted and the fire stays"),
		Machine->ApplyExtinguish(FPowerGridSimulation::ExtinguishSeconds * 0.5f)
		&& Power->IsReactorOnFire());
	TestTrue(TEXT("The extinguisher puts the reactor fire out and does not restore integrity"),
		Machine->ApplyExtinguish(FPowerGridSimulation::ExtinguishSeconds * 0.5f)
		&& !Power->IsReactorOnFire()
		&& FMath::IsNearlyEqual(Power->GetReactorIntegrity(), BurnedIntegrity));

	Power->Tick(0.05f);
	TestFalse(TEXT("An extinguished overload stays out so the casing can be serviced"),
		Power->IsReactorOnFire());

	const float BeforeService = Power->GetReactorIntegrity();
	TestTrue(TEXT("Service raises reactor integrity without leaving overload"),
		Machine->ApplyService(1.0f, 1.0f)
		&& !Power->IsReactorOnFire()
		&& FMath::IsNearlyEqual(Power->GetReactorIntegrity(), BeforeService + FPowerGridSimulation::EquipmentRepairPerSecond));

	Power->SetMode(EMode::Nominal);
	Power->SetReactorIntegrity(100.0f - FPowerGridSimulation::FullOutputBreakdownPercent);
	Power->SetMode(EMode::Overload);
	TestTrue(TEXT("Entering overload again on a cracked reactor lights the fire"),
		Power->IsReactorOnFire());
	Power->SetMode(EMode::Nominal);
	TestTrue(TEXT("Leaving overload does not itself put the fire out"), Power->IsReactorOnFire());
	TestTrue(TEXT("Once overload is off, the extinguisher keeps the fire out"),
		Machine->ApplyExtinguish(FPowerGridSimulation::ExtinguishSeconds)
		&& !Power->IsReactorOnFire());
	Power->Tick(0.05f);
	TestFalse(TEXT("Nominal does not relight a reactor that was just extinguished"), Power->IsReactorOnFire());

	const float AfterNominalExtinguish = Power->GetReactorIntegrity();
	TestTrue(TEXT("Service then raises reactor integrity"),
		Machine->ApplyService(1.0f, 1.0f)
		&& FMath::IsNearlyEqual(Power->GetReactorIntegrity(), AfterNominalExtinguish + FPowerGridSimulation::EquipmentRepairPerSecond));
	Power->SetMode(EMode::Nominal);
	TestTrue(TEXT("Below 30% breakdown the repaired reactor accepts a start"),
		!Power->IsReactorScrammed() && Power->GetMode() == EMode::Nominal);
	{
		const FReactorMachineLook Look = Refresh();
		TestTrue(TEXT("Raised integrity clears the 30% crack and returns the calm glow"),
			IsCalm(Look) && !Power->IsReactorOnFire());
	}

	return true;
}

#endif
