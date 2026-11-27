#include "SpaceshipCrewCharacter.h"

#include "UsableEquipment.h"
#include "StorageFurniture.h"
#include "EquippableItem.h"
#include "InventoryComponent.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"
#include "CrewInteractable.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"
#include "InputCoreTypes.h"
#include "GameFramework/InputSettings.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/UsableEquipmentPromptWidget.h"
#include "UI/CrewHotbarWidget.h"
#include "UI/CrewInventoryWidget.h"
#include "UI/RepairAimCrosshair.h"

ASpaceshipCrewCharacter::ASpaceshipCrewCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(42.0f, 96.0f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 540.0f, 0.0f);
	GetCharacterMovement()->MaxWalkSpeed = 450.0f;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->SetRelativeLocation(CameraBoomLocation);
	CameraBoom->TargetArmLength = CameraArmLength;
	CameraBoom->SocketOffset = CameraSocketOffset;
	CameraBoom->bDoCollisionTest = true;
	CameraBoom->ProbeSize = 28.0f;
	CameraBoom->ProbeChannel = ECC_Camera;
	CameraBoom->bUsePawnControlRotation = true;
	// Плавное приближение только когда probe упирается в потолок/стену.
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = CameraCollisionLagSpeed;
	CameraBoom->bEnableCameraRotationLag = false;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	Inventory = CreateDefaultSubobject<UInventoryComponent>(TEXT("Inventory"));

	PromptWidgetClass = UUsableEquipmentPromptWidget::StaticClass();
	HotbarWidgetClass = UCrewHotbarWidget::StaticClass();
	InventoryWidgetClass = UCrewInventoryWidget::StaticClass();

	// Пакеты шаблона UE — /Game/Characters/Mannequins (не /Game/Mannequins).
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> MannyMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	static ConstructorHelpers::FClassFinder<UAnimInstance> MannyAnim(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"));

	USkeletalMeshComponent* SkelMesh = GetMesh();
	SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -96.0f));
	SkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	SkelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (MannyMesh.Succeeded())
	{
		SkelMesh->SetSkeletalMeshAsset(MannyMesh.Object);
	}
	if (MannyAnim.Succeeded())
	{
		SkelMesh->SetAnimInstanceClass(MannyAnim.Class);
	}

	BuildCrewInput();
}

void ASpaceshipCrewCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Fallback, если Live Coding / soft path не подхватил ассет в конструкторе.
	USkeletalMeshComponent* SkelMesh = GetMesh();
	if (SkelMesh && !SkelMesh->GetSkeletalMeshAsset())
	{
		if (USkeletalMesh* Manny = LoadObject<USkeletalMesh>(
				nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")))
		{
			SkelMesh->SetSkeletalMeshAsset(Manny);
			SkelMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -96.0f));
			SkelMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
		}
	}
	if (SkelMesh && !SkelMesh->GetAnimClass())
	{
		if (UClass* AnimClass = LoadClass<UAnimInstance>(
				nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C")))
		{
			SkelMesh->SetAnimInstanceClass(AnimClass);
		}
	}

	EnsureInventoryWidgets();
	ApplyCameraPitchLimits();
	if (FollowCamera)
	{
		RestCameraFov = FollowCamera->FieldOfView;
	}
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		RestWalkSpeed = Move->MaxWalkSpeed;
	}
	if (ASpaceshipCrewCharacter* Defaults = GetMutableDefault<ASpaceshipCrewCharacter>())
	{
		if (Defaults->ClearHoldTrigger)
		{
			Defaults->ClearHoldTrigger->HoldTimeThreshold = ClearActiveHoldSeconds;
			Defaults->ClearHoldTrigger->bIsOneShot = true;
		}
	}

	if (SkelMesh)
	{
		// Aim arm pitch runs after the pose is ready; held tools re-aim in the same callback.
		AddTickPrerequisiteComponent(SkelMesh);
		MeshBoneTransformsFinalizedHandle = SkelMesh->RegisterOnBoneTransformsFinalizedDelegate(
			FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(
				this,
				&ASpaceshipCrewCharacter::OnMeshBoneTransformsFinalized));
	}
}

void ASpaceshipCrewCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		if (MeshBoneTransformsFinalizedHandle.IsValid())
		{
			SkelMesh->UnregisterOnBoneTransformsFinalizedDelegate(MeshBoneTransformsFinalizedHandle);
			MeshBoneTransformsFinalizedHandle.Reset();
		}
	}
	RemoveCrewMappingContext();
	Super::EndPlay(EndPlayReason);
}

void ASpaceshipCrewCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	EnsureInventoryWidgets();
	ApplyCameraPitchLimits();
}

void ASpaceshipCrewCharacter::UnPossessed()
{
	RemoveCrewMappingContext();
	Super::UnPossessed();
}

void ASpaceshipCrewCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		BindCrewInput(EnhancedInput);
		AddCrewMappingContext();
	}
}

void ASpaceshipCrewCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	PollGameplayInput(DeltaSeconds);
	ClampControlPitch();
	UpdateFocusedInteractable();
	RefreshInteractPrompt();
}

float ASpaceshipCrewCharacter::NormalizePitchDegrees(float Pitch)
{
	while (Pitch > 180.0f)
	{
		Pitch -= 360.0f;
	}
	while (Pitch < -180.0f)
	{
		Pitch += 360.0f;
	}
	return Pitch;
}

void ASpaceshipCrewCharacter::ApplyCameraPitchLimits()
{
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->ViewPitchMin = CameraLookUpPitchMin;
			PC->PlayerCameraManager->ViewPitchMax = CameraLookDownPitchMax;
		}
	}

	if (CameraBoom)
	{
		CameraBoom->TargetArmLength = CameraArmLength;
		CameraBoom->SocketOffset = CameraSocketOffset;
		CameraBoom->SetRelativeLocation(CameraBoomLocation);
		CameraBoom->bDoCollisionTest = true;
		CameraBoom->bEnableCameraLag = true;
		CameraBoom->CameraLagSpeed = CameraCollisionLagSpeed;
	}
}

void ASpaceshipCrewCharacter::ClampControlPitch()
{
	if (!Controller)
	{
		return;
	}

	const float Pitch = NormalizePitchDegrees(Controller->GetControlRotation().Pitch);
	const float ClampedPitch = FMath::Clamp(Pitch, CameraLookUpPitchMin, CameraLookDownPitchMax);
	if (!FMath::IsNearlyEqual(Pitch, ClampedPitch, 0.01f))
	{
		FRotator ControlRot = Controller->GetControlRotation();
		ControlRot.Pitch = ClampedPitch;
		Controller->SetControlRotation(ControlRot);
	}
}

bool ASpaceshipCrewCharacter::IsMovementLockedByEquipment() const
{
	const AUsableEquipment* Active = ActiveEquipment.Get();
	return Active && Active->IsInUseBy(this) && Active->IsMovementLocked();
}

void ASpaceshipCrewCharacter::PollGameplayInput(float DeltaSeconds)
{
	if (!Cast<APlayerController>(Controller))
	{
		return;
	}

	const bool bInventoryOpen = Inventory && Inventory->IsInventoryOpen();
	if (!bInventoryOpen)
	{
		PollHeldItemUse(DeltaSeconds);
	}
	else
	{
		StopHeldPrimaryUse();
		if (Inventory)
		{
			if (AEquippableItem* Held = Inventory->GetHeldItem())
			{
				Held->TickRepairIdle(DeltaSeconds);
			}
			UpdateRepairAim(Inventory->GetHeldItem(), DeltaSeconds);
		}
	}
}

void ASpaceshipCrewCharacter::StopHeldPrimaryUse()
{
	if (AEquippableItem* Item = HeldPrimaryItem.Get())
	{
		Item->EndPrimaryUse(this);
	}
	HeldPrimaryItem = nullptr;
}

void ASpaceshipCrewCharacter::PollHeldItemUse(const float DeltaSeconds)
{
	if (!Inventory)
	{
		return;
	}

	if (Inventory->IsInventoryOpen())
	{
		StopHeldPrimaryUse();
		if (AEquippableItem* OpenHeld = Inventory->GetHeldItem())
		{
			OpenHeld->TickRepairIdle(DeltaSeconds);
		}
		UpdateRepairAim(Inventory->GetHeldItem(), DeltaSeconds);
		return;
	}

	AEquippableItem* Held = Inventory->GetHeldItem();
	if (!Held)
	{
		StopHeldPrimaryUse();
		UpdateRepairAim(nullptr, DeltaSeconds);
		return;
	}

	UpdateRepairAim(Held, DeltaSeconds);

	if (Held->IsPrimaryUseHeld())
	{
		if (bPrimaryUseDown)
		{
			if (HeldPrimaryItem.Get() != Held)
			{
				StopHeldPrimaryUse();
				if (Held->CanPrimaryUse(this))
				{
					Held->OnPrimaryUse(this);
					HeldPrimaryItem = Held;
				}
			}
			if (HeldPrimaryItem.Get() == Held)
			{
				Held->TickPrimaryUse(this, DeltaSeconds);
				if (Held->ConsumeRepairExhausted())
				{
					StopHeldPrimaryUse();
				}
			}
			else
			{
				Held->TickRepairIdle(DeltaSeconds);
			}
		}
		else
		{
			StopHeldPrimaryUse();
			Held->TickRepairIdle(DeltaSeconds);
		}
	}
	else
	{
		StopHeldPrimaryUse();
	}
}

void ASpaceshipCrewCharacter::UpdateRepairAim(AEquippableItem* Held, const float DeltaSeconds)
{
	const bool bWantsAim = Held
		&& Held->AimsOnSecondaryHold()
		&& bSecondaryDown
		&& Inventory
		&& !Inventory->IsInventoryOpen();

	if (bWantsAim != bRepairAiming)
	{
		bRepairAiming = bWantsAim;
		ApplyAimLocomotion(bWantsAim);
		if (Held)
		{
			Held->SetRepairAiming(this, bWantsAim, HeldPrimaryItem.Get() == Held);
		}
	}
	else if (bWantsAim && Held)
	{
		Held->SetRepairAiming(this, true, HeldPrimaryItem.Get() == Held);
	}

	// Nozzle follow runs from OnMeshBoneTransformsFinalized after arms pitch with the look.
	BlendAimCamera(DeltaSeconds, bWantsAim);
	SetAimCrosshairVisible(bWantsAim);
}

bool ASpaceshipCrewCharacter::ShouldApplyToolAimArmPitch() const
{
	if (!Inventory || Inventory->IsInventoryOpen())
	{
		return false;
	}

	AEquippableItem* Held = Inventory->GetHeldItem();
	if (!Held || !Held->AimsOnSecondaryHold())
	{
		return false;
	}

	return bRepairAiming || (bPrimaryUseDown && HeldPrimaryItem.Get() == Held);
}

void ASpaceshipCrewCharacter::OnMeshBoneTransformsFinalized()
{
	if (!ShouldApplyToolAimArmPitch())
	{
		return;
	}

	ApplyToolAimArmPitchToMesh();

	if (Inventory)
	{
		if (AEquippableItem* Held = Inventory->GetHeldItem())
		{
			Held->UpdateUseAim(this);
		}
	}
}

void ASpaceshipCrewCharacter::ApplyToolAimArmPitchToMesh()
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp || !Controller || !MeshComp->GetSkeletalMeshAsset())
	{
		return;
	}

	const float LookPitch = NormalizePitchDegrees(Controller->GetControlRotation().Pitch);
	// Camera pitch is negative when looking up; arms need the opposite sign to raise.
	const float ArmPitchDeg = FMath::Clamp(-LookPitch, -CameraLookDownPitchMax, -CameraLookUpPitchMin);
	if (FMath::IsNearlyZero(ArmPitchDeg, 0.25f))
	{
		return;
	}

	TArray<FTransform>& ComponentSpace = const_cast<TArray<FTransform>&>(MeshComp->GetComponentSpaceTransforms());
	if (ComponentSpace.Num() == 0)
	{
		return;
	}

	const FVector AxisCS = MeshComp->GetComponentTransform()
		.InverseTransformVectorNoScale(GetActorRightVector())
		.GetSafeNormal();
	if (AxisCS.IsNearlyZero())
	{
		return;
	}

	auto PropagateParentChange = [&](auto&& Self, int32 ParentIdx, const FTransform& OldParent, const FTransform& NewParent) -> void
	{
		const FReferenceSkeleton& RefSkel = MeshComp->GetSkeletalMeshAsset()->GetRefSkeleton();
		const int32 NumBones = FMath::Min(RefSkel.GetNum(), ComponentSpace.Num());
		for (int32 BoneIdx = ParentIdx + 1; BoneIdx < NumBones; ++BoneIdx)
		{
			if (RefSkel.GetParentIndex(BoneIdx) != ParentIdx)
			{
				continue;
			}
			const FTransform OldChild = ComponentSpace[BoneIdx];
			ComponentSpace[BoneIdx] = OldChild.GetRelativeTransform(OldParent) * NewParent;
			Self(Self, BoneIdx, OldChild, ComponentSpace[BoneIdx]);
		}
	};

	auto AddBonePitch = [&](const FName BoneName, const float Weight)
	{
		const int32 BoneIdx = MeshComp->GetBoneIndex(BoneName);
		if (BoneIdx == INDEX_NONE || !ComponentSpace.IsValidIndex(BoneIdx))
		{
			return;
		}
		const float Degrees = ArmPitchDeg * Weight;
		if (FMath::IsNearlyZero(Degrees, 0.05f))
		{
			return;
		}
		const FQuat Delta(AxisCS, FMath::DegreesToRadians(Degrees));
		const FTransform OldBone = ComponentSpace[BoneIdx];
		FTransform NewBone = OldBone;
		NewBone.SetRotation((Delta * OldBone.GetRotation()).GetNormalized());
		ComponentSpace[BoneIdx] = NewBone;
		PropagateParentChange(PropagateParentChange, BoneIdx, OldBone, NewBone);
	};

	// ADS arms already face forward; add camera pitch so the spray reaches ceiling wiring.
	AddBonePitch(FName(TEXT("spine_03")), 0.20f);
	AddBonePitch(FName(TEXT("clavicle_r")), 0.15f);
	AddBonePitch(FName(TEXT("clavicle_l")), 0.15f);
	AddBonePitch(FName(TEXT("upperarm_r")), 0.65f);
	AddBonePitch(FName(TEXT("upperarm_l")), 0.65f);

	MeshComp->InvalidateCachedBounds();
	MeshComp->UpdateChildTransforms(EUpdateTransformFlags::None, ETeleportType::None);
}

void ASpaceshipCrewCharacter::ApplyAimLocomotion(const bool bAiming)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}

	if (bAiming)
	{
		RestWalkSpeed = Move->MaxWalkSpeed;
		Move->MaxWalkSpeed = FMath::Min(RestWalkSpeed, AimWalkSpeed);
		bUseControllerRotationYaw = true;
		Move->bOrientRotationToMovement = false;
	}
	else
	{
		Move->MaxWalkSpeed = RestWalkSpeed;
		bUseControllerRotationYaw = false;
		Move->bOrientRotationToMovement = true;
	}
}

void ASpaceshipCrewCharacter::BlendAimCamera(const float DeltaSeconds, const bool bAiming)
{
	if (!CameraBoom || !FollowCamera)
	{
		return;
	}

	const float Speed = 10.0f;
	const float TargetArm = bAiming ? AimArmLength : CameraArmLength;
	const FVector TargetOffset = bAiming ? AimSocketOffset : CameraSocketOffset;
	const float TargetFov = bAiming ? AimFov : RestCameraFov;
	CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, TargetArm, DeltaSeconds, Speed);
	CameraBoom->SocketOffset = FMath::VInterpTo(CameraBoom->SocketOffset, TargetOffset, DeltaSeconds, Speed);
	FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, TargetFov, DeltaSeconds, Speed));
}

void ASpaceshipCrewCharacter::SetAimCrosshairVisible(const bool bVisible)
{
	if (bVisible)
	{
		if (!AimCrosshair)
		{
			if (APlayerController* PC = Cast<APlayerController>(GetController()))
			{
				AimCrosshair = CreateWidget<URepairAimCrosshair>(PC, URepairAimCrosshair::StaticClass());
				if (AimCrosshair)
				{
					AimCrosshair->AddToViewport(30);
					AimCrosshair->SetAnchorsInViewport(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
					AimCrosshair->SetAlignmentInViewport(FVector2D::ZeroVector);
					AimCrosshair->SetVisibility(ESlateVisibility::HitTestInvisible);
				}
			}
		}
		else
		{
			AimCrosshair->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
	else if (AimCrosshair)
	{
		AimCrosshair->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ASpaceshipCrewCharacter::BuildCrewInput()
{
	auto MakeDigital = [this](const TCHAR* Name) -> UInputAction*
	{
		UInputAction* Action = CreateDefaultSubobject<UInputAction>(Name);
		Action->ValueType = EInputActionValueType::Boolean;
		return Action;
	};

	MoveAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Move"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;
	LookAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_Look"));
	LookAction->ValueType = EInputActionValueType::Axis2D;

	InteractAction = MakeDigital(TEXT("IA_Interact"));
	InventoryAction = MakeDigital(TEXT("IA_Inventory"));
	ClearActiveAction = MakeDigital(TEXT("IA_ClearActive"));
	PrimaryUseAction = MakeDigital(TEXT("IA_PrimaryUse"));
	SecondaryAction = MakeDigital(TEXT("IA_Secondary"));

	CrewMappingContext = CreateDefaultSubobject<UInputMappingContext>(TEXT("IMC_Crew"));
	if (!CrewMappingContext->GetMappings().IsEmpty())
	{
		return;
	}

	UInputModifierNegate* Negate = CreateDefaultSubobject<UInputModifierNegate>(TEXT("Mod_Negate"));
	UInputModifierSwizzleAxis* SwizzleY = CreateDefaultSubobject<UInputModifierSwizzleAxis>(TEXT("Mod_SwizzleY"));
	SwizzleY->Order = EInputAxisSwizzle::YXZ;

	CrewMappingContext->MapKey(MoveAction, EKeys::D);
	CrewMappingContext->MapKey(MoveAction, EKeys::A).Modifiers.Add(Negate);
	CrewMappingContext->MapKey(MoveAction, EKeys::W).Modifiers.Add(SwizzleY);
	CrewMappingContext->MapKey(MoveAction, EKeys::Up).Modifiers.Add(SwizzleY);
	FEnhancedActionKeyMapping& MoveBack = CrewMappingContext->MapKey(MoveAction, EKeys::S);
	MoveBack.Modifiers.Add(Negate);
	MoveBack.Modifiers.Add(SwizzleY);
	FEnhancedActionKeyMapping& MoveDown = CrewMappingContext->MapKey(MoveAction, EKeys::Down);
	MoveDown.Modifiers.Add(Negate);
	MoveDown.Modifiers.Add(SwizzleY);

	// 0.07 — чувствительность MouseX/MouseY из DefaultInput.ini. Enhanced Input берёт сырую дельту.
	UInputModifierScalar* LookX = CreateDefaultSubobject<UInputModifierScalar>(TEXT("Mod_LookX"));
	LookX->Scalar = FVector(0.07, 0.07, 0.0);
	UInputModifierScalar* LookY = CreateDefaultSubobject<UInputModifierScalar>(TEXT("Mod_LookY"));
	LookY->Scalar = FVector(-0.07, -0.07, 0.0);
	UInputModifierSwizzleAxis* LookSwizzle = CreateDefaultSubobject<UInputModifierSwizzleAxis>(TEXT("Mod_LookSwizzle"));
	LookSwizzle->Order = EInputAxisSwizzle::YXZ;
	CrewMappingContext->MapKey(LookAction, EKeys::MouseX).Modifiers.Add(LookX);
	FEnhancedActionKeyMapping& MouseY = CrewMappingContext->MapKey(LookAction, EKeys::MouseY);
	MouseY.Modifiers.Add(LookY);
	MouseY.Modifiers.Add(LookSwizzle);

	CrewMappingContext->MapKey(InteractAction, EKeys::E);
	CrewMappingContext->MapKey(InventoryAction, EKeys::I);
	CrewMappingContext->MapKey(PrimaryUseAction, EKeys::LeftMouseButton);
	CrewMappingContext->MapKey(SecondaryAction, EKeys::RightMouseButton);

	ClearHoldTrigger = CreateDefaultSubobject<UInputTriggerHold>(TEXT("Trigger_ClearHold"));
	ClearHoldTrigger->HoldTimeThreshold = ClearActiveHoldSeconds;
	ClearHoldTrigger->bIsOneShot = true;
	CrewMappingContext->MapKey(ClearActiveAction, EKeys::R).Triggers.Add(ClearHoldTrigger);

	static const FKey HotbarKeys[5] = {
		EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five};
	HotbarActions.Reset();
	for (int32 Index = 0; Index < 5; ++Index)
	{
		UInputAction* Action = CreateDefaultSubobject<UInputAction>(*FString::Printf(TEXT("IA_Hotbar%d"), Index + 1));
		Action->ValueType = EInputActionValueType::Boolean;
		HotbarActions.Add(Action);
		CrewMappingContext->MapKey(Action, HotbarKeys[Index]);
	}
}

void ASpaceshipCrewCharacter::BindCrewInput(UEnhancedInputComponent* Input)
{
	const ASpaceshipCrewCharacter* Defaults = GetDefault<ASpaceshipCrewCharacter>();
	if (!Input || !Defaults || bCrewInputBound)
	{
		return;
	}
	bCrewInputBound = true;

	Input->BindAction(Defaults->MoveAction, ETriggerEvent::Triggered, this, &ASpaceshipCrewCharacter::OnMove);
	Input->BindAction(Defaults->LookAction, ETriggerEvent::Triggered, this, &ASpaceshipCrewCharacter::OnLook);
	Input->BindAction(Defaults->InteractAction, ETriggerEvent::Started, this, &ASpaceshipCrewCharacter::OnInteractAction);
	Input->BindAction(Defaults->InventoryAction, ETriggerEvent::Started, this, &ASpaceshipCrewCharacter::OnInventoryAction);
	Input->BindAction(Defaults->ClearActiveAction, ETriggerEvent::Triggered, this, &ASpaceshipCrewCharacter::OnClearActiveAction);
	Input->BindAction(Defaults->PrimaryUseAction, ETriggerEvent::Started, this, &ASpaceshipCrewCharacter::OnPrimaryUseStarted);
	Input->BindAction(Defaults->PrimaryUseAction, ETriggerEvent::Triggered, this, &ASpaceshipCrewCharacter::OnPrimaryUseTriggered);
	Input->BindAction(Defaults->PrimaryUseAction, ETriggerEvent::Completed, this, &ASpaceshipCrewCharacter::OnPrimaryUseCompleted);
	Input->BindAction(Defaults->PrimaryUseAction, ETriggerEvent::Canceled, this, &ASpaceshipCrewCharacter::OnPrimaryUseCompleted);
	Input->BindAction(Defaults->SecondaryAction, ETriggerEvent::Started, this, &ASpaceshipCrewCharacter::OnSecondaryStarted);
	Input->BindAction(Defaults->SecondaryAction, ETriggerEvent::Triggered, this, &ASpaceshipCrewCharacter::OnSecondaryTriggered);
	Input->BindAction(Defaults->SecondaryAction, ETriggerEvent::Completed, this, &ASpaceshipCrewCharacter::OnSecondaryCompleted);
	Input->BindAction(Defaults->SecondaryAction, ETriggerEvent::Canceled, this, &ASpaceshipCrewCharacter::OnSecondaryCompleted);

	for (int32 Index = 0; Index < Defaults->HotbarActions.Num(); ++Index)
	{
		Input->BindAction(Defaults->HotbarActions[Index], ETriggerEvent::Started, this, &ASpaceshipCrewCharacter::OnHotbarAction, Index);
	}
}

void ASpaceshipCrewCharacter::AddCrewMappingContext()
{
	const ASpaceshipCrewCharacter* Defaults = GetDefault<ASpaceshipCrewCharacter>();
	if (bCrewMappingAdded || !Defaults || !Defaults->CrewMappingContext)
	{
		return;
	}

	const APlayerController* PC = Cast<APlayerController>(GetController());
	ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	if (!LocalPlayer)
	{
		return;
	}

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		Subsystem->AddMappingContext(Defaults->CrewMappingContext, 0);
		bCrewMappingAdded = true;
	}
}

void ASpaceshipCrewCharacter::RemoveCrewMappingContext()
{
	const ASpaceshipCrewCharacter* Defaults = GetDefault<ASpaceshipCrewCharacter>();
	if (!bCrewMappingAdded || !Defaults || !Defaults->CrewMappingContext)
	{
		return;
	}

	const APlayerController* PC = Cast<APlayerController>(GetController());
	ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	if (LocalPlayer)
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			Subsystem->RemoveMappingContext(Defaults->CrewMappingContext);
		}
	}
	bCrewMappingAdded = false;
}

void ASpaceshipCrewCharacter::OnMove(const FInputActionValue& Value)
{
	if (Inventory && Inventory->IsInventoryOpen())
	{
		return;
	}

	const FVector2D Move = Value.Get<FVector2D>();
	AUsableEquipment* Active = ActiveEquipment.Get();
	const bool bUsing = Active && Active->IsInUseBy(this);
	if (bUsing && Active->WantsMovementRedirect())
	{
		Active->NotifyRedirectedMove(Move);
	}
	else if (!bUsing || !Active->IsMovementLocked())
	{
		MoveForward(Move.Y);
		MoveRight(Move.X);
	}
}

void ASpaceshipCrewCharacter::OnLook(const FInputActionValue& Value)
{
	if (Inventory && Inventory->IsInventoryOpen())
	{
		return;
	}

	const APlayerController* PC = Cast<APlayerController>(Controller);
	if (!PC || PC->bShowMouseCursor)
	{
		return;
	}

	const FVector2D Look = Value.Get<FVector2D>();
	float FovScale = 1.0f;
	if (const UInputSettings* Settings = GetDefault<UInputSettings>())
	{
		if (Settings->bEnableFOVScaling && PC->PlayerCameraManager)
		{
			FovScale = Settings->FOVScale * PC->PlayerCameraManager->GetFOVAngle();
		}
	}
	AddControllerYawInput(Look.X * FovScale);
	AddControllerPitchInput(Look.Y * FovScale);
}

void ASpaceshipCrewCharacter::SetOpenStorage(AStorageFurniture* Storage)
{
	OpenStorage = Storage;
}

void ASpaceshipCrewCharacter::OnInteractAction()
{
	if (AStorageFurniture* Storage = OpenStorage.Get())
	{
		if (Storage->IsInUseBy(this))
		{
			Storage->EndUse();
			if (ActiveEquipment.Get() == Storage)
			{
				ActiveEquipment = nullptr;
			}
			return;
		}
	}
	if (Inventory && Inventory->IsInventoryOpen())
	{
		return;
	}
	OnInteractPressed();
}

void ASpaceshipCrewCharacter::OnInventoryAction()
{
	if (OpenStorage.IsValid())
	{
		return;
	}
	if (Inventory)
	{
		Inventory->ToggleInventory();
	}
}

void ASpaceshipCrewCharacter::OnClearActiveAction()
{
	if (!Inventory || Inventory->IsInventoryOpen())
	{
		return;
	}
	Inventory->ClearActiveSlot();
}

void ASpaceshipCrewCharacter::OnPrimaryUseStarted()
{
	bPrimaryUseDown = true;
	if (!Inventory || Inventory->IsInventoryOpen())
	{
		return;
	}

	if (AEquippableItem* Held = Inventory->GetHeldItem())
	{
		if (!Held->IsPrimaryUseHeld() && Held->CanPrimaryUse(this))
		{
			Held->OnPrimaryUse(this);
		}
	}
}

void ASpaceshipCrewCharacter::OnPrimaryUseTriggered()
{
	bPrimaryUseDown = true;
}

void ASpaceshipCrewCharacter::OnPrimaryUseCompleted()
{
	bPrimaryUseDown = false;
}

void ASpaceshipCrewCharacter::OnSecondaryStarted()
{
	bSecondaryDown = true;
	if (!Inventory || Inventory->IsInventoryOpen())
	{
		return;
	}

	if (AEquippableItem* Held = Inventory->GetHeldItem())
	{
		if (!Held->AimsOnSecondaryHold() && Held->SupportsSecondaryAction())
		{
			Held->OnSecondaryUse(this);
		}
	}
}

void ASpaceshipCrewCharacter::OnSecondaryTriggered()
{
	bSecondaryDown = true;
}

void ASpaceshipCrewCharacter::OnSecondaryCompleted()
{
	bSecondaryDown = false;
}

void ASpaceshipCrewCharacter::OnHotbarAction(const int32 Index)
{
	if (Inventory)
	{
		Inventory->ActivateHotbarSlot(Index);
	}
}

void ASpaceshipCrewCharacter::MoveForward(float Value)
{
	if (Controller && !FMath::IsNearlyZero(Value))
	{
		const FRotator YawRot(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
		AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::X), Value);
	}
}

void ASpaceshipCrewCharacter::MoveRight(float Value)
{
	if (Controller && !FMath::IsNearlyZero(Value))
	{
		const FRotator YawRot(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
		AddMovementInput(FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y), Value);
	}
}

void ASpaceshipCrewCharacter::TurnAtRate(float Rate)
{
	AddControllerYawInput(Rate * BaseTurnRate * GetWorld()->GetDeltaSeconds());
}

void ASpaceshipCrewCharacter::LookUpAtRate(float Rate)
{
	AddControllerPitchInput(Rate * BaseLookUpRate * GetWorld()->GetDeltaSeconds());
}

void ASpaceshipCrewCharacter::UpdateFocusedInteractable()
{
	FocusedInteractable = nullptr;

	if (IsMovementLockedByEquipment())
	{
		if (AUsableEquipment* Active = ActiveEquipment.Get())
		{
			FocusedInteractable = Active;
		}
		return;
	}

	UWorld* World = GetWorld();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!World || !Capsule)
	{
		return;
	}

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CrewInteractFocus), false, this);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		Capsule->GetScaledCapsuleRadius(),
		Capsule->GetScaledCapsuleHalfHeight());
	World->OverlapMultiByChannel(
		Overlaps,
		Capsule->GetComponentLocation(),
		Capsule->GetComponentQuat(),
		ECC_Pawn,
		Shape,
		Params);

	AActor* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		if (!Candidate || !Candidate->Implements<UCrewInteractable>())
		{
			continue;
		}

		UPrimitiveComponent* InteractionPrim =
			ICrewInteractable::Execute_GetInteractionPrimitive(Candidate);
		if (!InteractionPrim || Overlap.GetComponent() != InteractionPrim)
		{
			continue;
		}
		if (!ICrewInteractable::Execute_CanInteract(Candidate, this))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(
			GetActorLocation(),
			InteractionPrim->GetComponentLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Candidate;
		}
	}

	FocusedInteractable = Best;
}

void ASpaceshipCrewCharacter::EnsurePromptWidget()
{
	if (PromptWidget)
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	const TSubclassOf<UUsableEquipmentPromptWidget> WidgetClass = PromptWidgetClass
		? PromptWidgetClass
		: TSubclassOf<UUsableEquipmentPromptWidget>(UUsableEquipmentPromptWidget::StaticClass());
	PromptWidget = CreateWidget<UUsableEquipmentPromptWidget>(PC, WidgetClass);
	if (PromptWidget)
	{
		PromptWidget->AddToViewport(5);
		PromptWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ASpaceshipCrewCharacter::EnsureInventoryWidgets()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !Inventory)
	{
		return;
	}

	if (!HotbarWidget)
	{
		const TSubclassOf<UCrewHotbarWidget> WidgetClass = HotbarWidgetClass
			? HotbarWidgetClass
			: TSubclassOf<UCrewHotbarWidget>(UCrewHotbarWidget::StaticClass());
		HotbarWidget = CreateWidget<UCrewHotbarWidget>(PC, WidgetClass);
		if (HotbarWidget)
		{
			HotbarWidget->AddToViewport(40);
			HotbarWidget->BindInventory(Inventory);
		}
	}

	if (!InventoryWidget)
	{
		const TSubclassOf<UCrewInventoryWidget> WidgetClass = InventoryWidgetClass
			? InventoryWidgetClass
			: TSubclassOf<UCrewInventoryWidget>(UCrewInventoryWidget::StaticClass());
		InventoryWidget = CreateWidget<UCrewInventoryWidget>(PC, WidgetClass);
		if (InventoryWidget)
		{
			InventoryWidget->AddToViewport(25);
			InventoryWidget->BindInventory(Inventory);
		}
	}
}

void ASpaceshipCrewCharacter::RefreshInteractPrompt()
{
	EnsurePromptWidget();
	if (!PromptWidget)
	{
		return;
	}

	AActor* Focus = FocusedInteractable.Get();
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!Focus || !PC || !Focus->Implements<UCrewInteractable>())
	{
		PromptWidget->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const FVector AnchorWorld = ICrewInteractable::Execute_GetPromptAnchorWorldLocation(Focus);
	FVector2D Pixel = FVector2D::ZeroVector;
	const bool bProjected = PC->ProjectWorldLocationToScreen(AnchorWorld, Pixel, true);
	const float ViewportScale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(PromptWidget), 0.01f);

	const FText Action = ICrewInteractable::Execute_GetInteractPrompt(Focus, this);
	const FText Display = ICrewInteractable::Execute_GetInteractDisplayName(Focus, this);
	const FText Title = Display.IsEmpty() ? Action : Display;
	const bool bShowAction = !Display.IsEmpty() && !Title.EqualTo(Action);

	PromptWidget->SetCallout(Title, Action, Pixel / ViewportScale, bProjected, bShowAction);
	PromptWidget->SetVisibility(bProjected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void ASpaceshipCrewCharacter::OnInteractPressed()
{
	if (AUsableEquipment* Active = ActiveEquipment.Get())
	{
		if (Active->IsInUseBy(this))
		{
			Active->EndUse();
			ActiveEquipment = nullptr;
			return;
		}
		ActiveEquipment = nullptr;
	}

	UpdateFocusedInteractable();
	if (AActor* Target = FocusedInteractable.Get())
	{
		ICrewInteractable::Execute_Interact(Target, this);
		if (AUsableEquipment* Equipment = Cast<AUsableEquipment>(Target))
		{
			ActiveEquipment = Equipment->IsInUseBy(this) ? Equipment : nullptr;
		}
	}
}
