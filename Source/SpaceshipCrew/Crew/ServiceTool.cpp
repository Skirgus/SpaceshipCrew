#include "ServiceTool.h"

#include "ReactorMachine.h"
#include "ShipModule/ShipOxygenSubsystem.h"
#include "WiringFault.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace ServiceToolPrivate
{
	static void KeepPickupReach(UBoxComponent* Volume, const FVector& MeshScale)
	{
		if (!Volume)
		{
			return;
		}
		Volume->SetRelativeScale3D(FVector(
			1.0f / FMath::Max(MeshScale.X, 0.01f),
			1.0f / FMath::Max(MeshScale.Y, 0.01f),
			1.0f / FMath::Max(MeshScale.Z, 0.01f)));
		Volume->SetRelativeLocation(FVector::ZeroVector);
		Volume->SetBoxExtent(FVector(46.0f, 46.0f, 56.0f));
	}

	static UMaterialInterface* FindBaseMaterial()
	{
		if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(
				nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			return Mat;
		}
		return LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"));
	}
}

AServiceTool::AServiceTool()
{
	DisplayName = NSLOCTEXT("SpaceshipCrew", "ServiceTool_Name", "Сервисный инструмент");
	bPrimaryUseIsHeld = true;
	bRepairsModuleDamage = false;
	bAimsOnSecondaryHold = true;
	bSupportsSecondaryAction = true;

	const FVector MeshScale(0.055f, 0.055f, 0.30f);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CylinderMesh.Succeeded() && DisplayMesh)
	{
		DisplayMesh->SetStaticMesh(CylinderMesh.Object);
		DisplayMesh->SetRelativeScale3D(MeshScale);
	}
	ServiceToolPrivate::KeepPickupReach(InteractionVolume, MeshScale);

	if (CubeMesh.Succeeded())
	{
		ArcSegments.Reserve(ArcSegmentCount);
		for (int32 Index = 0; Index < ArcSegmentCount; ++Index)
		{
			UStaticMeshComponent* Segment = CreateDefaultSubobject<UStaticMeshComponent>(
				*FString::Printf(TEXT("ServiceArc_%d"), Index));
			Segment->SetupAttachment(DisplayMesh);
			Segment->SetStaticMesh(CubeMesh.Object);
			Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Segment->SetCastShadow(false);
			Segment->SetVisibility(false);
			Segment->SetHiddenInGame(true);
			Segment->SetAbsolute(true, true, true);
			ArcSegments.Add(Segment);
		}
	}

	if (EffectAnchor)
	{
		EffectAnchor->SetRelativeLocation(FVector(0.0f, 0.0f, TipLocalZ));
	}
}

void AServiceTool::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInterface* Source = ServiceToolPrivate::FindBaseMaterial())
	{
		ArcMaterial = UMaterialInstanceDynamic::Create(Source, this);
		const FLinearColor ArcColor(0.25f, 0.85f, 1.0f);
		ArcMaterial->SetVectorParameterValue(TEXT("Color"), ArcColor);
		ArcMaterial->SetVectorParameterValue(TEXT("BaseColor"), ArcColor);
		ArcMaterial->SetScalarParameterValue(TEXT("EmissiveStrength"), 12.0f);
		for (UStaticMeshComponent* Segment : ArcSegments)
		{
			if (Segment)
			{
				Segment->SetMaterial(0, ArcMaterial);
			}
		}
	}
}

float AServiceTool::RepairRateScale(const bool bPumpedOut)
{
	return bPumpedOut ? VacuumRepairRate : 1.0f;
}

bool AServiceTool::CanAffectTarget(const AActor* Target) const
{
	return Cast<AWiringFault>(Target) != nullptr || Cast<AReactorMachine>(Target) != nullptr;
}

FVector AServiceTool::GetTipWorldLocation() const
{
	if (EffectAnchor)
	{
		return EffectAnchor->GetComponentLocation();
	}
	if (USceneComponent* Root = GetRootComponent())
	{
		return Root->GetComponentTransform().TransformPosition(FVector(0.0f, 0.0f, TipLocalZ));
	}
	return GetActorLocation();
}

void AServiceTool::AimTipAtView(APawn* User)
{
	USceneComponent* Root = GetRootComponent();
	if (!Root || !User || !Root->GetAttachParent())
	{
		return;
	}

	Root->SetRelativeLocationAndRotation(CachedGripLocalOffset + HeldRelativeLocation, UseRelativeRotation);

	UWorld* World = User->GetWorld();
	if (!World)
	{
		return;
	}

	FVector ViewLocation = User->GetPawnViewLocation();
	FRotator ViewRotation = User->GetControlRotation();
	if (APlayerController* PC = Cast<APlayerController>(User->GetController()))
	{
		PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
	}

	const FVector TraceEnd = ViewLocation + ViewRotation.Vector() * 10000.0f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ServiceToolAim), false, User);
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(User);
	FHitResult ViewHit;
	const FVector AimPoint = World->LineTraceSingleByChannel(
		ViewHit, ViewLocation, TraceEnd, ECC_Visibility, Params)
		? ViewHit.ImpactPoint
		: TraceEnd;

	const FQuat BaseWorld = Root->GetComponentQuat();
	const FVector TipPoint = GetTipWorldLocation();
	const FVector Desired = (AimPoint - TipPoint).GetSafeNormal();
	const FVector Tip = BaseWorld.RotateVector(FVector::UpVector);
	if (Desired.IsNearlyZero() || Tip.IsNearlyZero())
	{
		return;
	}

	const float Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(Tip, Desired), -1.0f, 1.0f));
	const float MaxAngle = FMath::DegreesToRadians(75.0f);
	FQuat Swing = FQuat::Identity;
	if (Angle > MaxAngle)
	{
		const FVector Axis = FVector::CrossProduct(Tip, Desired).GetSafeNormal();
		Swing = Axis.IsNearlyZero() ? FQuat::Identity : FQuat(Axis, MaxAngle);
	}
	else if (Angle > KINDA_SMALL_NUMBER)
	{
		Swing = FQuat::FindBetweenNormals(Tip, Desired);
	}

	Root->SetWorldRotation(Swing * BaseWorld);
}

void AServiceTool::UpdateServiceArc(const FVector& TipWorld, const FVector& TargetWorld)
{
	if (ArcSegments.Num() == 0)
	{
		return;
	}

	const FVector Delta = TargetWorld - TipWorld;
	const float Length = Delta.Size();
	if (Length < 2.0f)
	{
		HideServiceArc();
		return;
	}

	const FVector Direction = Delta / Length;
	FVector Side = FVector::CrossProduct(Direction, FVector::UpVector);
	if (Side.SizeSquared() < KINDA_SMALL_NUMBER)
	{
		Side = FVector::CrossProduct(Direction, FVector::RightVector);
	}
	Side.Normalize();
	const FVector Up = FVector::CrossProduct(Side, Direction).GetSafeNormal();

	const int32 PointCount = ArcSegmentCount + 1;
	TArray<FVector, TInlineAllocator<16>> Points;
	Points.SetNum(PointCount);
	Points[0] = TipWorld;
	Points[PointCount - 1] = TargetWorld;

	const float Jitter = FMath::Clamp(Length * 0.08f, 2.0f, 10.0f);
	const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	for (int32 Index = 1; Index < PointCount - 1; ++Index)
	{
		const float Alpha = static_cast<float>(Index) / static_cast<float>(ArcSegmentCount);
		const float Envelope = FMath::Sin(Alpha * PI);
		const float WaveA = FMath::Sin(Time * 38.0f + Index * 1.7f);
		const float WaveB = FMath::Cos(Time * 51.0f + Index * 2.3f);
		Points[Index] = FMath::Lerp(TipWorld, TargetWorld, Alpha)
			+ Side * (WaveA * Jitter * Envelope)
			+ Up * (WaveB * Jitter * 0.65f * Envelope);
	}

	for (int32 Index = 0; Index < ArcSegmentCount; ++Index)
	{
		UStaticMeshComponent* Segment = ArcSegments[Index];
		if (!Segment)
		{
			continue;
		}

		const FVector Start = Points[Index];
		const FVector End = Points[Index + 1];
		const FVector SegDelta = End - Start;
		const float SegLen = SegDelta.Size();
		if (SegLen < 0.5f)
		{
			Segment->SetVisibility(false);
			Segment->SetHiddenInGame(true);
			continue;
		}

		const FVector Mid = (Start + End) * 0.5f;
		const FRotator Rot = FRotationMatrix::MakeFromZ(SegDelta / SegLen).Rotator();
		const float Thickness = 0.7f + 0.35f * FMath::Abs(FMath::Sin(Time * 60.0f + Index));
		Segment->SetWorldLocationAndRotation(Mid, Rot);
		Segment->SetWorldScale3D(FVector(Thickness / 100.0f, Thickness / 100.0f, SegLen / 100.0f));
		Segment->SetHiddenInGame(false);
		Segment->SetVisibility(true);
	}

	if (UseLightComponent)
	{
		UseLightComponent->SetLightColor(FLinearColor(0.35f, 0.85f, 1.0f));
		UseLightComponent->SetIntensity(2200.0f + 800.0f * FMath::Abs(FMath::Sin(Time * 40.0f)));
		UseLightComponent->SetAttenuationRadius(140.0f);
		UseLightComponent->SetVisibility(true);
	}
}

void AServiceTool::HideServiceArc()
{
	for (UStaticMeshComponent* Segment : ArcSegments)
	{
		if (Segment)
		{
			Segment->SetVisibility(false);
			Segment->SetHiddenInGame(true);
		}
	}
}

void AServiceTool::UpdateUseAim(APawn* User)
{
	AimTipAtView(User);
}

void AServiceTool::OnPrimaryUse_Implementation(APawn* User)
{
	Super::OnPrimaryUse_Implementation(User);
	AimTipAtView(User);
	if (UseLightComponent)
	{
		UseLightComponent->SetLightColor(FLinearColor(0.35f, 0.85f, 1.0f));
		UseLightComponent->SetIntensity(1600.0f);
		UseLightComponent->SetAttenuationRadius(120.0f);
	}
	if (UseFlameMesh)
	{
		UseFlameMesh->SetVisibility(false);
		UseFlameMesh->SetHiddenInGame(true);
	}
}

void AServiceTool::TickPrimaryUse_Implementation(APawn* User, const float DeltaSeconds)
{
	if (!User || DeltaSeconds <= 0.0f)
	{
		HideServiceArc();
		return;
	}

	KeepUseMontage(User);
	AimTipAtView(User);

	FHitResult Hit;
	AReactorMachine* Machine = nullptr;
	if (!TraceFromPawnView(User, UseTraceDistance, Hit)
		|| !(Cast<AWiringFault>(Hit.GetActor()) || (Machine = AReactorMachine::ResolveFromHit(Hit))))
	{
		HideServiceArc();
		return;
	}

	const UWorld* World = GetWorld();
	const UShipOxygenSubsystem* Oxygen = World ? World->GetSubsystem<UShipOxygenSubsystem>() : nullptr;
	const FVector TipWorld = GetTipWorldLocation();
	UpdateServiceArc(TipWorld, Hit.ImpactPoint);

	if (AWiringFault* Fault = Cast<AWiringFault>(Hit.GetActor()))
	{
		const bool bPumpedOut = Oxygen && Oxygen->IsModulePumpedOut(Fault->GetModuleInstanceId());
		Fault->ApplyService(DeltaSeconds, RepairRateScale(bPumpedOut));
		return;
	}

	if (Machine)
	{
		const bool bPumpedOut = Oxygen && Oxygen->IsModulePumpedOut(Machine->GetModuleInstanceId());
		Machine->ApplyService(DeltaSeconds, RepairRateScale(bPumpedOut));
	}
}

void AServiceTool::EndPrimaryUse_Implementation(APawn* User)
{
	HideServiceArc();
	Super::EndPrimaryUse_Implementation(User);
}
