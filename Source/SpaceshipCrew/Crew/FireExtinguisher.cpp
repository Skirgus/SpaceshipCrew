#include "FireExtinguisher.h"

#include "ReactorMachine.h"
#include "WiringFault.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace FireExtinguisherPrivate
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
}

AFireExtinguisher::AFireExtinguisher()
{
	DisplayName = NSLOCTEXT("SpaceshipCrew", "Extinguisher_Name", "Огнетушитель");
	bPrimaryUseIsHeld = true;
	bRepairsModuleDamage = false;
	bAimsOnSecondaryHold = true;
	bSupportsSecondaryAction = true;

	const FVector MeshScale(0.09f, 0.09f, 0.42f);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMesh.Succeeded() && DisplayMesh)
	{
		DisplayMesh->SetStaticMesh(CylinderMesh.Object);
		DisplayMesh->SetRelativeScale3D(MeshScale);
	}
	FireExtinguisherPrivate::KeepPickupReach(InteractionVolume, MeshScale);
}

bool AFireExtinguisher::CanAffectTarget(const AActor* Target) const
{
	return Cast<AWiringFault>(Target) != nullptr || Cast<AReactorMachine>(Target) != nullptr;
}

void AFireExtinguisher::AimNozzleAtView(APawn* User)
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
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ExtinguisherAim), false, User);
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(User);
	FHitResult ViewHit;
	const FVector AimPoint = World->LineTraceSingleByChannel(
		ViewHit, ViewLocation, TraceEnd, ECC_Visibility, Params)
		? ViewHit.ImpactPoint
		: TraceEnd;

	const FQuat BaseWorld = Root->GetComponentQuat();
	// Раструб — локальный +Z, чуть впереди хвата. Цель считаем от него, не от ладони.
	const FVector Horn = Root->GetComponentLocation() + BaseWorld.RotateVector(FVector(0.0f, 4.2f, 22.0f));
	const FVector Desired = (AimPoint - Horn).GetSafeNormal();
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

	// Кват в мир, без разложения в эйлеры: иначе баллон переворачивается дном вперёд.
	Root->SetWorldRotation(Swing * BaseWorld);
}

void AFireExtinguisher::UpdateUseAim(APawn* User)
{
	AimNozzleAtView(User);
}

void AFireExtinguisher::OnPrimaryUse_Implementation(APawn* User)
{
	Super::OnPrimaryUse_Implementation(User);
	if (UseLightComponent)
	{
		UseLightComponent->SetLightColor(FLinearColor(0.82f, 0.92f, 1.0f));
		UseLightComponent->SetIntensity(1600.0f);
		UseLightComponent->SetAttenuationRadius(160.0f);
	}
	AimNozzleAtView(User);
}

void AFireExtinguisher::TickPrimaryUse_Implementation(APawn* User, const float DeltaSeconds)
{
	if (!User || DeltaSeconds <= 0.0f)
	{
		return;
	}

	KeepUseMontage(User);
	AimNozzleAtView(User);
	if (UseFlameMesh && UseFlameMesh->GetStaticMesh())
	{
		UseFlameMesh->SetHiddenInGame(false);
		UseFlameMesh->SetVisibility(true);
	}

	FHitResult Hit;
	if (!TraceFromPawnView(User, UseTraceDistance, Hit))
	{
		return;
	}

	if (AWiringFault* Fault = Cast<AWiringFault>(Hit.GetActor()))
	{
		Fault->ApplyExtinguish(DeltaSeconds);
		return;
	}

	if (AReactorMachine* Machine = AReactorMachine::ResolveFromHit(Hit))
	{
		Machine->ApplyExtinguish(DeltaSeconds);
	}
}

void AFireExtinguisher::EndPrimaryUse_Implementation(APawn* User)
{
	Super::EndPrimaryUse_Implementation(User);
}
