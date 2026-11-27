#include "ReactorModePanel.h"

#include "Components/BoxComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/ReactorModePanelWidget.h"
#include "UObject/ConstructorHelpers.h"

AReactorModePanel::AReactorModePanel()
{
	PrimaryActorTick.bCanEverTick = true;

	UseMode = EUsableEquipmentUseMode::Occupy;
	DisplayName = NSLOCTEXT("SpaceshipCrew", "ReactorModePanel_Name", "Реактор");
	PromptText = NSLOCTEXT("SpaceshipCrew", "ReactorModePanel_Use", "Занять");
	InteractionWidgetClass = UReactorModePanelWidget::StaticClass();
	ReleaseOffset = FVector(-60.0f, 0.0f, 0.0f);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded() && DisplayMesh)
	{
		DisplayMesh->SetStaticMesh(CubeMesh.Object);
		// Пластина в размер штатного экрана на консоли машины: 78 × 3 × 50 см.
		DisplayMesh->SetRelativeScale3D(FVector(0.78f, 0.03f, 0.50f));
	}

	constexpr float ScreenWidth = 72.0f;
	constexpr float ScreenHeight = 44.0f;
	constexpr int32 ScreenPixelsX = 720;
	constexpr int32 ScreenPixelsY = 440;
	Screen = CreateDefaultSubobject<UWidgetComponent>(TEXT("Screen"));
	Screen->SetupAttachment(SceneRoot);
	Screen->SetWidgetSpace(EWidgetSpace::World);
	Screen->SetWidgetClass(UReactorModePanelScreenWidget::StaticClass());
	Screen->SetDrawSize(FVector2D(ScreenPixelsX, ScreenPixelsY));
	Screen->SetRelativeScale3D(FVector(1.0f, ScreenWidth / ScreenPixelsX, ScreenHeight / ScreenPixelsY));
	Screen->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	Screen->SetRelativeLocation(FVector(0.0f, -1.8f, 0.0f));
	Screen->SetPivot(FVector2D(0.5f, 0.5f));
	Screen->SetDrawAtDesiredSize(false);
	Screen->SetTwoSided(true);
	Screen->SetBlendMode(EWidgetBlendMode::Opaque);
	Screen->SetBackgroundColor(FLinearColor(0.012f, 0.022f, 0.030f, 1.0f));
	Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Screen->SetCastShadow(false);
	Screen->SetTickMode(ETickMode::Enabled);
	Screen->SetRedrawTime(0.0f);

	if (UseAnchor)
	{
		// Перед экраном (−Y). Центр пульта на экране машины (Z=-100), капсула на палубе.
		UseAnchor->SetRelativeLocation(FVector(0.0f, -80.0f, 12.0f));
		UseAnchor->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
	}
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

void AReactorModePanel::BeginPlay()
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

void AReactorModePanel::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RefreshScreen();
}

void AReactorModePanel::RefreshScreen()
{
	if (!Screen)
	{
		return;
	}
	if (UReactorModePanelScreenWidget* Widget = Cast<UReactorModePanelScreenWidget>(Screen->GetUserWidgetObject()))
	{
		Widget->RefreshFromShip();
	}
}

void AReactorModePanel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsInUse())
	{
		EndUse();
	}
	Super::EndPlay(EndPlayReason);
}

void AReactorModePanel::Interact_Implementation(APawn* InstigatorPawn)
{
	Super::Interact_Implementation(InstigatorPawn);
	if (IsInUseBy(InstigatorPawn))
	{
		SetCursorMode(InstigatorPawn, true);
	}
}

void AReactorModePanel::InitializeInteractionWidget(UUserWidget* Widget)
{
	if (UReactorModePanelWidget* ModeWidget = Cast<UReactorModePanelWidget>(Widget))
	{
		ModeWidget->SetPanelActor(this);
	}
}

void AReactorModePanel::NotifyUseEnded(APawn* PreviousUser)
{
	SetCursorMode(PreviousUser, false);
}

void AReactorModePanel::SetCursorMode(APawn* Pawn, const bool bShowCursor) const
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
