#include "ElectricityPanel.h"

#include "Components/BoxComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/ElectricityPanelWidget.h"
#include "UObject/ConstructorHelpers.h"

AElectricityPanel::AElectricityPanel()
{
	PrimaryActorTick.bCanEverTick = true;

	UseMode = EUsableEquipmentUseMode::Occupy;
	DisplayName = NSLOCTEXT("SpaceshipCrew", "ElectricityPanel_Name", "Электричество");
	PromptText = NSLOCTEXT("SpaceshipCrew", "ElectricityPanel_Use", "Занять");
	InteractionWidgetClass = UElectricityPanelWidget::StaticClass();
	ReleaseOffset = FVector(-60.0f, 0.0f, 0.0f);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded() && DisplayMesh)
	{
		DisplayMesh->SetStaticMesh(CubeMesh.Object);
		DisplayMesh->SetRelativeScale3D(FVector(0.50f, 0.06f, 0.64f));
	}

	constexpr float ScreenWidth = 46.0f;
	constexpr float ScreenHeight = 60.0f;
	constexpr int32 ScreenPixelsX = 512;
	constexpr int32 ScreenPixelsY = 680;
	Screen = CreateDefaultSubobject<UWidgetComponent>(TEXT("Screen"));
	Screen->SetupAttachment(SceneRoot);
	Screen->SetWidgetSpace(EWidgetSpace::World);
	Screen->SetWidgetClass(UElectricityPanelScreenWidget::StaticClass());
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

	if (UseAnchor)
	{
		// Перед экраном (−Y), капсула на палубе. Смотрит на пульт.
		UseAnchor->SetRelativeLocation(FVector(0.0f, -80.0f, -48.0f));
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

void AElectricityPanel::BeginPlay()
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

void AElectricityPanel::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RefreshScreen();
}

void AElectricityPanel::RefreshScreen()
{
	if (!Screen)
	{
		return;
	}
	if (UElectricityPanelScreenWidget* Widget = Cast<UElectricityPanelScreenWidget>(Screen->GetUserWidgetObject()))
	{
		Widget->SetPanelActor(this);
		Widget->RefreshFromShip();
	}
}

void AElectricityPanel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsInUse())
	{
		EndUse();
	}
	Super::EndPlay(EndPlayReason);
}

void AElectricityPanel::Interact_Implementation(APawn* InstigatorPawn)
{
	Super::Interact_Implementation(InstigatorPawn);
	if (IsInUseBy(InstigatorPawn))
	{
		SetCursorMode(InstigatorPawn, true);
	}
}

void AElectricityPanel::InitializeInteractionWidget(UUserWidget* Widget)
{
	if (UElectricityPanelWidget* PowerWidget = Cast<UElectricityPanelWidget>(Widget))
	{
		PowerWidget->SetPanelActor(this);
	}
}

void AElectricityPanel::NotifyUseEnded(APawn* PreviousUser)
{
	SetCursorMode(PreviousUser, false);
}

void AElectricityPanel::SetCursorMode(APawn* Pawn, const bool bShowCursor) const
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
