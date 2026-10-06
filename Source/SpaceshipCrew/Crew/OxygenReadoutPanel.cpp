#include "OxygenReadoutPanel.h"

#include "Components/BoxComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/OxygenReadoutWidget.h"
#include "UObject/ConstructorHelpers.h"

AOxygenReadoutPanel::AOxygenReadoutPanel()
{
	PrimaryActorTick.bCanEverTick = true;

	UseMode = EUsableEquipmentUseMode::Interact;
	DisplayName = NSLOCTEXT("SpaceshipCrew", "OxygenPanel_Name", "Кислород");
	PromptText = NSLOCTEXT("SpaceshipCrew", "OxygenPanel_Use", "Посмотреть");
	InteractionWidgetClass = UOxygenReadoutWidget::StaticClass();

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded() && DisplayMesh)
	{
		DisplayMesh->SetStaticMesh(CubeMesh.Object);
		DisplayMesh->SetRelativeScale3D(FVector(0.50f, 0.06f, 0.64f));
	}

	// Экран на грани, обращённой в комнату (−Y). Размер квада — DrawSize в сантиметрах, поэтому масштаб меньше единицы.
	constexpr float ScreenWidth = 46.0f;
	constexpr float ScreenHeight = 60.0f;
	constexpr int32 ScreenPixelsX = 512;
	constexpr int32 ScreenPixelsY = 680;
	Screen = CreateDefaultSubobject<UWidgetComponent>(TEXT("Screen"));
	Screen->SetupAttachment(SceneRoot);
	Screen->SetWidgetSpace(EWidgetSpace::World);
	Screen->SetWidgetClass(UOxygenPanelScreenWidget::StaticClass());
	Screen->SetDrawSize(FVector2D(ScreenPixelsX, ScreenPixelsY));
	Screen->SetRelativeScale3D(FVector(1.0f, ScreenWidth / ScreenPixelsX, ScreenHeight / ScreenPixelsY));
	Screen->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	Screen->SetRelativeLocation(FVector(0.0f, -3.4f, 0.0f));
	Screen->SetPivot(FVector2D(0.5f, 0.5f));
	Screen->SetDrawAtDesiredSize(false);
	Screen->SetTwoSided(true);
	Screen->SetBlendMode(EWidgetBlendMode::Opaque);
	Screen->SetBackgroundColor(FLinearColor(0.012f, 0.022f, 0.030f, 1.0f));
	Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Screen->SetCastShadow(false);
	Screen->SetTickMode(ETickMode::Enabled);
	Screen->SetRedrawTime(0.0f);

	if (InteractionVolume)
	{
		InteractionVolume->SetRelativeLocation(FVector(0.0f, -70.0f, 0.0f));
		InteractionVolume->SetBoxExtent(FVector(45.0f, 40.0f, 50.0f));
	}
	if (PromptAnchor)
	{
		PromptAnchor->SetRelativeLocation(FVector(0.0f, -8.0f, 20.0f));
	}
}

void AOxygenReadoutPanel::BeginPlay()
{
	Super::BeginPlay();

	if (DisplayMesh)
	{
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(
			nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			UMaterialInstanceDynamic* Housing = UMaterialInstanceDynamic::Create(Base, this);
			const FLinearColor HousingColor(0.015f, 0.02f, 0.024f, 1.0f);
			Housing->SetVectorParameterValue(TEXT("Color"), HousingColor);
			Housing->SetVectorParameterValue(TEXT("BaseColor"), HousingColor);
			DisplayMesh->SetMaterial(0, Housing);
		}
	}

	RefreshScreen();
}

void AOxygenReadoutPanel::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RefreshScreen();
}

void AOxygenReadoutPanel::RefreshScreen()
{
	if (!Screen)
	{
		return;
	}
	if (UOxygenPanelScreenWidget* Widget = Cast<UOxygenPanelScreenWidget>(Screen->GetUserWidgetObject()))
	{
		Widget->SetPanelActor(this);
	}
}

void AOxygenReadoutPanel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsInUse())
	{
		EndUse();
	}
	Super::EndPlay(EndPlayReason);
}

void AOxygenReadoutPanel::Interact_Implementation(APawn* InstigatorPawn)
{
	Super::Interact_Implementation(InstigatorPawn);
	if (IsInUseBy(InstigatorPawn))
	{
		SetCursorMode(InstigatorPawn, true);
	}
}

void AOxygenReadoutPanel::InitializeInteractionWidget(UUserWidget* Widget)
{
	if (UOxygenReadoutWidget* OxygenWidget = Cast<UOxygenReadoutWidget>(Widget))
	{
		OxygenWidget->SetPanelActor(this);
	}
}

void AOxygenReadoutPanel::NotifyUseEnded(APawn* PreviousUser)
{
	SetCursorMode(PreviousUser, false);
}

void AOxygenReadoutPanel::SetCursorMode(APawn* Pawn, const bool bShowCursor) const
{
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC)
	{
		return;
	}

	if (bShowCursor)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
		return;
	}

	PC->SetInputMode(FInputModeGameOnly());
	PC->SetShowMouseCursor(false);
}
