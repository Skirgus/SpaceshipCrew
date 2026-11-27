#include "ModuleDamage.h"

#include "ShipModule/ShipOxygenSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "UObject/ConstructorHelpers.h"

AHullBreach::AHullBreach()
{
}

AModuleDamage::AModuleDamage()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	BreachMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BreachMesh"));
	BreachMesh->SetupAttachment(SceneRoot);
	BreachMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BreachMesh->SetGenerateOverlapEvents(false);
	BreachMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneMesh.Succeeded())
	{
		BreachMesh->SetStaticMesh(PlaneMesh.Object);
	}
	// Плоскость лежит в XY, нормаль +Z. Roll 90° кладёт её на стену, лицом в комнату (−Y).
	BreachMesh->SetRelativeRotation(FRotator(0.0f, 0.0f, 90.0f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	RepairVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("RepairVolume"));
	RepairVolume->SetupAttachment(SceneRoot);
	RepairVolume->SetBoxExtent(FVector(55.0f, 40.0f, 55.0f));
	// Дыра в нуле на стене. Объём луча в комнате (−Y), перед пластиной.
	RepairVolume->SetRelativeLocation(FVector(0.0f, -55.0f, 0.0f));
	RepairVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	RepairVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	RepairVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	RepairVolume->SetGenerateOverlapEvents(false);
	RepairVolume->SetHiddenInGame(true);

	LeakVFX = CreateDefaultSubobject<UNiagaraComponent>(TEXT("LeakVFX"));
	LeakVFX->SetupAttachment(SceneRoot);
	LeakVFX->SetAutoActivate(false);

	LeakLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("LeakLight"));
	LeakLight->SetupAttachment(SceneRoot);
	LeakLight->SetIntensity(0.0f);
	LeakLight->SetVisibility(false);
	LeakLight->SetCastShadows(false);

	AirStreaks.Reserve(AirStreakCount);
	for (int32 Index = 0; Index < AirStreakCount; ++Index)
	{
		UStaticMeshComponent* Streak = CreateDefaultSubobject<UStaticMeshComponent>(
			*FString::Printf(TEXT("AirStreak_%d"), Index));
		Streak->SetupAttachment(SceneRoot);
		Streak->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Streak->SetGenerateOverlapEvents(false);
		Streak->SetCastShadow(false);
		if (CubeMesh.Succeeded())
		{
			Streak->SetStaticMesh(CubeMesh.Object);
		}
		AirStreaks.Add(Streak);
	}
}

void AModuleDamage::Configure(const FName InModuleInstanceId, const int32 InSeverity)
{
	ModuleInstanceId = InModuleInstanceId;
	Severity = FMath::Clamp(InSeverity, 0, 5);
	RepairProgress = 0.0f;
}

void AModuleDamage::BeginPlay()
{
	Super::BeginPlay();
	Severity = FMath::Clamp(Severity, 0, 5);
	SetupBreachSurface();
	SilenceFountain();
	EnsureVisualMaterial();
	StreakStates.SetNum(AirStreaks.Num());
	for (int32 Index = 0; Index < StreakStates.Num(); ++Index)
	{
		RespawnStreak(Index);
		StreakStates[Index].Age = StreakStates[Index].Duration * (static_cast<float>(Index) / FMath::Max(1, StreakStates.Num()));
	}
	ApplySeverityVisual();
	PublishLeak();
	OnSeverityChanged(Severity);
}

void AModuleDamage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UShipOxygenSubsystem* Oxygen = World->GetSubsystem<UShipOxygenSubsystem>())
		{
			if (!ModuleInstanceId.IsNone())
			{
				Oxygen->SetBreachDrain(ModuleInstanceId, 0.0f);
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AModuleDamage::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateAirflow(DeltaSeconds);
}

float AModuleDamage::LeakRateForSeverity(const int32 InSeverity)
{
	switch (InSeverity)
	{
	case 1: return 1.0f;
	case 2: return 2.0f;
	case 3: return 4.0f;
	case 4: return 8.0f;
	case 5: return 12.0f;
	default: return 0.0f;
	}
}

bool AModuleDamage::AdvanceRepair(
	int32& InSeverity,
	float& InRepairProgress,
	const float DeltaSeconds,
	const float SecondsPerLevel)
{
	if (InSeverity <= 0 || DeltaSeconds <= 0.0f || SecondsPerLevel <= 0.0f)
	{
		return false;
	}

	const int32 SeverityBefore = InSeverity;
	InRepairProgress += DeltaSeconds / SecondsPerLevel;
	while (InRepairProgress >= 1.0f && InSeverity > 0)
	{
		InRepairProgress -= 1.0f;
		--InSeverity;
	}

	if (InSeverity <= 0)
	{
		InSeverity = 0;
		InRepairProgress = 0.0f;
	}

	return InSeverity != SeverityBefore;
}

float AModuleDamage::GetOpenness() const
{
	if (Severity <= 0)
	{
		return 0.0f;
	}

	return FMath::Clamp((static_cast<float>(Severity) - RepairProgress) / 5.0f, 0.0f, 1.0f);
}

void AModuleDamage::ApplyRepair(const float DeltaSeconds)
{
	if (Severity <= 0 || DeltaSeconds <= 0.0f)
	{
		return;
	}

	const bool bLevelDropped = AdvanceRepair(Severity, RepairProgress, DeltaSeconds, SecondsToRepairOneLevel);
	ApplySeverityVisual();
	if (!bLevelDropped)
	{
		return;
	}

	OnSeverityChanged(Severity);
	PublishLeak();
}

float AModuleDamage::GetLeakRatePerSecond_Implementation() const
{
	return LeakRateForSeverity(Severity);
}

void AModuleDamage::OnSeverityChanged_Implementation(const int32 NewSeverity)
{
	(void)NewSeverity;
}

void AModuleDamage::SetupBreachSurface()
{
	if (BreachMesh)
	{
		if (UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
		{
			BreachMesh->SetStaticMesh(Plane);
		}
		BreachMesh->SetRelativeRotation(FRotator(0.0f, 0.0f, 90.0f));
		BreachMesh->SetCastShadow(false);
		if (UMaterialInterface* Hole = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/Damage/M_HullBreach.M_HullBreach")))
		{
			BreachMesh->SetMaterial(0, Hole);
		}
	}

	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		for (UStaticMeshComponent* Streak : AirStreaks)
		{
			if (Streak)
			{
				Streak->SetStaticMesh(Cube);
			}
		}
	}

	bAirflowMaterialReady = false;
	if (UMaterialInterface* StreakMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/Damage/M_AirflowStreak.M_AirflowStreak")))
	{
		bAirflowMaterialReady = true;
		for (UStaticMeshComponent* Streak : AirStreaks)
		{
			if (Streak)
			{
				Streak->SetMaterial(0, StreakMat);
				Streak->SetCastShadow(false);
			}
		}
	}
}

void AModuleDamage::SilenceFountain()
{
	if (!LeakVFX)
	{
		return;
	}

	LeakVFX->Deactivate();
	LeakVFX->SetAsset(nullptr);
	LeakVFX->SetVisibility(false);
}

void AModuleDamage::EnsureVisualMaterial()
{
	if (!BreachMesh || BreachMID)
	{
		return;
	}

	if (UMaterialInterface* Source = BreachMesh->GetMaterial(0))
	{
		BreachMID = UMaterialInstanceDynamic::Create(Source, this);
		BreachMesh->SetMaterial(0, BreachMID);
	}
}

void AModuleDamage::RespawnStreak(const int32 Index)
{
	if (!StreakStates.IsValidIndex(Index))
	{
		return;
	}

	const float Open = FMath::Max(GetOpenness(), 0.15f);
	const float Reach = FMath::Lerp(55.0f, 150.0f, Open);
	const float Spread = FMath::Lerp(8.0f, 26.0f, Open);
	const float Angle = (static_cast<float>(Index) / static_cast<float>(FMath::Max(1, AirStreakCount))) * 2.0f * PI;
	FAirStreakState& State = StreakStates[Index];
	State.Start = FVector(FMath::Cos(Angle) * Spread, -Reach, FMath::Sin(Angle) * Spread);
	State.Duration = FMath::Lerp(0.95f, 0.42f, Open);
	State.Age = 0.0f;
}

void AModuleDamage::UpdateAirflow(const float DeltaSeconds)
{
	// Пока ступень не ноль, поток виден. Порог по открытости гасил его
	// на последней доле уровня, и пластина выглядела уже заделанной.
	const bool bShow = bAirflowMaterialReady && Severity > 0;
	for (int32 Index = 0; Index < AirStreaks.Num(); ++Index)
	{
		UStaticMeshComponent* Streak = AirStreaks[Index];
		if (!Streak)
		{
			continue;
		}

		Streak->SetVisibility(bShow);
		Streak->SetHiddenInGame(!bShow);
		if (!bShow || !StreakStates.IsValidIndex(Index))
		{
			continue;
		}

		FAirStreakState& State = StreakStates[Index];
		State.Age += DeltaSeconds;
		if (State.Age >= State.Duration)
		{
			RespawnStreak(Index);
		}

		const float Alpha = FMath::Clamp(State.Age / FMath::Max(State.Duration, 0.05f), 0.0f, 1.0f);
		const FVector End(State.Start.X * 0.05f, -1.5f, State.Start.Z * 0.05f);
		const FVector Position = FMath::Lerp(State.Start, End, Alpha);
		const FVector Direction = (End - State.Start).GetSafeNormal();
		const float Dash = FMath::Sin(Alpha * PI);
		Streak->SetRelativeLocation(Position);
		Streak->SetRelativeRotation(FRotationMatrix::MakeFromY(Direction).Rotator());
		Streak->SetRelativeScale3D(FVector(0.012f * Dash, 0.22f, 0.012f * Dash));
	}
}

void AModuleDamage::ApplySeverityVisual()
{
	const float Open = GetOpenness();
	// Ступень 1 при прогрессе 0.9 уже даёт открытость 0.02. Если спрятать
	// пластину и выключить объём раньше нуля, луч не добирает уровень,
	// а шаг сценария ждёт ступень 0.
	const bool bVisible = Severity > 0;
	if (BreachMID)
	{
		BreachMID->SetScalarParameterValue(TEXT("DamageSeverity"), Open * 5.0f);
	}

	if (BreachMesh)
	{
		BreachMesh->SetVisibility(bVisible);
		BreachMesh->SetHiddenInGame(!bVisible);
		if (bVisible)
		{
			// Плоскость 100×100 см. Масштаб в локальных XY — диаметр дыры на стене.
			const float Diameter = FMath::Lerp(18.0f, 78.0f, Open);
			BreachMesh->SetRelativeScale3D(FVector(Diameter / 100.0f, Diameter / 100.0f, 1.0f));
		}
	}

	if (LeakLight)
	{
		LeakLight->SetVisibility(false);
		LeakLight->SetIntensity(0.0f);
	}

	if (LeakVFX)
	{
		LeakVFX->Deactivate();
		LeakVFX->SetVisibility(false);
	}

	if (RepairVolume)
	{
		RepairVolume->SetCollisionEnabled(
			bVisible ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
		const float Reach = FMath::Lerp(28.0f, 50.0f, Open);
		RepairVolume->SetBoxExtent(FVector(Reach, 36.0f, Reach));
	}
}

void AModuleDamage::PublishLeak() const
{
	if (ModuleInstanceId.IsNone())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (UShipOxygenSubsystem* Oxygen = World->GetSubsystem<UShipOxygenSubsystem>())
	{
		Oxygen->SetBreachDrain(ModuleInstanceId, GetLeakRatePerSecond());
	}
}
