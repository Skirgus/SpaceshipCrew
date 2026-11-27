#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Crew/FireExtinguisher.h"
#include "Crew/InventoryComponent.h"
#include "Crew/ServiceTool.h"
#include "Crew/SpaceshipCrewCharacter.h"
#include "Crew/StorageFurniture.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

namespace StorageFurnitureTestPrivate
{
	struct FTestWorld
	{
		UWorld* World = nullptr;

		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("StorageFurnitureTest"));
			if (World)
			{
				World->AddToRoot();
			}
		}

		~FTestWorld()
		{
			if (World)
			{
				World->RemoveFromRoot();
				World->DestroyWorld(false);
				World = nullptr;
			}
		}
	};

	static UInventoryComponent* AddInventory(APawn* Pawn)
	{
		UInventoryComponent* Inventory = NewObject<UInventoryComponent>(Pawn, TEXT("Inventory"));
		Inventory->RegisterComponent();
		return Inventory;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FStorageFurnitureTransferTest,
	"SpaceshipCrew.Crew.StorageFurniture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FStorageFurnitureTransferTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace StorageFurnitureTestPrivate;

	FTestWorld Scope;
	TestNotNull(TEXT("world"), Scope.World);
	if (!Scope.World)
	{
		return false;
	}

	AStorageFurniture* Cabinet = Scope.World->SpawnActor<AStorageFurniture>();
	APawn* Pawn = Scope.World->SpawnActor<APawn>();
	TestNotNull(TEXT("cabinet"), Cabinet);
	TestNotNull(TEXT("pawn"), Pawn);
	if (!Cabinet || !Pawn)
	{
		return false;
	}

	UInventoryComponent* Inventory = AddInventory(Pawn);
	int32 ToolSlot = INDEX_NONE;
	TestTrue(TEXT("add tool"), Inventory->TryAddItem(AServiceTool::StaticClass(), ToolSlot));
	TestTrue(TEXT("deposit tool"), Cabinet->DepositFromInventory(Inventory, ToolSlot));
	TestNull(TEXT("slot cleared"), Inventory->GetSlots()[ToolSlot].ItemClass.Get());
	TestTrue(TEXT("stored class"), Cabinet->GetSlots()[0].ItemClass == AServiceTool::StaticClass());
	TestTrue(TEXT("withdraw"), Cabinet->WithdrawToInventory(Inventory, 0));
	TestTrue(TEXT("returned class"), Inventory->GetSlots()[0].ItemClass == AServiceTool::StaticClass());
	TestNull(TEXT("cabinet empty"), Cabinet->GetSlots()[0].ItemClass.Get());

	AStorageFurniture* OneSlot = Scope.World->SpawnActor<AStorageFurniture>();
	OneSlot->SetCapacity(1);
	int32 First = INDEX_NONE;
	TestTrue(TEXT("add extinguisher"), Inventory->TryAddItem(AFireExtinguisher::StaticClass(), First));
	// Инструмент уже вернулся в слот 0. Кладём его, огнетушитель должен остаться.
	TestTrue(TEXT("fill the only slot"), OneSlot->DepositFromInventory(Inventory, 0));
	TestFalse(TEXT("full cabinet rejects"), OneSlot->DepositFromInventory(Inventory, First));
	TestTrue(
		TEXT("rejected item stays"),
		Inventory->GetSlots()[First].ItemClass == AFireExtinguisher::StaticClass());

	AStorageFurniture* ExtinguisherOnly = Scope.World->SpawnActor<AStorageFurniture>();
	ExtinguisherOnly->AcceptedItemClasses.Add(AFireExtinguisher::StaticClass());
	int32 ToolAgain = INDEX_NONE;
	TestTrue(TEXT("add another tool"), Inventory->TryAddItem(AServiceTool::StaticClass(), ToolAgain));
	TestFalse(TEXT("filter rejects tool"), ExtinguisherOnly->DepositFromInventory(Inventory, ToolAgain));
	TestTrue(
		TEXT("tool stayed in inventory"),
		Inventory->GetSlots()[ToolAgain].ItemClass == AServiceTool::StaticClass());
	TestTrue(TEXT("filter accepts extinguisher"), ExtinguisherOnly->DepositFromInventory(Inventory, First));
	TestTrue(
		TEXT("extinguisher stored"),
		ExtinguisherOnly->GetSlots()[0].ItemClass == AFireExtinguisher::StaticClass());

	ASpaceshipCrewCharacter* Crew = Scope.World->SpawnActor<ASpaceshipCrewCharacter>();
	TestNotNull(TEXT("crew"), Crew);
	if (!Crew || !Crew->GetInventory())
	{
		return false;
	}
	UInventoryComponent* CrewInventory = Crew->GetInventory();
	int32 HeldSlot = INDEX_NONE;
	TestTrue(TEXT("crew tool"), CrewInventory->TryAddItem(AServiceTool::StaticClass(), HeldSlot));
	TestTrue(TEXT("hotbar"), CrewInventory->AssignToHotbar(HeldSlot, 0));
	TestTrue(TEXT("equip"), CrewInventory->ActivateHotbarSlot(0));
	TestNotNull(TEXT("held"), CrewInventory->GetHeldItem());

	AStorageFurniture* HandsCabinet = Scope.World->SpawnActor<AStorageFurniture>();
	TestTrue(TEXT("deposit held"), HandsCabinet->DepositFromInventory(CrewInventory, HeldSlot));
	TestNull(TEXT("hands empty"), CrewInventory->GetHeldItem());
	TestTrue(TEXT("held class stored"), HandsCabinet->GetSlots()[0].ItemClass == AServiceTool::StaticClass());

	APawn* DragPawn = Scope.World->SpawnActor<APawn>();
	UInventoryComponent* DragInv = AddInventory(DragPawn);
	int32 DragTool = INDEX_NONE;
	int32 DragExt = INDEX_NONE;
	TestTrue(TEXT("drag tool"), DragInv->TryAddItem(AServiceTool::StaticClass(), DragTool));
	TestTrue(TEXT("drag extinguisher"), DragInv->TryAddItem(AFireExtinguisher::StaticClass(), DragExt));
	AStorageFurniture* Grid = Scope.World->SpawnActor<AStorageFurniture>();
	TestTrue(TEXT("place into chosen cabinet cell"), Grid->ExchangeWithInventory(DragInv, DragTool, 3));
	TestNull(TEXT("source inventory cell empty"), DragInv->GetSlots()[DragTool].ItemClass.Get());
	TestNull(TEXT("earlier cabinet cell stays empty"), Grid->GetSlots()[0].ItemClass.Get());
	TestTrue(TEXT("chosen cabinet cell"), Grid->GetSlots()[3].ItemClass == AServiceTool::StaticClass());

	TestTrue(TEXT("swap onto occupied cabinet cell"), Grid->ExchangeWithInventory(DragInv, DragExt, 3));
	TestTrue(TEXT("cabinet received extinguisher"), Grid->GetSlots()[3].ItemClass == AFireExtinguisher::StaticClass());
	TestTrue(TEXT("inventory received tool"), DragInv->GetSlots()[DragExt].ItemClass == AServiceTool::StaticClass());

	TestTrue(TEXT("reorder cabinet"), Grid->SwapSlots(3, 1));
	TestTrue(TEXT("moved within cabinet"), Grid->GetSlots()[1].ItemClass == AFireExtinguisher::StaticClass());
	TestNull(TEXT("old cabinet cell empty"), Grid->GetSlots()[3].ItemClass.Get());

	TestTrue(TEXT("withdraw into chosen inventory cell"), Grid->ExchangeWithInventory(DragInv, 5, 1));
	TestTrue(TEXT("landed in chosen cell"), DragInv->GetSlots()[5].ItemClass == AFireExtinguisher::StaticClass());
	TestNull(TEXT("first free inventory cell untouched"), DragInv->GetSlots()[0].ItemClass.Get());
	TestNull(TEXT("cabinet cell cleared"), Grid->GetSlots()[1].ItemClass.Get());

	AStorageFurniture* FilteredDrop = Scope.World->SpawnActor<AStorageFurniture>();
	FilteredDrop->AcceptedItemClasses.Add(AFireExtinguisher::StaticClass());
	TestFalse(TEXT("drag of rejected class does nothing"), FilteredDrop->ExchangeWithInventory(DragInv, DragExt, 0));
	TestTrue(TEXT("rejected tool stays"), DragInv->GetSlots()[DragExt].ItemClass == AServiceTool::StaticClass());
	TestNull(TEXT("filtered cabinet stays empty"), FilteredDrop->GetSlots()[0].ItemClass.Get());

	return true;
}

#endif
