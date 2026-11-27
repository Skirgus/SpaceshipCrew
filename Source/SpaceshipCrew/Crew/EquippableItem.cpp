#include "EquippableItem.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Blueprint/UserWidget.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InventoryComponent.h"
#include "ModuleDamage.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Components/PointLightComponent.h"
#include "SpaceshipCrewCharacter.h"
#include "TimerManager.h"

AEquippableItem::AEquippableItem()
{
	PrimaryActorTick.bCanEverTick = false;

	// DisplayMesh — root, иначе SimulatePhysics/гравитация не работают.
	DisplayMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DisplayMesh"));
	SetRootComponent(DisplayMesh);
	DisplayMesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	DisplayMesh->SetSimulatePhysics(false);
	DisplayMesh->SetEnableGravity(true);
	DisplayMesh->SetNotifyRigidBodyCollision(false);

	SceneRoot = DisplayMesh;

	AnimatedMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("AnimatedMesh"));
	AnimatedMesh->SetupAttachment(DisplayMesh);
	AnimatedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AnimatedMesh->SetVisibility(false);
	AnimatedMesh->SetHiddenInGame(true);

	InteractionVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionVolume"));
	InteractionVolume->SetupAttachment(DisplayMesh);
	InteractionVolume->SetBoxExtent(FVector(50.0f, 50.0f, 60.0f));
	InteractionVolume->SetRelativeLocation(FVector(0.0f, 0.0f, 40.0f));
	InteractionVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionVolume->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	InteractionVolume->SetGenerateOverlapEvents(true);
	InteractionVolume->SetHiddenInGame(true);

	PromptAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("PromptAnchor"));
	PromptAnchor->SetupAttachment(DisplayMesh);

	EffectAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("EffectAnchor"));
	EffectAnchor->SetupAttachment(DisplayMesh);

	UseVFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("UseVFX"));
	UseVFXComponent->SetupAttachment(EffectAnchor);
	UseVFXComponent->SetAutoActivate(false);
	UseVFXComponent->SetAutoDestroy(false);

	UseLightComponent = CreateDefaultSubobject<UPointLightComponent>(TEXT("UseLight"));
	UseLightComponent->SetupAttachment(EffectAnchor);
	UseLightComponent->SetVisibility(false);
	UseLightComponent->SetIntensity(0.0f);
	UseLightComponent->SetAttenuationRadius(120.0f);
	UseLightComponent->SetLightColor(FLinearColor(0.35f, 0.75f, 1.0f));
	UseLightComponent->bUseTemperature = false;

	UseFlameMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("UseFlameMesh"));
	UseFlameMesh->SetupAttachment(EffectAnchor);
	UseFlameMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UseFlameMesh->SetCastShadow(false);
	UseFlameMesh->SetVisibility(false);
	UseFlameMesh->SetHiddenInGame(true);
	UseFlameMesh->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));

	PromptText = NSLOCTEXT("SpaceshipCrew", "Item_Pickup", "Взять");
}

void AEquippableItem::BeginPlay()
{
	Super::BeginPlay();
	if (bRepairsModuleDamage)
	{
		bAimsOnSecondaryHold = true;
		RepairBurnRemaining = FMath::Max(0.1f, RepairBurnSeconds);
		RepairCooldownRemaining = 0.0f;
		bRepairOverheated = false;
	}

	if (AnimatedMesh && AnimatedMesh->GetSkeletalMeshAsset())
	{
		AnimatedMesh->SetVisibility(true);
		AnimatedMesh->SetHiddenInGame(false);
	}

	if (bIsWorldPickup)
	{
		EnableWorldPhysics();
	}
}

bool AEquippableItem::CanInteract_Implementation(APawn* InstigatorPawn) const
{
	if (!bIsWorldPickup || !InstigatorPawn)
	{
		return false;
	}

	if (const ASpaceshipCrewCharacter* Character = Cast<ASpaceshipCrewCharacter>(InstigatorPawn))
	{
		if (Character->IsMovementLockedByEquipment())
		{
			return false;
		}
	}

	const UInventoryComponent* Inventory = InstigatorPawn->FindComponentByClass<UInventoryComponent>();
	if (!Inventory)
	{
		return false;
	}

	for (const FInventoryEntry& Entry : Inventory->GetSlots())
	{
		if (!Entry.ItemClass)
		{
			return true;
		}
	}
	return Inventory->GetSlots().Num() < Inventory->GetCapacity();
}

void AEquippableItem::Interact_Implementation(APawn* InstigatorPawn)
{
	if (!InstigatorPawn || !bIsWorldPickup)
	{
		return;
	}

	UInventoryComponent* Inventory = InstigatorPawn->FindComponentByClass<UInventoryComponent>();
	if (!Inventory)
	{
		return;
	}

	int32 SlotIndex = INDEX_NONE;
	if (!Inventory->TryAddItem(GetClass(), SlotIndex))
	{
		return;
	}

	// Сразу на первый свободный слот хотбара — предмет видно без открытия инвентаря.
	const TArray<int32>& Hotbar = Inventory->GetHotbarSlotIndices();
	for (int32 HotbarIndex = 0; HotbarIndex < Hotbar.Num(); ++HotbarIndex)
	{
		if (Hotbar[HotbarIndex] == INDEX_NONE)
		{
			Inventory->AssignToHotbar(SlotIndex, HotbarIndex);
			break;
		}
	}

	OnPickedUp(InstigatorPawn);
	bIsWorldPickup = false;
	Destroy();
}

FText AEquippableItem::GetInteractPrompt_Implementation(APawn* InstigatorPawn) const
{
	(void)InstigatorPawn;
	return PromptText.IsEmpty()
		? NSLOCTEXT("SpaceshipCrew", "Item_Pickup", "Взять")
		: PromptText;
}

FText AEquippableItem::GetInteractDisplayName_Implementation(APawn* InstigatorPawn) const
{
	(void)InstigatorPawn;
	return DisplayName;
}

FVector AEquippableItem::GetPromptAnchorWorldLocation_Implementation() const
{
	if (PromptAnchor)
	{
		return PromptAnchor->GetComponentLocation();
	}
	if (DisplayMesh)
	{
		return DisplayMesh->GetComponentLocation();
	}
	return GetActorLocation();
}

UPrimitiveComponent* AEquippableItem::GetInteractionPrimitive_Implementation() const
{
	return InteractionVolume;
}

void AEquippableItem::ConfigureAsHeldVisual()
{
	bIsWorldPickup = false;
	DisableWorldPhysics();
	SetActorEnableCollision(false);
	if (InteractionVolume)
	{
		InteractionVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		InteractionVolume->SetGenerateOverlapEvents(false);
	}
	if (DisplayMesh)
	{
		DisplayMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void AEquippableItem::ConfigureAsWorldPickup()
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	bIsWorldPickup = true;
	SetActorEnableCollision(true);
	if (InteractionVolume)
	{
		InteractionVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		InteractionVolume->SetCollisionObjectType(ECC_WorldDynamic);
		InteractionVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
		InteractionVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		InteractionVolume->SetGenerateOverlapEvents(true);
	}
	HideHeldUI();
	EnableWorldPhysics();
}

void AEquippableItem::EnableWorldPhysics()
{
	if (!DisplayMesh)
	{
		return;
	}
	DisplayMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	DisplayMesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	// Capsule push / CharacterMovement physics interaction must not kick tools through walls.
	DisplayMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	DisplayMesh->SetSimulatePhysics(true);
	DisplayMesh->SetEnableGravity(true);
	DisplayMesh->SetMassOverrideInKg(NAME_None, 12.0f, true);
	DisplayMesh->SetLinearDamping(3.5f);
	DisplayMesh->SetAngularDamping(5.0f);
	DisplayMesh->SetAllUseCCD(true);
	DisplayMesh->SetPhysicsMaxAngularVelocityInDegrees(720.0f);
	DisplayMesh->WakeRigidBody();
}

void AEquippableItem::DisableWorldPhysics()
{
	if (!DisplayMesh)
	{
		return;
	}
	DisplayMesh->SetSimulatePhysics(false);
	DisplayMesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
	DisplayMesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
}

FName AEquippableItem::ResolveHandAttachSocket(
	USkeletalMeshComponent* Mesh,
	FName RequestedSocket,
	FVector& OutSocketLocalLocation)
{
	OutSocketLocalLocation = FVector::ZeroVector;
	if (!Mesh)
	{
		return FName(TEXT("hand_r"));
	}

	const bool bLogicalPalm = RequestedSocket == FName(TEXT("grip_r"))
		|| RequestedSocket == FName(TEXT("palm_r"))
		|| RequestedSocket.IsNone();

	if (!bLogicalPalm)
	{
		if (Mesh->DoesSocketExist(RequestedSocket) || Mesh->GetBoneIndex(RequestedSocket) != INDEX_NONE)
		{
			return RequestedSocket;
		}
	}

	const FName HandBone(TEXT("hand_r"));
	const FName MidBone(TEXT("middle_01_r"));
	const int32 HandIdx = Mesh->GetBoneIndex(HandBone);
	const int32 MidIdx = Mesh->GetBoneIndex(MidBone);
	if (HandIdx == INDEX_NONE)
	{
		return HandBone;
	}

	// Центр ладони по пястным костям + чуть внутрь хвата (не к кончикам пальцев).
	if (bLogicalPalm && MidIdx != INDEX_NONE)
	{
		const FTransform HandWorld = Mesh->GetBoneTransform(HandIdx);
		const int32 IdxMeta = Mesh->GetBoneIndex(FName(TEXT("index_metacarpal_r")));
		const int32 MidMeta = Mesh->GetBoneIndex(FName(TEXT("middle_metacarpal_r")));
		const int32 PnkMeta = Mesh->GetBoneIndex(FName(TEXT("pinky_metacarpal_r")));

		FVector PalmWorld;
		if (IdxMeta != INDEX_NONE && MidMeta != INDEX_NONE && PnkMeta != INDEX_NONE)
		{
			const FVector A = Mesh->GetBoneTransform(IdxMeta).GetLocation();
			const FVector B = Mesh->GetBoneTransform(MidMeta).GetLocation();
			const FVector C = Mesh->GetBoneTransform(PnkMeta).GetLocation();
			PalmWorld = (A + B + C) / 3.0f;

			// Нормаль плоскости пясти. Прошлый += уводил на тыл (Y≈-8) → берём противоположный знак.
			const FVector Across = (C - A).GetSafeNormal();
			const FVector Out = (B - HandWorld.GetLocation()).GetSafeNormal();
			FVector IntoPalm = FVector::CrossProduct(Across, Out).GetSafeNormal();
			if (FVector::DotProduct(IntoPalm, HandWorld.GetUnitAxis(EAxis::Z)) > 0.0f)
			{
				IntoPalm *= -1.0f;
			}
			PalmWorld -= IntoPalm * 8.0f;
		}
		else
		{
			const FTransform MidWorld = Mesh->GetBoneTransform(MidIdx);
			PalmWorld = FMath::Lerp(HandWorld.GetLocation(), MidWorld.GetLocation(), 0.40f);
			PalmWorld -= HandWorld.GetUnitAxis(EAxis::Z) * 8.0f;
		}

		OutSocketLocalLocation = HandWorld.InverseTransformPosition(PalmWorld);
		return HandBone;
	}

	if (Mesh->GetBoneIndex(FName(TEXT("middle_metacarpal_r"))) != INDEX_NONE)
	{
		return FName(TEXT("middle_metacarpal_r"));
	}
	return HandBone;
}

void AEquippableItem::AttachToCharacterHand(APawn* OwnerPawn)
{
	ACharacter* Character = Cast<ACharacter>(OwnerPawn);
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh)
	{
		return;
	}

	ConfigureAsHeldVisual();

	FVector SocketLocal = FVector::ZeroVector;
	const FName SocketName = ResolveHandAttachSocket(Mesh, HandSocketName, SocketLocal);

	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	AttachToComponent(
		Mesh,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		SocketName);

	// SocketLocal — позиция «виртуального» grip_r в пространстве hand_r.
	CachedGripLocalOffset = SocketLocal;
	ApplyHeldOrient(false);

	UE_LOG(
		LogTemp,
		Log,
		TEXT("EquippableItem(%s) attach req=%s bone=%s socketLocal=%s heldLoc=%s heldRot=%s useRot=%s"),
		*GetName(),
		*HandSocketName.ToString(),
		*SocketName.ToString(),
		*SocketLocal.ToCompactString(),
		*HeldRelativeLocation.ToCompactString(),
		*HeldRelativeRotation.ToCompactString(),
		*UseRelativeRotation.ToCompactString());
}

void AEquippableItem::ApplyHeldOrient(bool bUsePose)
{
	if (USceneComponent* Root = GetRootComponent())
	{
		const FRotator Rot = bUsePose ? UseRelativeRotation : HeldRelativeRotation;
		Root->SetUsingAbsoluteLocation(false);
		Root->SetUsingAbsoluteRotation(false);
		Root->SetUsingAbsoluteScale(false);
		Root->SetRelativeLocationAndRotation(CachedGripLocalOffset + HeldRelativeLocation, Rot);

		// Mesh tip ≈ local +Z. Log vs owner forward so PIE mistakes are unambiguous.
		if (bUsePose)
		{
			const FVector TipWorld = Root->GetComponentTransform().TransformVectorNoScale(FVector::UpVector).GetSafeNormal();
			FVector CharFwd = FVector::ForwardVector;
			FVector CharUp = FVector::UpVector;
			if (const AActor* OwnerActor = GetOwner())
			{
				CharFwd = OwnerActor->GetActorForwardVector();
				CharUp = OwnerActor->GetActorUpVector();
			}
			const float DotFwd = FVector::DotProduct(TipWorld, CharFwd);
			const float DotUp = FVector::DotProduct(TipWorld, CharUp);
			const float DotRight = FVector::DotProduct(TipWorld, FVector::CrossProduct(CharUp, CharFwd).GetSafeNormal());
			const TCHAR* Facing =
				(DotFwd > 0.55f) ? TEXT("FORWARD") :
				(DotUp > 0.55f) ? TEXT("UP") :
				(DotFwd < -0.35f || (DotUp > 0.2f && DotFwd < 0.2f)) ? TEXT("HEAD/BACK") :
				(FMath::Abs(DotRight) > 0.55f) ? TEXT("SIDEWAYS") : TEXT("MIXED");
			UE_LOG(
				LogTemp,
				Log,
				TEXT("EquippableItem(%s) useOrient tip=%s rot=%s dotF=%.2f dotU=%.2f dotR=%.2f"),
				*GetName(),
				Facing,
				*Rot.ToCompactString(),
				DotFwd,
				DotUp,
				DotRight);
		}
	}
}

void AEquippableItem::OnPickedUp_Implementation(APawn* Picker)
{
	(void)Picker;
}

void AEquippableItem::OnDropped_Implementation(APawn* Dropper)
{
	(void)Dropper;
	DeactivatePrimaryUseVFX();
}

void AEquippableItem::OnEquipped_Implementation(APawn* User)
{
	EquipMontageUser = User;
	PlayCharacterMontage(User, CharacterEquipMontage);
	ShowHeldUI(User);
}

void AEquippableItem::OnUnequipped_Implementation(APawn* User)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RestoreEquipMontageTimerHandle);
	}
	StopCharacterMontage(User, CharacterEquipMontage);
	StopCharacterMontage(User, CharacterUseMontage);
	EquipMontageUser = nullptr;
	DeactivatePrimaryUseVFX();
	HideHeldUI();
}

bool AEquippableItem::CanPrimaryUse_Implementation(APawn* User) const
{
	if (!User || bRepairOverheated)
	{
		return false;
	}
	if (bRepairsModuleDamage && RepairBurnRemaining <= 0.0f)
	{
		return false;
	}
	return true;
}

bool AEquippableItem::AdvanceRepairDuty(
	float& BurnRemaining,
	float& CooldownRemaining,
	bool& bOverheated,
	const float DeltaSeconds,
	const bool bBurning,
	const float BurnSeconds,
	const float CooldownSeconds)
{
	if (bOverheated)
	{
		CooldownRemaining = FMath::Max(0.0f, CooldownRemaining - FMath::Max(0.0f, DeltaSeconds));
		if (CooldownRemaining <= 0.0f)
		{
			bOverheated = false;
			BurnRemaining = FMath::Max(0.1f, BurnSeconds);
		}
		return false;
	}

	if (!bBurning || DeltaSeconds <= 0.0f)
	{
		return false;
	}

	BurnRemaining = FMath::Max(0.0f, BurnRemaining - DeltaSeconds);
	if (BurnRemaining <= KINDA_SMALL_NUMBER)
	{
		BurnRemaining = 0.0f;
		bOverheated = true;
		CooldownRemaining = FMath::Max(0.1f, CooldownSeconds);
		return true;
	}
	return false;
}

void AEquippableItem::TickRepairIdle(const float DeltaSeconds)
{
	if (!bRepairsModuleDamage)
	{
		return;
	}
	AdvanceRepairDuty(
		RepairBurnRemaining,
		RepairCooldownRemaining,
		bRepairOverheated,
		DeltaSeconds,
		false,
		RepairBurnSeconds,
		RepairCooldownSeconds);
}

bool AEquippableItem::ConsumeRepairExhausted()
{
	const bool bExhausted = bRepairExhausted;
	bRepairExhausted = false;
	return bExhausted;
}

void AEquippableItem::ConfigureAsHeldRepairTool(const float TraceDistance)
{
	bPrimaryUseIsHeld = true;
	bRepairsModuleDamage = true;
	RepairTraceDistance = FMath::Max(10.0f, TraceDistance);
	RepairBurnSeconds = 6.25f;
	RepairCooldownSeconds = 6.25f;
	bAimsOnSecondaryHold = true;
	bSupportsSecondaryAction = true;
}

bool AEquippableItem::TraceFromPawnView(APawn* User, const float Distance, FHitResult& OutHit) const
{
	OutHit = FHitResult();
	if (!User || Distance <= 0.0f)
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FVector ViewLocation = User->GetPawnViewLocation();
	FVector ViewForward = User->GetControlRotation().Vector();
	if (APlayerController* PC = Cast<APlayerController>(User->GetController()))
	{
		FRotator ViewRotation;
		PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
		ViewForward = ViewRotation.Vector();
	}

	const float ReachPastPawn = FVector::Dist(ViewLocation, User->GetPawnViewLocation()) + Distance;
	const FVector TraceEnd = ViewLocation + ViewForward * ReachPastPawn;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EquippableUseTrace), false, User);
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(User);
	return World->LineTraceSingleByChannel(OutHit, ViewLocation, TraceEnd, ECC_Visibility, Params);
}

void AEquippableItem::UpdateUseAim(APawn* User)
{
	(void)User;
}

void AEquippableItem::SetRepairAiming(APawn* User, const bool bAiming, const bool bPrimaryActive)
{
	if (!AimsOnSecondaryHold())
	{
		return;
	}

	if (bRepairAiming == bAiming)
	{
		if (bAiming && !bPrimaryActive)
		{
			KeepUseMontage(User);
		}
		return;
	}

	bRepairAiming = bAiming;
	if (bAiming)
	{
		ApplyHeldOrient(true);
		if (!bPrimaryActive)
		{
			PlayCharacterMontage(User, CharacterUseMontage);
		}
	}
	else if (!bPrimaryActive)
	{
		ApplyHeldOrient(false);
		if (User)
		{
			StopCharacterMontage(User, CharacterUseMontage);
			PlayCharacterMontage(User, CharacterEquipMontage);
		}
	}
}

void AEquippableItem::OnPrimaryUse_Implementation(APawn* User)
{
	EquipMontageUser = User;
	ApplyHeldOrient(true);
	if (CharacterUseMontage)
	{
		PlayCharacterMontage(User, CharacterUseMontage);
		if (!bPrimaryUseIsHeld && CharacterEquipMontage && GetWorld())
		{
			const float RestoreAfter = FMath::Max(0.2f, CharacterUseMontage->GetPlayLength());
			GetWorld()->GetTimerManager().ClearTimer(RestoreEquipMontageTimerHandle);
			GetWorld()->GetTimerManager().SetTimer(
				RestoreEquipMontageTimerHandle,
				this,
				&AEquippableItem::RestoreEquipMontageAfterUse,
				RestoreAfter,
				false);
		}
	}
	else if (!bPrimaryUseIsHeld)
	{
		PlayCharacterMontage(User, CharacterEquipMontage);
	}
	ActivatePrimaryUseVFX();
}

void AEquippableItem::TickPrimaryUse_Implementation(APawn* User, const float DeltaSeconds)
{
	if (!bRepairsModuleDamage || !User || DeltaSeconds <= 0.0f)
	{
		return;
	}

	if (bRepairOverheated || RepairBurnRemaining <= 0.0f)
	{
		bRepairExhausted = true;
		return;
	}

	const float WorkTime = FMath::Min(DeltaSeconds, RepairBurnRemaining);
	KeepUseMontage(User);
	if (UseFlameMesh && UseFlameMesh->GetStaticMesh())
	{
		UseFlameMesh->SetHiddenInGame(false);
		UseFlameMesh->SetVisibility(true);
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FVector ViewLocation = User->GetPawnViewLocation();
	FVector ViewForward = User->GetControlRotation().Vector();
	if (APlayerController* PC = Cast<APlayerController>(User->GetController()))
	{
		FRotator ViewRotation;
		PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
		ViewForward = ViewRotation.Vector();
	}

	const float ReachPastPawn = FVector::Dist(ViewLocation, User->GetPawnViewLocation()) + RepairTraceDistance;
	const FVector TraceEnd = ViewLocation + ViewForward * ReachPastPawn;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(RepairTorchTrace), false, User);
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(User);

	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, ViewLocation, TraceEnd, ECC_Visibility, Params))
	{
		if (AModuleDamage* Damage = Cast<AModuleDamage>(Hit.GetActor()))
		{
			Damage->ApplyRepair(WorkTime);
		}
	}

	if (AdvanceRepairDuty(
			RepairBurnRemaining,
			RepairCooldownRemaining,
			bRepairOverheated,
			WorkTime,
			true,
			RepairBurnSeconds,
			RepairCooldownSeconds))
	{
		bRepairExhausted = true;
	}
}

void AEquippableItem::EndPrimaryUse_Implementation(APawn* User)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RestoreEquipMontageTimerHandle);
	}
	DeactivatePrimaryUseVFX();
	if (bRepairAiming)
	{
		ApplyHeldOrient(true);
		KeepUseMontage(User);
		return;
	}

	ApplyHeldOrient(false);
	if (User)
	{
		StopCharacterMontage(User, CharacterUseMontage);
		PlayCharacterMontage(User, CharacterEquipMontage);
	}
}

void AEquippableItem::RestoreEquipMontageAfterUse()
{
	ApplyHeldOrient(false);
	if (APawn* User = EquipMontageUser.Get())
	{
		PlayCharacterMontage(User, CharacterEquipMontage);
	}
}

void AEquippableItem::OnSecondaryUse_Implementation(APawn* User)
{
	(void)User;
}

void AEquippableItem::ActivatePrimaryUseVFX()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PrimaryUseVFXTimerHandle);
	}

	if (UseVFXComponent)
	{
		if (PrimaryUseVFX)
		{
			UseVFXComponent->SetAsset(PrimaryUseVFX);
		}
		if (UseVFXComponent->GetAsset())
		{
			UseVFXComponent->Activate(true);
			UseVFXComponent->SetVisibility(true);
		}
	}

	if (UseLightComponent)
	{
		UseLightComponent->SetVisibility(true);
		UseLightComponent->SetIntensity(3500.0f);
	}

	if (UseFlameMesh && UseFlameMesh->GetStaticMesh())
	{
		UseFlameMesh->SetHiddenInGame(false);
		UseFlameMesh->SetVisibility(true);
	}

	if (!bPrimaryUseIsHeld)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				PrimaryUseVFXTimerHandle,
				this,
				&AEquippableItem::DeactivatePrimaryUseVFX,
				FMath::Max(0.05f, PrimaryUseVFXDuration),
				false);
		}
	}
}

void AEquippableItem::DeactivatePrimaryUseVFX()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PrimaryUseVFXTimerHandle);
	}

	if (UseVFXComponent)
	{
		UseVFXComponent->Deactivate();
		UseVFXComponent->SetVisibility(false);
	}

	if (UseLightComponent)
	{
		UseLightComponent->SetIntensity(0.0f);
		UseLightComponent->SetVisibility(false);
	}

	if (UseFlameMesh)
	{
		UseFlameMesh->SetVisibility(false);
		UseFlameMesh->SetHiddenInGame(true);
	}
}

void AEquippableItem::ShowHeldUI(APawn* User)
{
	if (!HeldWidgetClass || !User)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(User->GetController());
	if (!PC)
	{
		return;
	}

	HideHeldUI();
	ActiveHeldWidget = CreateWidget<UUserWidget>(PC, HeldWidgetClass);
	if (ActiveHeldWidget)
	{
		ActiveHeldWidget->AddToViewport(15);
	}
}

void AEquippableItem::HideHeldUI()
{
	if (ActiveHeldWidget)
	{
		ActiveHeldWidget->RemoveFromParent();
		ActiveHeldWidget = nullptr;
	}
}

void AEquippableItem::PlayCharacterMontage(APawn* User, UAnimMontage* Montage) const
{
	if (!Montage)
	{
		return;
	}

	if (ACharacter* Character = Cast<ACharacter>(User))
	{
		if (USkeletalMeshComponent* Mesh = Character->GetMesh())
		{
			if (UAnimInstance* CharacterAnim = Mesh->GetAnimInstance())
			{
				CharacterAnim->Montage_Play(Montage);
				if (bPrimaryUseIsHeld && Montage == CharacterUseMontage && Montage->GetNumSections() > 0)
				{
					const FName Section = Montage->GetSectionName(0);
					if (!Section.IsNone())
					{
						CharacterAnim->Montage_SetNextSection(Section, Section, Montage);
					}
				}
			}
		}
	}
}

void AEquippableItem::KeepUseMontage(APawn* User)
{
	if (!CharacterUseMontage)
	{
		return;
	}

	if (ACharacter* Character = Cast<ACharacter>(User))
	{
		if (USkeletalMeshComponent* Mesh = Character->GetMesh())
		{
			if (UAnimInstance* CharacterAnim = Mesh->GetAnimInstance())
			{
				if (!CharacterAnim->Montage_IsPlaying(CharacterUseMontage))
				{
					PlayCharacterMontage(User, CharacterUseMontage);
				}
			}
		}
	}
}

void AEquippableItem::StopCharacterMontage(APawn* User, UAnimMontage* Montage) const
{
	if (!Montage)
	{
		return;
	}

	if (ACharacter* Character = Cast<ACharacter>(User))
	{
		if (USkeletalMeshComponent* Mesh = Character->GetMesh())
		{
			if (UAnimInstance* CharacterAnim = Mesh->GetAnimInstance())
			{
				CharacterAnim->Montage_Stop(0.15f, Montage);
			}
		}
	}
}
