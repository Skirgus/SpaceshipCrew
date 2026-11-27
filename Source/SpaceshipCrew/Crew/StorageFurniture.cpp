#include "StorageFurniture.h"

#include "SpaceshipCrewCharacter.h"
#include "UI/StorageFurnitureWidget.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float BodyDepth = 45.0f;
	constexpr float BodyWidth = 70.0f;
	constexpr float BodyHeight = 190.0f;

	bool IsEngineCube(const UStaticMesh* Mesh)
	{
		return Mesh && Mesh->GetPathName().Contains(TEXT("/Engine/BasicShapes/Cube"));
	}

	void TintMesh(UStaticMeshComponent* Mesh, const FLinearColor& Color)
	{
		if (!Mesh || !IsEngineCube(Mesh->GetStaticMesh()))
		{
			return;
		}
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Base)
		{
			return;
		}
		UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Base, Mesh);
		Instance->SetVectorParameterValue(TEXT("Color"), Color);
		Instance->SetVectorParameterValue(TEXT("BaseColor"), Color);
		Mesh->SetMaterial(0, Instance);
	}
}

AStorageFurniture::AStorageFurniture()
{
	UseMode = EUsableEquipmentUseMode::Interact;
	DisplayName = NSLOCTEXT("SpaceshipCrew", "StorageFurniture_Name", "Шкаф");
	PromptText = NSLOCTEXT("SpaceshipCrew", "StorageFurniture_Open", "Открыть");
	InteractionWidgetClass = UStorageFurnitureWidget::StaticClass();
	PowerDraw = 0.0f;
	Slots.SetNum(Capacity);

	// Совпадает с петлёй в tools/blender/generate_storage_locker.py. Створка в нуле относительно петли.
	constexpr float HingeX = 26.2f;
	constexpr float HingeY = 37.0f;

	// Не static: меши появляются после импорта, и следующий спавн должен их увидеть.
	ConstructorHelpers::FObjectFinder<UStaticMesh> BodyAsset(
		TEXT("/Game/Meshes/Equipment/SM_StorageLocker.SM_StorageLocker"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> DoorAsset(
		TEXT("/Game/Meshes/Equipment/SM_StorageLocker_Door.SM_StorageLocker_Door"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	const bool bHasLockerMesh = BodyAsset.Succeeded() && DoorAsset.Succeeded();
	if (DisplayMesh)
	{
		if (bHasLockerMesh)
		{
			DisplayMesh->SetStaticMesh(BodyAsset.Object);
			DisplayMesh->SetRelativeScale3D(FVector::OneVector);
			DisplayMesh->SetRelativeLocation(FVector::ZeroVector);
		}
		else if (CubeMesh.Succeeded())
		{
			DisplayMesh->SetStaticMesh(CubeMesh.Object);
			DisplayMesh->SetRelativeScale3D(FVector(BodyDepth, BodyWidth, BodyHeight) / 100.0f);
			DisplayMesh->SetRelativeLocation(FVector(0.0f, 0.0f, BodyHeight * 0.5f));
		}
	}

	DoorHinge = CreateDefaultSubobject<USceneComponent>(TEXT("DoorHinge"));
	DoorHinge->SetupAttachment(SceneRoot);
	// Петля на переднем ребре +Y. Створка в закрытом виде уходит в −Y и открывается в комнату.
	DoorHinge->SetRelativeLocation(FVector(bHasLockerMesh ? HingeX : BodyDepth * 0.5f, bHasLockerMesh ? HingeY : BodyWidth * 0.5f - 2.0f, 0.0f));

	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
	DoorMesh->SetupAttachment(DoorHinge);
	DoorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (bHasLockerMesh)
	{
		DoorMesh->SetStaticMesh(DoorAsset.Object);
		DoorMesh->SetRelativeScale3D(FVector::OneVector);
		DoorMesh->SetRelativeLocation(FVector::ZeroVector);
	}
	else if (CubeMesh.Succeeded())
	{
		DoorMesh->SetStaticMesh(CubeMesh.Object);
		DoorMesh->SetRelativeScale3D(FVector(3.0f, 64.0f, 176.0f) / 100.0f);
		DoorMesh->SetRelativeLocation(FVector(1.6f, -32.0f, 88.0f));
	}

	DoorHandle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorHandle"));
	DoorHandle->SetupAttachment(DoorHinge);
	DoorHandle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (!bHasLockerMesh && CubeMesh.Succeeded())
	{
		DoorHandle->SetStaticMesh(CubeMesh.Object);
		DoorHandle->SetRelativeScale3D(FVector(4.0f, 4.0f, 14.0f) / 100.0f);
		DoorHandle->SetRelativeLocation(FVector(4.0f, -60.0f, 100.0f));
	}

	if (InteractionVolume)
	{
		InteractionVolume->SetRelativeLocation(FVector(90.0f, 0.0f, 90.0f));
		InteractionVolume->SetBoxExtent(FVector(60.0f, 50.0f, 90.0f));
	}
	if (PromptAnchor)
	{
		PromptAnchor->SetupAttachment(SceneRoot);
		PromptAnchor->SetRelativeLocation(FVector(36.0f, 0.0f, 150.0f));
	}
}

void AStorageFurniture::BeginPlay()
{
	Super::BeginPlay();
	Capacity = FMath::Max(1, Capacity);
	if (Slots.Num() != Capacity)
	{
		Slots.SetNum(Capacity);
	}
	if (!bHasDoor)
	{
		if (DoorMesh)
		{
			DoorMesh->SetVisibility(false);
		}
		if (DoorHandle)
		{
			DoorHandle->SetVisibility(false);
		}
	}
	ApplyDefaultMaterials();
}

void AStorageFurniture::ApplyDefaultMaterials()
{
	TintMesh(DisplayMesh, FLinearColor(0.045f, 0.055f, 0.065f, 1.0f));
	TintMesh(DoorMesh, FLinearColor(0.11f, 0.13f, 0.15f, 1.0f));
	TintMesh(DoorHandle, FLinearColor(0.55f, 0.46f, 0.28f, 1.0f));
}

void AStorageFurniture::SetCapacity(const int32 NewCapacity)
{
	Capacity = FMath::Max(1, NewCapacity);
	Slots.SetNum(Capacity);
	OnContentsChanged.Broadcast();
}

bool AStorageFurniture::AcceptsItem_Implementation(const TSubclassOf<AEquippableItem> ItemClass) const
{
	if (!ItemClass)
	{
		return false;
	}
	if (AcceptedItemClasses.Num() == 0)
	{
		return true;
	}
	for (const TSubclassOf<AEquippableItem>& Accepted : AcceptedItemClasses)
	{
		if (Accepted && ItemClass->IsChildOf(Accepted))
		{
			return true;
		}
	}
	return false;
}

int32 AStorageFurniture::FindFreeSlot() const
{
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		if (!Slots[Index].ItemClass)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool AStorageFurniture::InventoryHasRoom(const UInventoryComponent* Inventory)
{
	if (!Inventory)
	{
		return false;
	}
	const TArray<FInventoryEntry>& InvSlots = Inventory->GetSlots();
	if (InvSlots.Num() < Inventory->GetCapacity())
	{
		return true;
	}
	for (const FInventoryEntry& Entry : InvSlots)
	{
		if (!Entry.ItemClass)
		{
			return true;
		}
	}
	return false;
}

bool AStorageFurniture::StoreItem(const TSubclassOf<AEquippableItem> ItemClass)
{
	if (!ItemClass || !AcceptsItem(ItemClass))
	{
		return false;
	}
	const int32 Dest = FindFreeSlot();
	if (Dest == INDEX_NONE)
	{
		return false;
	}

	Slots[Dest].ItemClass = ItemClass;
	OnContentsChanged.Broadcast();
	return true;
}

bool AStorageFurniture::DepositFromInventory(UInventoryComponent* Inventory, const int32 SlotIndex)
{
	if (!Inventory)
	{
		return false;
	}
	const TArray<FInventoryEntry>& InvSlots = Inventory->GetSlots();
	if (!InvSlots.IsValidIndex(SlotIndex) || !InvSlots[SlotIndex].ItemClass)
	{
		return false;
	}

	const TSubclassOf<AEquippableItem> ItemClass = InvSlots[SlotIndex].ItemClass;
	if (!AcceptsItem(ItemClass))
	{
		return false;
	}
	const int32 Dest = FindFreeSlot();
	if (Dest == INDEX_NONE)
	{
		return false;
	}
	if (!Inventory->RemoveAt(SlotIndex))
	{
		return false;
	}

	Slots[Dest].ItemClass = ItemClass;
	OnContentsChanged.Broadcast();
	return true;
}

bool AStorageFurniture::WithdrawToInventory(UInventoryComponent* Inventory, const int32 SlotIndex)
{
	if (!Inventory || !Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].ItemClass)
	{
		return false;
	}
	if (!InventoryHasRoom(Inventory))
	{
		return false;
	}

	const TSubclassOf<AEquippableItem> ItemClass = Slots[SlotIndex].ItemClass;
	Slots[SlotIndex] = FInventoryEntry();
	int32 Dest = INDEX_NONE;
	if (!Inventory->TryAddItem(ItemClass, Dest))
	{
		Slots[SlotIndex].ItemClass = ItemClass;
		return false;
	}

	OnContentsChanged.Broadcast();
	return true;
}

bool AStorageFurniture::SwapSlots(const int32 SlotA, const int32 SlotB)
{
	if (SlotA == SlotB || !Slots.IsValidIndex(SlotA) || !Slots.IsValidIndex(SlotB))
	{
		return false;
	}

	Slots.Swap(SlotA, SlotB);
	OnContentsChanged.Broadcast();
	return true;
}

bool AStorageFurniture::ExchangeWithInventory(
	UInventoryComponent* Inventory,
	const int32 InventorySlot,
	const int32 StorageSlot)
{
	if (!Inventory || !Slots.IsValidIndex(StorageSlot))
	{
		return false;
	}
	const TArray<FInventoryEntry>& InvSlots = Inventory->GetSlots();
	if (!InvSlots.IsValidIndex(InventorySlot))
	{
		return false;
	}

	const TSubclassOf<AEquippableItem> FromInventory = InvSlots[InventorySlot].ItemClass;
	const TSubclassOf<AEquippableItem> FromStorage = Slots[StorageSlot].ItemClass;
	if (!FromInventory && !FromStorage)
	{
		return false;
	}
	if (FromInventory && !AcceptsItem(FromInventory))
	{
		return false;
	}

	Slots[StorageSlot].ItemClass = FromInventory;
	if (!Inventory->SetSlotItemClass(InventorySlot, FromStorage))
	{
		Slots[StorageSlot].ItemClass = FromStorage;
		return false;
	}

	OnContentsChanged.Broadcast();
	return true;
}

void AStorageFurniture::SetDoorOpen(const bool bOpen)
{
	if (!bHasDoor || !DoorHinge)
	{
		return;
	}
	DoorHinge->SetRelativeRotation(FRotator(0.0f, bOpen ? DoorOpenYaw : 0.0f, 0.0f));
}

void AStorageFurniture::InitializeInteractionWidget(UUserWidget* Widget)
{
	if (UStorageFurnitureWidget* StorageWidget = Cast<UStorageFurnitureWidget>(Widget))
	{
		StorageWidget->BindStorage(this);
	}

	bInventoryWasOpen = false;
	if (ASpaceshipCrewCharacter* Crew = Cast<ASpaceshipCrewCharacter>(UserPawn))
	{
		if (UInventoryComponent* Inventory = Crew->GetInventory())
		{
			bInventoryWasOpen = Inventory->IsInventoryOpen();
			Crew->SetOpenStorage(this);
			Inventory->SetInventoryOpen(true);
		}
	}
	SetDoorOpen(true);
}

void AStorageFurniture::NotifyUseEnded(APawn* PreviousUser)
{
	SetDoorOpen(false);
	if (ASpaceshipCrewCharacter* Crew = Cast<ASpaceshipCrewCharacter>(PreviousUser))
	{
		if (Crew->GetOpenStorage() == this)
		{
			Crew->SetOpenStorage(nullptr);
		}
		if (!bInventoryWasOpen)
		{
			if (UInventoryComponent* Inventory = Crew->GetInventory())
			{
				Inventory->SetInventoryOpen(false);
			}
		}
	}
	bInventoryWasOpen = false;
}
