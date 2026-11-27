#include "WiringFault.h"

#include "ShipModule/ShipPowerSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace WiringFaultPrivate
{
	const FLinearColor HarnessColor(0.025f, 0.022f, 0.02f);
	const FLinearColor SootColor(0.01f, 0.01f, 0.01f);
	const FLinearColor ContactColor(0.62f, 0.46f, 0.18f);
	const FLinearColor SparkColor(1.0f, 0.82f, 0.22f);
	const FLinearColor FireColor(1.0f, 0.24f, 0.03f);

	struct FPart
	{
		FVector Location = FVector::ZeroVector;
		FVector Scale = FVector(0.02f);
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
}

AWiringFault::AWiringFault()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cube = CubeMesh.Succeeded() ? CubeMesh.Object : nullptr;

	using namespace WiringFaultPrivate;
	// Куб 100 см. Длинная ось X — вдоль стены, на высоте трассы. Средний провод разорван.
	const FPart CableParts[] = {
		{ FVector(0.0f, 0.4f, 2.6f), FVector(2.60f, 0.016f, 0.016f), FRotator::ZeroRotator },
		{ FVector(0.0f, -0.6f, -2.6f), FVector(2.60f, 0.016f, 0.016f), FRotator::ZeroRotator },
		{ FVector(-72.0f, -1.0f, 0.0f), FVector(1.00f, 0.018f, 0.018f), FRotator::ZeroRotator },
		{ FVector(72.0f, -1.0f, 0.0f), FVector(1.00f, 0.018f, 0.018f), FRotator::ZeroRotator },
		{ FVector(0.0f, -12.0f, 0.0f), FVector(0.018f, 0.16f, 0.018f), FRotator::ZeroRotator },
		{ FVector(0.0f, 0.8f, 5.0f), FVector(2.40f, 0.014f, 0.014f), FRotator::ZeroRotator },
	};

	Cables.Reserve(UE_ARRAY_COUNT(CableParts));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(CableParts); ++Index)
	{
		UStaticMeshComponent* Cable = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Cable_%d"), Index));
		Cable->SetupAttachment(SceneRoot);
		PrepareMesh(Cable, Cube, CableParts[Index]);
		Cables.Add(Cable);
	}

	SootMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Soot"));
	SootMesh->SetupAttachment(SceneRoot);
	PrepareMesh(SootMesh, Cube, { FVector(0.0f, 3.0f, 0.0f), FVector(0.55f, 0.006f, 0.07f), FRotator::ZeroRotator });

	ContactMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Contact"));
	ContactMesh->SetupAttachment(SceneRoot);
	PrepareMesh(ContactMesh, Cube, { FVector(0.0f, -3.0f, 0.0f), FVector(0.04f, 0.04f, 0.04f), FRotator::ZeroRotator });

	const FVector SparkSpots[] = {
		FVector(-6.0f, -8.0f, 1.5f),
		FVector(5.0f, -7.0f, -1.0f),
		FVector(1.0f, -14.0f, 2.0f),
		FVector(-2.0f, -5.0f, -1.5f),
	};
	Sparks.Reserve(UE_ARRAY_COUNT(SparkSpots));
	SparkBases.Reserve(UE_ARRAY_COUNT(SparkSpots));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(SparkSpots); ++Index)
	{
		UStaticMeshComponent* Spark = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Spark_%d"), Index));
		Spark->SetupAttachment(SceneRoot);
		PrepareMesh(Spark, Cube, { SparkSpots[Index], FVector(0.025f), FRotator::ZeroRotator });
		Spark->SetVisibility(false);
		Spark->SetHiddenInGame(true);
		Sparks.Add(Spark);
		SparkBases.Add(SparkSpots[Index]);
	}

	const FVector FlameSpots[] = {
		FVector(-8.0f, -6.0f, 0.0f),
		FVector(6.0f, -8.0f, 1.0f),
		FVector(0.0f, -12.0f, 2.0f),
		FVector(-3.0f, -4.0f, 3.0f),
		FVector(4.0f, -10.0f, -1.0f),
	};
	Flames.Reserve(UE_ARRAY_COUNT(FlameSpots));
	FlameBases.Reserve(UE_ARRAY_COUNT(FlameSpots));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(FlameSpots); ++Index)
	{
		UStaticMeshComponent* Flame = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("Flame_%d"), Index));
		Flame->SetupAttachment(SceneRoot);
		PrepareMesh(Flame, Cube, { FlameSpots[Index], FVector(0.06f, 0.06f, 0.10f), FRotator::ZeroRotator });
		Flame->SetVisibility(false);
		Flame->SetHiddenInGame(true);
		Flames.Add(Flame);
		FlameBases.Add(FlameSpots[Index]);
	}

	RepairVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("RepairVolume"));
	RepairVolume->SetupAttachment(SceneRoot);
	RepairVolume->SetBoxExtent(FVector(48.0f, 22.0f, 14.0f));
	RepairVolume->SetRelativeLocation(FVector(0.0f, -20.0f, 0.0f));
	RepairVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	RepairVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	RepairVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	RepairVolume->SetGenerateOverlapEvents(false);
	RepairVolume->SetHiddenInGame(true);

	SparkLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("SparkLight"));
	SparkLight->SetupAttachment(SceneRoot);
	SparkLight->SetRelativeLocation(FVector(0.0f, -8.0f, 4.0f));
	SparkLight->SetIntensity(0.0f);
	SparkLight->SetAttenuationRadius(90.0f);
	SparkLight->SetLightColor(FLinearColor(1.0f, 0.78f, 0.25f));
	SparkLight->SetVisibility(false);
	SparkLight->SetCastShadows(false);

	FireLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireLight"));
	FireLight->SetupAttachment(SceneRoot);
	FireLight->SetRelativeLocation(FVector(0.0f, -10.0f, 8.0f));
	FireLight->SetIntensity(0.0f);
	FireLight->SetAttenuationRadius(220.0f);
	FireLight->SetLightColor(FLinearColor(1.0f, 0.32f, 0.05f));
	FireLight->SetVisibility(false);
	FireLight->SetCastShadows(false);
}

void AWiringFault::Configure(const FName InModuleInstanceId)
{
	ModuleInstanceId = InModuleInstanceId;
}

void AWiringFault::BeginPlay()
{
	Super::BeginPlay();

	using namespace WiringFaultPrivate;
	for (UStaticMeshComponent* Cable : Cables)
	{
		TintMesh(Cable, HarnessColor);
	}
	TintMesh(SootMesh, SootColor);
	TintMesh(ContactMesh, ContactColor);
	for (UStaticMeshComponent* Spark : Sparks)
	{
		TintMesh(Spark, SparkColor);
	}
	for (UStaticMeshComponent* Flame : Flames)
	{
		TintMesh(Flame, FireColor);
	}

	TryRegisterBreak();
	ApplyVisual(0.0f);
}

void AWiringFault::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TryRegisterBreak();

	if (bRegistered)
	{
		if (UWorld* World = GetWorld())
		{
			if (const UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>())
			{
				if (Power->IsBound() && !Power->IsWiringBroken(ModuleInstanceId))
				{
					UE_LOG(LogTemp, Log, TEXT("WiringFault: harness repaired in %s"), *ModuleInstanceId.ToString());
					Destroy();
					return;
				}
			}
		}
	}

	ApplyVisual(DeltaSeconds);
}

bool AWiringFault::ApplyExtinguish(const float DeltaSeconds)
{
	UWorld* World = GetWorld();
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || ModuleInstanceId.IsNone())
	{
		return false;
	}
	return Power->ApplyExtinguish(ModuleInstanceId, DeltaSeconds);
}

bool AWiringFault::ApplyService(const float DeltaSeconds, const float RateScale)
{
	UWorld* World = GetWorld();
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || ModuleInstanceId.IsNone())
	{
		return false;
	}
	return Power->ApplyServiceRepair(ModuleInstanceId, DeltaSeconds, RateScale);
}

void AWiringFault::TryRegisterBreak()
{
	if (bRegistered || ModuleInstanceId.IsNone())
	{
		return;
	}

	UWorld* World = GetWorld();
	UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	if (!Power || !Power->IsBound())
	{
		return;
	}

	if (Power->SetWiringBroken(ModuleInstanceId, true))
	{
		bRegistered = true;
		UE_LOG(LogTemp, Log, TEXT("WiringFault: torn harness in %s"), *ModuleInstanceId.ToString());
	}
}

void AWiringFault::ApplyVisual(const float DeltaSeconds)
{
	VisualTime += FMath::Max(0.0f, DeltaSeconds);

	bool bSpark = false;
	bool bFire = false;
	if (bRegistered)
	{
		if (UWorld* World = GetWorld())
		{
			if (const UShipPowerSubsystem* Power = World->GetSubsystem<UShipPowerSubsystem>())
			{
				bFire = Power->IsModuleOnFire(ModuleInstanceId);
				bSpark = !bFire && Power->IsSparking(ModuleInstanceId);
			}
		}
	}

	if (bSpark && !bSawSpark)
	{
		UE_LOG(LogTemp, Log, TEXT("WiringFault: sparking in %s"), *ModuleInstanceId.ToString());
	}
	else if (!bSpark && bSawSpark && !bFire)
	{
		UE_LOG(LogTemp, Log, TEXT("WiringFault: spark out in %s, harness stays"), *ModuleInstanceId.ToString());
	}
	if (bFire && !bSawFire)
	{
		UE_LOG(LogTemp, Log, TEXT("WiringFault: fire in %s"), *ModuleInstanceId.ToString());
	}
	else if (!bFire && bSawFire)
	{
		UE_LOG(LogTemp, Log, TEXT("WiringFault: fire out in %s"), *ModuleInstanceId.ToString());
	}
	bSawSpark = bSpark;
	bSawFire = bFire;

	for (int32 Index = 0; Index < Sparks.Num(); ++Index)
	{
		UStaticMeshComponent* Spark = Sparks[Index];
		if (!Spark || !SparkBases.IsValidIndex(Index))
		{
			continue;
		}
		Spark->SetVisibility(bSpark);
		Spark->SetHiddenInGame(!bSpark);
		if (!bSpark)
		{
			continue;
		}
		const float Phase = VisualTime * 46.0f + Index * 1.7f;
		const FVector Jitter(
			FMath::Sin(Phase) * 2.5f,
			FMath::Cos(Phase * 1.3f) * 2.0f,
			FMath::Sin(Phase * 1.8f) * 3.0f);
		Spark->SetRelativeLocation(SparkBases[Index] + Jitter);
		const float Flicker = 0.6f + 0.4f * FMath::Abs(FMath::Sin(Phase * 2.0f));
		Spark->SetRelativeScale3D(FVector(0.02f * Flicker));
	}

	if (SparkLight)
	{
		SparkLight->SetVisibility(bSpark);
		SparkLight->SetIntensity(bSpark ? 5000.0f + 4500.0f * FMath::Abs(FMath::Sin(VisualTime * 55.0f)) : 0.0f);
	}

	for (int32 Index = 0; Index < Flames.Num(); ++Index)
	{
		UStaticMeshComponent* Flame = Flames[Index];
		if (!Flame || !FlameBases.IsValidIndex(Index))
		{
			continue;
		}
		Flame->SetVisibility(bFire);
		Flame->SetHiddenInGame(!bFire);
		if (!bFire)
		{
			continue;
		}
		const float Cycle = FMath::Frac(VisualTime * 0.85f + Index * 0.17f);
		const float Height = Cycle * 36.0f;
		const float Width = FMath::Sin(Cycle * PI) * (0.05f + Index * 0.008f);
		Flame->SetRelativeLocation(FlameBases[Index] + FVector(0.0f, -Cycle * 4.0f, Height));
		Flame->SetRelativeScale3D(FVector(FMath::Max(Width, 0.01f), FMath::Max(Width, 0.01f), 0.08f + Cycle * 0.06f));
	}

	if (FireLight)
	{
		FireLight->SetVisibility(bFire);
		const float Flicker = 0.75f + 0.25f * FMath::Sin(VisualTime * 17.0f);
		FireLight->SetIntensity(bFire ? 16000.0f * Flicker : 0.0f);
	}
}

void AWiringFault::TintMesh(UStaticMeshComponent* Mesh, const FLinearColor& Color) const
{
	if (!Mesh)
	{
		return;
	}

	UMaterialInterface* Source = Mesh->GetMaterial(0);
	if (!Source)
	{
		Source = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (!Source)
	{
		return;
	}

	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Source, const_cast<AWiringFault*>(this));
	Mid->SetVectorParameterValue(TEXT("Color"), Color);
	Mid->SetVectorParameterValue(TEXT("BaseColor"), Color);
	Mesh->SetMaterial(0, Mid);
}
