#include "ModuleDoor.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

AModuleDoor::AModuleDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	LeftLeaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftLeaf"));
	LeftLeaf->SetupAttachment(SceneRoot);
	LeftLeaf->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RightLeaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightLeaf"));
	RightLeaf->SetupAttachment(SceneRoot);
	RightLeaf->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RightLeaf->SetRelativeScale3D(FVector(-1.0f, 1.0f, 1.0f));

	PassageBlocker = CreateDefaultSubobject<UBoxComponent>(TEXT("PassageBlocker"));
	PassageBlocker->SetupAttachment(SceneRoot);
	PassageBlocker->SetBoxExtent(PassageHalfExtent);
	PassageBlocker->SetCollisionProfileName(TEXT("BlockAll"));
	PassageBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PassageBlocker->SetHiddenInGame(true);
	PassageBlocker->SetVisibility(false);

	bTargetOpen = bStartOpen;
	SlideAlpha = bStartOpen ? 1.0f : 0.0f;
}

void AModuleDoor::BeginPlay()
{
	Super::BeginPlay();
	EnsureInitialized();
}

void AModuleDoor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyPanels();
	Super::EndPlay(EndPlayReason);
}

void AModuleDoor::SetPanelSides(const bool bPositiveY, const bool bNegativeY)
{
	if (bInitialized)
	{
		return;
	}
	bSpawnPanelPositiveY = bPositiveY;
	bSpawnPanelNegativeY = bNegativeY;
}

void AModuleDoor::SetPanelOffsets(const float PositiveLocalY, const float NegativeLocalY)
{
	if (bInitialized)
	{
		return;
	}
	PanelPositiveY = PositiveLocalY;
	PanelNegativeY = NegativeLocalY;
}

void AModuleDoor::EnsureInitialized()
{
	if (bInitialized)
	{
		return;
	}
	bInitialized = true;
	bTargetOpen = bStartOpen;
	SlideAlpha = bStartOpen ? 1.0f : 0.0f;
	if (PassageBlocker)
	{
		PassageBlocker->SetBoxExtent(PassageHalfExtent);
	}
	ApplySlide();
	SpawnPanels();
}

void AModuleDoor::SetDoorOpen(const bool bOpen)
{
	EnsureInitialized();
	if (bTargetOpen == bOpen && !bSliding)
	{
		return;
	}
	bTargetOpen = bOpen;
	bSliding = true;
	SetActorTickEnabled(true);
	OnDoorStateChanged.Broadcast(bTargetOpen);
}

void AModuleDoor::ToggleDoor()
{
	SetDoorOpen(!bTargetOpen);
}

FName AModuleDoor::GetModuleForPanelSide(const float PanelSideSign) const
{
	return PanelSideSign >= 0.0f ? OxygenModuleA : OxygenModuleB;
}

void AModuleDoor::SetOxygenConnection(
	const FName InModuleA,
	const FName InModuleB,
	const bool bInAirtightWhenClosed,
	const bool bInAffectsOxygenVolume)
{
	OxygenModuleA = InModuleA;
	OxygenModuleB = InModuleB;
	bOxygenAirtightWhenClosed = bInAirtightWhenClosed;
	bOxygenAffectsVolume = bInAffectsOxygenVolume;
}

bool AModuleDoor::HasOxygenConnection() const
{
	return bOxygenAffectsVolume && !OxygenModuleA.IsNone() && !OxygenModuleB.IsNone();
}

bool AModuleDoor::IsOxygenLinkOpen() const
{
	return !bOxygenAirtightWhenClosed || IsTargetOpen();
}

void AModuleDoor::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bSliding)
	{
		SetActorTickEnabled(false);
		return;
	}

	const float Duration = FMath::Max(SlideDuration, 0.05f);
	const float Step = DeltaSeconds / Duration;
	SlideAlpha = bTargetOpen
		? FMath::Min(1.0f, SlideAlpha + Step)
		: FMath::Max(0.0f, SlideAlpha - Step);
	ApplySlide();

	const bool bArrived = bTargetOpen ? SlideAlpha >= 1.0f : SlideAlpha <= 0.0f;
	if (bArrived)
	{
		bSliding = false;
		SetActorTickEnabled(false);
	}
}

void AModuleDoor::ApplySlide()
{
	const float Offset = LeafClosedOffset + SlideAlpha * LeafSlideDistance;
	if (LeftLeaf)
	{
		LeftLeaf->SetRelativeLocation(FVector(-Offset, 0.0f, 0.0f));
	}
	if (RightLeaf)
	{
		RightLeaf->SetRelativeLocation(FVector(Offset, 0.0f, 0.0f));
	}
	if (PassageBlocker)
	{
		const bool bBlock = SlideAlpha < 0.98f;
		PassageBlocker->SetCollisionEnabled(
			bBlock ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
}

void AModuleDoor::SpawnPanels()
{
	if (!PanelClass)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const auto SpawnSide = [this, World](const float YSign, const float YawDeg, const float LocalY)
	{
		const FTransform Relative(
			FRotator(0.0f, YawDeg, 0.0f),
			FVector(PanelLateralOffset, LocalY, PanelLocalZ));
		const FTransform WorldTransform = Relative * GetActorTransform();

		ADoorControlPanel* Panel = World->SpawnActorDeferred<ADoorControlPanel>(
			PanelClass,
			WorldTransform,
			this,
			nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Panel)
		{
			return;
		}
		Panel->SetControlledDoor(this, YSign);
		Panel->FinishSpawning(WorldTransform);
		Panel->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
		SpawnedPanels.Add(Panel);
	};

	if (bSpawnPanelPositiveY)
	{
		SpawnSide(1.0f, 90.0f, PanelPositiveY);
	}
	if (bSpawnPanelNegativeY)
	{
		SpawnSide(-1.0f, -90.0f, PanelNegativeY);
	}
}

void AModuleDoor::SetBeyondModuleStatus(const float PanelSideSign, const EDoorPanelModuleStatus Status)
{
	const float Side = FMath::Sign(PanelSideSign);
	for (ADoorControlPanel* Panel : SpawnedPanels)
	{
		if (IsValid(Panel) && FMath::Sign(Panel->GetPanelSideSign()) == Side)
		{
			Panel->SetModuleStatus(Status);
		}
	}
}

void AModuleDoor::DestroyPanels()
{
	for (ADoorControlPanel* Panel : SpawnedPanels)
	{
		if (IsValid(Panel))
		{
			Panel->Destroy();
		}
	}
	SpawnedPanels.Reset();
}
