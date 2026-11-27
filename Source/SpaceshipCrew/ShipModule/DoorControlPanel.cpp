#include "DoorControlPanel.h"

#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ModuleDoor.h"
#include "ShipPowerSubsystem.h"

namespace
{
	const FName LampColorName(TEXT("LampColor"));
	const FName EmissiveStrengthName(TEXT("EmissiveStrength"));
}

ADoorControlPanel::ADoorControlPanel()
{
	UseMode = EUsableEquipmentUseMode::Interact;
	DisplayName = NSLOCTEXT("SpaceshipCrew", "DoorPanel_Name", "Панель двери");
	PromptText = NSLOCTEXT("SpaceshipCrew", "DoorPanel_Open", "Открыть");
	PlaceInteractionInFront();
}

void ADoorControlPanel::BeginPlay()
{
	Super::BeginPlay();
	PlaceInteractionInFront();
	EnsureLampMaterials();
	if (ControlledDoor)
	{
		ControlledDoor->OnDoorStateChanged.AddDynamic(this, &ADoorControlPanel::HandleDoorStateChanged);
		ApplyDoorLamp(ControlledDoor->IsTargetOpen());
	}
	ApplyStatusLamp();
}

void ADoorControlPanel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ControlledDoor)
	{
		ControlledDoor->OnDoorStateChanged.RemoveDynamic(this, &ADoorControlPanel::HandleDoorStateChanged);
	}
	Super::EndPlay(EndPlayReason);
}

void ADoorControlPanel::SetModuleStatus(const EDoorPanelModuleStatus NewStatus)
{
	ModuleStatus = NewStatus;
	ApplyStatusLamp();
}

void ADoorControlPanel::HandleDoorStateChanged(const bool bIsOpen)
{
	ApplyDoorLamp(bIsOpen);
}

void ADoorControlPanel::SetControlledDoor(AModuleDoor* InDoor, const float SideSign)
{
	ControlledDoor = InDoor;
	PanelSideSign = FMath::Sign(SideSign);
	if (PanelSideSign == 0.0f)
	{
		PanelSideSign = 1.0f;
	}
}

bool ADoorControlPanel::HasPowerToOperate() const
{
	if (!ControlledDoor)
	{
		return false;
	}

	const FName ModuleId = ControlledDoor->GetModuleForPanelSide(PanelSideSign);
	const UWorld* World = GetWorld();
	const UShipPowerSubsystem* Power = World ? World->GetSubsystem<UShipPowerSubsystem>() : nullptr;
	return !Power || Power->CanModuleRunLocalSystems(ModuleId);
}

bool ADoorControlPanel::CanInteract_Implementation(APawn* InstigatorPawn) const
{
	if (!InstigatorPawn || !ControlledDoor)
	{
		return false;
	}

	// Объём пересечения не видит стену. Панель отвечает только персонажу со своей стороны плоскости двери.
	const FVector DoorY = ControlledDoor->GetActorTransform().GetUnitAxis(EAxis::Y);
	const float PawnSide = FVector::DotProduct(
		InstigatorPawn->GetActorLocation() - ControlledDoor->GetActorLocation(),
		DoorY);
	return PawnSide * PanelSideSign > 0.0f && HasPowerToOperate();
}

void ADoorControlPanel::Interact_Implementation(APawn* InstigatorPawn)
{
	if (!InstigatorPawn || !ControlledDoor || !HasPowerToOperate())
	{
		return;
	}
	ControlledDoor->ToggleDoor();
}

FText ADoorControlPanel::GetInteractPrompt_Implementation(APawn* InstigatorPawn) const
{
	(void)InstigatorPawn;
	if (ControlledDoor && ControlledDoor->IsTargetOpen())
	{
		return NSLOCTEXT("SpaceshipCrew", "DoorPanel_Close", "Закрыть");
	}
	return NSLOCTEXT("SpaceshipCrew", "DoorPanel_Open", "Открыть");
}

void ADoorControlPanel::PlaceInteractionInFront()
{
	if (!InteractionVolume)
	{
		return;
	}
	// Только перед пластиной. Отрицательный X смотрит в стену — туда объём не заходит.
	InteractionVolume->SetRelativeLocation(FVector(36.0f, 0.0f, 8.0f));
	InteractionVolume->SetBoxExtent(FVector(22.0f, 24.0f, 32.0f));
}

int32 ADoorControlPanel::FindMaterialSlot(const TCHAR* Token) const
{
	if (!DisplayMesh || !DisplayMesh->GetStaticMesh())
	{
		return INDEX_NONE;
	}
	const TArray<FStaticMaterial>& Slots = DisplayMesh->GetStaticMesh()->GetStaticMaterials();
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		if (Slots[Index].MaterialSlotName.ToString().Contains(Token))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

void ADoorControlPanel::EnsureLampMaterials()
{
	if (!DisplayMesh)
	{
		return;
	}

	const auto MakeLamp = [this](const TCHAR* Token, TObjectPtr<UMaterialInstanceDynamic>& Out)
	{
		if (Out)
		{
			return;
		}
		const int32 Slot = FindMaterialSlot(Token);
		UMaterialInterface* Base = Slot == INDEX_NONE ? nullptr : DisplayMesh->GetMaterial(Slot);
		if (!Base)
		{
			return;
		}
		Out = UMaterialInstanceDynamic::Create(Base, this);
		if (Out)
		{
			DisplayMesh->SetMaterial(Slot, Out);
		}
	};

	MakeLamp(TEXT("DoorLamp"), DoorLampMaterial);
	MakeLamp(TEXT("StatusLamp"), StatusLampMaterial);
}

void ADoorControlPanel::ApplyDoorLamp(const bool bOpen)
{
	if (!DoorLampMaterial)
	{
		return;
	}
	// Открыто — циан, закрыто — оранжевый. Сила свечения небольшая, иначе цвет выгорает в белый.
	const FLinearColor Color = bOpen
		? FLinearColor(0.0f, 0.92f, 1.0f)
		: FLinearColor(1.0f, 0.28f, 0.0f);
	DoorLampMaterial->SetVectorParameterValue(LampColorName, Color);
	DoorLampMaterial->SetScalarParameterValue(EmissiveStrengthName, bOpen ? 2.2f : 2.0f);
}

void ADoorControlPanel::ApplyStatusLamp()
{
	if (!StatusLampMaterial)
	{
		return;
	}
	const bool bNominal = ModuleStatus == EDoorPanelModuleStatus::Nominal;
	const FLinearColor Color = bNominal
		? FLinearColor(0.05f, 1.0f, 0.02f)
		: FLinearColor(1.0f, 0.0f, 0.0f);
	StatusLampMaterial->SetVectorParameterValue(LampColorName, Color);
	StatusLampMaterial->SetScalarParameterValue(EmissiveStrengthName, bNominal ? 2.4f : 2.8f);
}
