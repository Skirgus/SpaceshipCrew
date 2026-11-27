#include "ReactorMachine.h"

#include "ShipModule/PowerGridSimulation.h"
#include "ShipModule/ShipPowerSubsystem.h"
#include "ReactorModePanel.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace ReactorMachinePrivate
{
	const FLinearColor CalmColor(0.55f, 0.95f, 1.0f);
	const FLinearColor WarmColor(1.0f, 0.62f, 0.22f);
	const FLinearColor AmberColor(1.0f, 0.55f, 0.08f);
	const FLinearColor WarningColor(1.0f, 0.12f, 0.05f);
	const FLinearColor CrackColor(0.02f, 0.015f, 0.012f);
	const FLinearColor SootColor(0.012f, 0.01f, 0.01f);
	const FLinearColor PanelColor(0.16f, 0.17f, 0.18f);
	const FLinearColor SparkColor(1.0f, 0.84f, 0.28f);
	const FLinearColor FireColor(1.0f, 0.24f, 0.03f);
	const FLinearColor DarkColor(0.015f, 0.016f, 0.018f);

	constexpr int32 CoreMaterialSlot = 2;
	constexpr int32 PanelMaterialSlot = 3;
	constexpr int32 GlowMaterialSlot = 4;

	struct FPart
	{
		FVector Location = FVector::ZeroVector;
		FVector Scale = FVector(0.04f);
		FRotator Rotation = FRotator::ZeroRotator;
	};

	static void PrepareMesh(UStaticMeshComponent* Mesh, UStaticMesh* Cube, const FPart& Part)
	{
		if (!Mesh)
		{
			return;
		}
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);
		if (Cube)
		{
			Mesh->SetStaticMesh(Cube);
		}
		Mesh->SetRelativeLocation(Part.Location);
		Mesh->SetRelativeScale3D(Part.Scale);
		Mesh->SetRelativeRotation(Part.Rotation);
	}

	static UWorld* FindPlayWorld()
	{
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
			{
				return Context.World();
			}
		}
		return nullptr;
	}

	static void SetReactorMode(const TArray<FString>& Args)
	{
		UWorld* World = FindPlayWorld();
		UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
		if (!Power || Args.Num() < 1)
		{
			UE_LOG(LogTemp, Warning, TEXT("Ship.Reactor.Mode <0 idle, 1 nominal, 2 boost, 3 overload, 4 shutdown>"));
			return;
		}
		const int32 Index = FCString::Atoi(*Args[0]);
		const FPowerGridSimulation::EMode Modes[] = {
			FPowerGridSimulation::EMode::Idle,
			FPowerGridSimulation::EMode::Nominal,
			FPowerGridSimulation::EMode::Boost,
			FPowerGridSimulation::EMode::Overload,
			FPowerGridSimulation::EMode::Shutdown,
		};
		if (Index < 0 || Index >= UE_ARRAY_COUNT(Modes))
		{
			return;
		}
		Power->SetMode(Modes[Index]);
		UE_LOG(LogTemp, Log, TEXT("Ship.Reactor.Mode %d"), Index);
	}

	static void SetReactorIntegrity(const TArray<FString>& Args)
	{
		UWorld* World = FindPlayWorld();
		UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
		if (!Power || Args.Num() < 1)
		{
			UE_LOG(LogTemp, Warning, TEXT("Ship.Reactor.Integrity <0-100>"));
			return;
		}
		Power->SetReactorIntegrity(FCString::Atof(*Args[0]));
		UE_LOG(LogTemp, Log, TEXT("Ship.Reactor.Integrity %.1f breakdown %.1f"),
			Power->GetReactorIntegrity(), Power->GetBreakdownPercent());
	}

	static FAutoConsoleCommand CmdMode(
		TEXT("Ship.Reactor.Mode"),
		TEXT("Режим машины реактора: 0 холостой, 1 номинал, 2 форсаж, 3 перегрузка, 4 останов."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&SetReactorMode));

	static FAutoConsoleCommand CmdIntegrity(
		TEXT("Ship.Reactor.Integrity"),
		TEXT("Целостность реактора 0..100. Поломка = 100 − целостность. 70 — порог 30%, 40 — порог 60%, 0 — мёртвая машина."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&SetReactorIntegrity));
}

AReactorMachine::AReactorMachine()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cube = CubeMesh.Succeeded() ? CubeMesh.Object : nullptr;

	using namespace ReactorMachinePrivate;
	// На крышке консоли, у передней кромки над экраном. Не в воздухе перед колоннами.
	const FPart LampParts[] = {
		{ FVector(-22.0f, 108.0f, -5.0f), FVector(0.03f), FRotator::ZeroRotator },
		{ FVector(0.0f, 108.0f, -5.0f), FVector(0.03f), FRotator::ZeroRotator },
		{ FVector(22.0f, 108.0f, -5.0f), FVector(0.03f), FRotator::ZeroRotator },
	};
	CalmLamps.Reserve(UE_ARRAY_COUNT(LampParts));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(LampParts); ++Index)
	{
		UStaticMeshComponent* Lamp = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("CalmLamp_%d"), Index));
		Lamp->SetupAttachment(SceneRoot);
		PrepareMesh(Lamp, Cube, LampParts[Index]);
		CalmLamps.Add(Lamp);
	}

	const FPart GlowParts[] = {
		{ FVector(0.0f, 0.0f, 16.0f), FVector(0.55f, 0.02f, 1.15f), FRotator::ZeroRotator },
		{ FVector(0.0f, 0.0f, 16.0f), FVector(0.02f, 0.55f, 1.15f), FRotator::ZeroRotator },
	};
	GlowCards.Reserve(UE_ARRAY_COUNT(GlowParts));
	GlowBases.Reserve(UE_ARRAY_COUNT(GlowParts));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(GlowParts); ++Index)
	{
		UStaticMeshComponent* Card = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Glow_%d"), Index));
		Card->SetupAttachment(SceneRoot);
		PrepareMesh(Card, Cube, GlowParts[Index]);
		GlowCards.Add(Card);
		GlowBases.Add(GlowParts[Index].Location);
	}

	const FVector BeaconSpots[] = {
		FVector(-108.0f, -72.0f, 48.0f),
		FVector(108.0f, -72.0f, 48.0f),
		FVector(-108.0f, 72.0f, 48.0f),
		FVector(108.0f, 72.0f, 48.0f),
	};
	Beacons.Reserve(UE_ARRAY_COUNT(BeaconSpots));
	BeaconBases.Reserve(UE_ARRAY_COUNT(BeaconSpots));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(BeaconSpots); ++Index)
	{
		UStaticMeshComponent* Beacon = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Beacon_%d"), Index));
		Beacon->SetupAttachment(SceneRoot);
		PrepareMesh(Beacon, Cube, { BeaconSpots[Index], FVector(0.07f, 0.05f, 0.09f), FRotator::ZeroRotator });
		Beacon->SetVisibility(false);
		Beacon->SetHiddenInGame(true);
		Beacons.Add(Beacon);
		BeaconBases.Add(BeaconSpots[Index]);
	}

	WarningLamp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WarningLamp"));
	WarningLamp->SetupAttachment(SceneRoot);
	PrepareMesh(WarningLamp, Cube, { FVector(0.0f, 108.0f, 62.0f), FVector(0.08f, 0.04f, 0.08f), FRotator::ZeroRotator });
	WarningLamp->SetVisibility(false);
	WarningLamp->SetHiddenInGame(true);

	const FPart CrackParts[] = {
		{ FVector(72.0f, 18.0f, 24.0f), FVector(0.02f, 0.55f, 0.08f), FRotator(0.0f, 18.0f, 72.0f) },
		{ FVector(64.0f, -10.0f, 8.0f), FVector(0.018f, 0.32f, 0.05f), FRotator(0.0f, -12.0f, 48.0f) },
		{ FVector(-58.0f, 22.0f, 36.0f), FVector(0.016f, 0.28f, 0.04f), FRotator(8.0f, 24.0f, -64.0f) },
	};
	Cracks.Reserve(UE_ARRAY_COUNT(CrackParts));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(CrackParts); ++Index)
	{
		UStaticMeshComponent* Crack = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Crack_%d"), Index));
		Crack->SetupAttachment(SceneRoot);
		PrepareMesh(Crack, Cube, CrackParts[Index]);
		Crack->SetVisibility(false);
		Crack->SetHiddenInGame(true);
		Cracks.Add(Crack);
	}

	const FPart PanelParts[] = {
		{ FVector(-118.0f, 36.0f, 18.0f), FVector(0.08f, 0.42f, 0.72f), FRotator(0.0f, -38.0f, 0.0f) },
		{ FVector(118.0f, 28.0f, 22.0f), FVector(0.08f, 0.38f, 0.64f), FRotator(0.0f, 42.0f, 0.0f) },
	};
	OpenPanels.Reserve(UE_ARRAY_COUNT(PanelParts));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(PanelParts); ++Index)
	{
		UStaticMeshComponent* Panel = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("OpenPanel_%d"), Index));
		Panel->SetupAttachment(SceneRoot);
		PrepareMesh(Panel, Cube, PanelParts[Index]);
		Panel->SetVisibility(false);
		Panel->SetHiddenInGame(true);
		OpenPanels.Add(Panel);
	}

	const FPart SootParts[] = {
		{ FVector(20.0f, 70.0f, 4.0f), FVector(0.9f, 0.02f, 0.45f), FRotator::ZeroRotator },
		{ FVector(-30.0f, -40.0f, 70.0f), FVector(0.55f, 0.4f, 0.015f), FRotator::ZeroRotator },
	};
	Soot.Reserve(UE_ARRAY_COUNT(SootParts));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(SootParts); ++Index)
	{
		UStaticMeshComponent* Patch = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Soot_%d"), Index));
		Patch->SetupAttachment(SceneRoot);
		PrepareMesh(Patch, Cube, SootParts[Index]);
		Patch->SetVisibility(false);
		Patch->SetHiddenInGame(true);
		Soot.Add(Patch);
	}

	const FVector SparkSpots[] = {
		FVector(96.0f, 40.0f, 30.0f),
		FVector(-90.0f, 24.0f, 18.0f),
		FVector(40.0f, -60.0f, 55.0f),
		FVector(-20.0f, 80.0f, 12.0f),
	};
	Sparks.Reserve(UE_ARRAY_COUNT(SparkSpots));
	SparkBases.Reserve(UE_ARRAY_COUNT(SparkSpots));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(SparkSpots); ++Index)
	{
		UStaticMeshComponent* Spark = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("CasingSpark_%d"), Index));
		Spark->SetupAttachment(SceneRoot);
		PrepareMesh(Spark, Cube, { SparkSpots[Index], FVector(0.03f), FRotator::ZeroRotator });
		Spark->SetVisibility(false);
		Spark->SetHiddenInGame(true);
		Sparks.Add(Spark);
		SparkBases.Add(SparkSpots[Index]);
	}

	const FVector FlameSpots[] = {
		FVector(-18.0f, 24.0f, 40.0f),
		FVector(16.0f, -10.0f, 55.0f),
		FVector(0.0f, 8.0f, 80.0f),
		FVector(-8.0f, -20.0f, 24.0f),
		FVector(22.0f, 16.0f, 36.0f),
	};
	Flames.Reserve(UE_ARRAY_COUNT(FlameSpots));
	FlameBases.Reserve(UE_ARRAY_COUNT(FlameSpots));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(FlameSpots); ++Index)
	{
		UStaticMeshComponent* Flame = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Flame_%d"), Index));
		Flame->SetupAttachment(SceneRoot);
		PrepareMesh(Flame, Cube, { FlameSpots[Index], FVector(0.08f, 0.08f, 0.16f), FRotator::ZeroRotator });
		Flame->SetVisibility(false);
		Flame->SetHiddenInGame(true);
		Flames.Add(Flame);
		FlameBases.Add(FlameSpots[Index]);
	}

	CoreLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CoreLight"));
	CoreLight->SetupAttachment(SceneRoot);
	CoreLight->SetRelativeLocation(FVector(0.0f, 0.0f, 20.0f));
	CoreLight->SetIntensity(0.0f);
	CoreLight->SetAttenuationRadius(320.0f);
	CoreLight->SetLightColor(CalmColor);
	CoreLight->SetCastShadows(false);

	FireLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireLight"));
	FireLight->SetupAttachment(SceneRoot);
	FireLight->SetRelativeLocation(FVector(0.0f, 12.0f, 48.0f));
	FireLight->SetIntensity(0.0f);
	FireLight->SetAttenuationRadius(420.0f);
	FireLight->SetLightColor(FireColor);
	FireLight->SetVisibility(false);
	FireLight->SetCastShadows(false);
}

void AReactorMachine::Configure(const FName InModuleInstanceId, UInstancedStaticMeshComponent* InMachineMesh)
{
	ModuleInstanceId = InModuleInstanceId;
	MachineMesh = InMachineMesh;
}

void AReactorMachine::BeginPlay()
{
	Super::BeginPlay();

	using namespace ReactorMachinePrivate;
	for (UStaticMeshComponent* Lamp : CalmLamps)
	{
		TintMesh(Lamp, CalmColor);
	}
	for (UStaticMeshComponent* Card : GlowCards)
	{
		TintMesh(Card, CalmColor);
	}
	for (UStaticMeshComponent* Beacon : Beacons)
	{
		TintMesh(Beacon, AmberColor);
	}
	TintMesh(WarningLamp, WarningColor);
	for (UStaticMeshComponent* Crack : Cracks)
	{
		TintMesh(Crack, CrackColor);
	}
	for (UStaticMeshComponent* Panel : OpenPanels)
	{
		TintMesh(Panel, PanelColor);
	}
	for (UStaticMeshComponent* Patch : Soot)
	{
		TintMesh(Patch, SootColor);
	}
	for (UStaticMeshComponent* Spark : Sparks)
	{
		TintMesh(Spark, SparkColor);
	}
	for (UStaticMeshComponent* Flame : Flames)
	{
		TintMesh(Flame, FireColor);
	}
	if (UInstancedStaticMeshComponent* Mesh = MachineMesh.Get())
	{
		const int32 Count = Mesh->GetNumMaterials();
		OriginalMaterials.SetNum(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			OriginalMaterials[Index] = Mesh->GetMaterial(Index);
		}
		bCachedMaterials = true;
	}

	ApplyLook(0.0f);
}

void AReactorMachine::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplyLook(DeltaSeconds);
}

bool AReactorMachine::ApplyExtinguish(const float DeltaSeconds)
{
	UWorld* World = GetWorld();
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || ModuleInstanceId.IsNone())
	{
		return false;
	}
	return Power->ApplyExtinguish(ModuleInstanceId, DeltaSeconds);
}

bool AReactorMachine::ApplyService(const float DeltaSeconds, const float RateScale)
{
	UWorld* World = GetWorld();
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || ModuleInstanceId.IsNone())
	{
		return false;
	}
	return Power->ApplyServiceRepair(ModuleInstanceId, DeltaSeconds, RateScale);
}

AReactorMachine* AReactorMachine::ResolveFromHit(const FHitResult& Hit)
{
	if (AReactorMachine* Direct = Cast<AReactorMachine>(Hit.GetActor()))
	{
		return Direct;
	}

	const UStaticMeshComponent* MeshComponent = Cast<UStaticMeshComponent>(Hit.GetComponent());
	const UStaticMesh* Mesh = MeshComponent ? MeshComponent->GetStaticMesh() : nullptr;
	const bool bMachineBody = Mesh && Mesh->GetName().Contains(TEXT("Reactor_Machine"));
	const bool bConsole = Cast<AReactorModePanel>(Hit.GetActor()) != nullptr;
	if (!bMachineBody && !bConsole)
	{
		return nullptr;
	}

	const UWorld* World = Hit.GetActor() ? Hit.GetActor()->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}

	AReactorMachine* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (TActorIterator<AReactorMachine> It(World); It; ++It)
	{
		const float DistSq = FVector::DistSquared(It->GetActorLocation(), Hit.ImpactPoint);
		if (DistSq < BestDistSq)
		{
			Best = *It;
			BestDistSq = DistSq;
		}
	}
	return Best;
}

FReactorMachineLook AReactorMachine::ComputeLook() const
{
	FReactorMachineLook Next;
	const UWorld* World = GetWorld();
	const UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound())
	{
		return Next;
	}

	using EMode = FPowerGridSimulation::EMode;
	const EMode Mode = Power->GetMode();
	const float Breakdown = Power->GetBreakdownPercent();
	const bool bWeak = Breakdown >= FPowerGridSimulation::FullOutputBreakdownPercent;
	const bool bCritical = Breakdown >= FPowerGridSimulation::CriticalBreakdownPercent;
	Next.bDead = Breakdown >= 100.0f;
	Next.bShutdown = Mode == EMode::Shutdown && !Next.bDead;
	Next.bOnFire = Power->IsReactorOnFire();
	Next.bCoreLit = !Next.bDead && !Next.bShutdown && Mode != EMode::Shutdown;
	Next.bCalmLamps = Next.bCoreLit && !bWeak && (Mode == EMode::Idle || Mode == EMode::Nominal);
	Next.bCoreWarm = Next.bCoreLit && Mode == EMode::Boost;
	Next.bCorePulse = Next.bCoreLit && Mode == EMode::Overload;
	Next.bUnevenGlow = Next.bCoreLit && bWeak;
	Next.bAmberBeacons = Next.bCoreLit && Mode == EMode::Overload;
	Next.bWarningLamp = Next.bCoreLit && bWeak;
	Next.bCrack = bWeak;
	Next.bOpenPanels = bCritical;
	Next.bSoot = bCritical;
	Next.bCasingSparks = Next.bCoreLit && bCritical && !Next.bOnFire;
	return Next;
}

void AReactorMachine::ApplyLook(const float DeltaSeconds)
{
	VisualTime += FMath::Max(0.0f, DeltaSeconds);
	const FReactorMachineLook Next = ComputeLook();
	if (Next != Look)
	{
		UE_LOG(LogTemp, Log,
			TEXT("ReactorMachine %s: core=%d calm=%d warm=%d pulse=%d uneven=%d beacons=%d warning=%d crack=%d panels=%d soot=%d sparks=%d fire=%d shutdown=%d dead=%d"),
			*ModuleInstanceId.ToString(),
			Next.bCoreLit ? 1 : 0,
			Next.bCalmLamps ? 1 : 0,
			Next.bCoreWarm ? 1 : 0,
			Next.bCorePulse ? 1 : 0,
			Next.bUnevenGlow ? 1 : 0,
			Next.bAmberBeacons ? 1 : 0,
			Next.bWarningLamp ? 1 : 0,
			Next.bCrack ? 1 : 0,
			Next.bOpenPanels ? 1 : 0,
			Next.bSoot ? 1 : 0,
			Next.bCasingSparks ? 1 : 0,
			Next.bOnFire ? 1 : 0,
			Next.bShutdown ? 1 : 0,
			Next.bDead ? 1 : 0);
	}
	if (Next != Look)
	{
		using namespace ReactorMachinePrivate;
		const FLinearColor GlowColor = Next.bCoreWarm || Next.bCorePulse ? WarmColor : CalmColor;
		for (UStaticMeshComponent* Card : GlowCards)
		{
			TintMesh(Card, GlowColor);
		}
	}
	Look = Next;
	ApplyCoreMaterials();
	using namespace ReactorMachinePrivate;

	const float Pulse = 0.65f + 0.35f * FMath::Sin(VisualTime * 7.5f);
	const float Uneven = 0.35f + 0.65f * FMath::Abs(FMath::Sin(VisualTime * 13.0f));

	for (UStaticMeshComponent* Lamp : CalmLamps)
	{
		// Одни и те же лампы на крышке. Режим меняет цвет, не место и не видимость.
		ShowMesh(Lamp, true);
		FLinearColor Color = DarkColor;
		if (Look.bCoreLit)
		{
			if (Look.bWarningLamp)
			{
				Color = WarningColor;
			}
			else if (Look.bAmberBeacons || Look.bCorePulse)
			{
				const float Glow = 0.55f + 0.45f * Pulse;
				Color = FLinearColor(AmberColor.R * Glow, AmberColor.G * Glow, AmberColor.B * Glow, 1.0f);
			}
			else if (Look.bCoreWarm)
			{
				Color = WarmColor;
			}
			else
			{
				Color = CalmColor;
			}
		}
		SetMeshColor(Lamp, Color);
	}

	for (int32 Index = 0; Index < GlowCards.Num(); ++Index)
	{
		UStaticMeshComponent* Card = GlowCards[Index];
		if (!Card || !GlowBases.IsValidIndex(Index))
		{
			continue;
		}
		ShowMesh(Card, Look.bCoreLit);
		if (!Look.bCoreLit)
		{
			continue;
		}
		FVector Location = GlowBases[Index];
		float Scale = Look.bCoreWarm ? 1.25f : 1.0f;
		if (Look.bCorePulse)
		{
			Scale *= Pulse;
		}
		if (Look.bUnevenGlow)
		{
			Scale *= Uneven;
			Location.X += FMath::Sin(VisualTime * 9.0f + Index) * 6.0f;
		}
		Card->SetRelativeLocation(Location);
		const FVector BaseScale = Index == 0 ? FVector(0.55f, 0.02f, 1.15f) : FVector(0.02f, 0.55f, 1.15f);
		Card->SetRelativeScale3D(BaseScale * Scale);
	}

	for (UStaticMeshComponent* Beacon : Beacons)
	{
		ShowMesh(Beacon, false);
	}

	// Предупреждение — красный цвет тех же ламп, не отдельный куб.
	ShowMesh(WarningLamp, false);
	for (UStaticMeshComponent* Crack : Cracks)
	{
		ShowMesh(Crack, Look.bCrack);
	}
	for (UStaticMeshComponent* Panel : OpenPanels)
	{
		ShowMesh(Panel, Look.bOpenPanels);
	}
	for (UStaticMeshComponent* Patch : Soot)
	{
		ShowMesh(Patch, Look.bSoot);
	}

	for (int32 Index = 0; Index < Sparks.Num(); ++Index)
	{
		UStaticMeshComponent* Spark = Sparks[Index];
		if (!Spark || !SparkBases.IsValidIndex(Index))
		{
			continue;
		}
		ShowMesh(Spark, Look.bCasingSparks);
		if (!Look.bCasingSparks)
		{
			continue;
		}
		const float Phase = VisualTime * 40.0f + Index * 1.9f;
		Spark->SetRelativeLocation(SparkBases[Index] + FVector(
			FMath::Sin(Phase) * 3.0f,
			FMath::Cos(Phase * 1.2f) * 2.0f,
			FMath::Sin(Phase * 1.7f) * 4.0f));
	}

	for (int32 Index = 0; Index < Flames.Num(); ++Index)
	{
		UStaticMeshComponent* Flame = Flames[Index];
		if (!Flame || !FlameBases.IsValidIndex(Index))
		{
			continue;
		}
		ShowMesh(Flame, Look.bOnFire);
		if (!Look.bOnFire)
		{
			continue;
		}
		const float Cycle = FMath::Frac(VisualTime * 0.9f + Index * 0.17f);
		const float Width = FMath::Sin(Cycle * PI) * (0.07f + Index * 0.01f);
		Flame->SetRelativeLocation(FlameBases[Index] + FVector(0.0f, 0.0f, Cycle * 48.0f));
		Flame->SetRelativeScale3D(FVector(FMath::Max(Width, 0.02f), FMath::Max(Width, 0.02f), 0.12f + Cycle * 0.1f));
	}

	if (CoreLight)
	{
		CoreLight->SetVisibility(Look.bCoreLit);
		FLinearColor LightColor = CalmColor;
		float Intensity = 9000.0f;
		if (Look.bCoreWarm)
		{
			LightColor = WarmColor;
			Intensity = 18000.0f;
		}
		else if (Look.bCorePulse)
		{
			LightColor = AmberColor;
			Intensity = 7000.0f + 14000.0f * Pulse;
		}
		if (Look.bUnevenGlow)
		{
			Intensity *= Uneven;
		}
		CoreLight->SetLightColor(LightColor);
		CoreLight->SetIntensity(Look.bCoreLit ? Intensity : 0.0f);
	}

	if (FireLight)
	{
		FireLight->SetVisibility(Look.bOnFire);
		const float Flicker = 0.75f + 0.25f * FMath::Sin(VisualTime * 17.0f);
		FireLight->SetIntensity(Look.bOnFire ? 22000.0f * Flicker : 0.0f);
	}
}

void AReactorMachine::ApplyCoreMaterials()
{
	UInstancedStaticMeshComponent* Mesh = MachineMesh.Get();
	if (!Mesh || !bCachedMaterials)
	{
		return;
	}

	using namespace ReactorMachinePrivate;
	if (!DarkMaterial)
	{
		UMaterialInterface* Source = LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (Source)
		{
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Source, this);
			Mid->SetVectorParameterValue(TEXT("Color"), DarkColor);
			Mid->SetVectorParameterValue(TEXT("BaseColor"), DarkColor);
			DarkMaterial = Mid;
		}
	}

	const int32 Slots[] = { CoreMaterialSlot, PanelMaterialSlot, GlowMaterialSlot };
	for (const int32 Slot : Slots)
	{
		if (!OriginalMaterials.IsValidIndex(Slot))
		{
			continue;
		}
		UMaterialInterface* Material = Look.bCoreLit ? OriginalMaterials[Slot].Get() : DarkMaterial.Get();
		if (Material)
		{
			Mesh->SetMaterial(Slot, Material);
		}
	}
}

void AReactorMachine::TintMesh(UStaticMeshComponent* Mesh, const FLinearColor& Color) const
{
	if (!Mesh)
	{
		return;
	}

	UMaterialInterface* Source = Mesh->GetMaterial(0);
	if (!Source || Source->IsA<UMaterialInstanceDynamic>())
	{
		Source = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (!Source)
	{
		return;
	}

	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Source, const_cast<AReactorMachine*>(this));
	Mid->SetVectorParameterValue(TEXT("Color"), Color);
	Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
	Mesh->SetMaterial(0, Mid);
}

void AReactorMachine::SetMeshColor(UStaticMeshComponent* Mesh, const FLinearColor& Color) const
{
	if (!Mesh)
	{
		return;
	}

	if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)))
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
		return;
	}

	TintMesh(Mesh, Color);
}

void AReactorMachine::ShowMesh(UStaticMeshComponent* Mesh, const bool bShow) const
{
	if (!Mesh)
	{
		return;
	}
	Mesh->SetVisibility(bShow);
	Mesh->SetHiddenInGame(!bShow);
}
