#include "SpaceshipShipBuilderPlayerController.h"

#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"
#include "ShipBuilder/ShipBuilderModulePreviewActor.h"
#include "ShipBuilder/ShipBuilderDomainGlue.h"
#include "ShipBuilder/ShipBuilderGridConstants.h"
#include "ShipModuleCatalog.h"
#include "ShipModuleDefinition.h"
#include "ShipModuleTypes.h"
#include "UI/SSpaceshipShipBuilderRoot.h"
#include "Menu/SpaceshipCrewLevelTravel.h"
#include "ShipBuilder/ShipBlueprintNaming.h"
#include "ShipBuilder/ShipBlueprintRegistry.h"
#include "ShipBuilder/ShipBlueprintSessionSubsystem.h"
#include "ShipBuilder/ShipBlueprintTypes.h"
#include "Misc/MessageDialog.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputCoreTypes.h"
#include "GameFramework/InputSettings.h"

ASpaceshipShipBuilderPlayerController::ASpaceshipShipBuilderPlayerController()
{
	BuildShipBuilderInput();
}

namespace SpaceshipShipBuilderInputPrivate
{
	static constexpr float DragGridStepXY = 800.0f;
	static constexpr float DragGridStepZ = 400.0f;
	static constexpr float SelectionScreenRadiusPx = 140.0f;
}

void ASpaceshipShipBuilderPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalPlayerController())
	{
		return;
	}

	ApplyLoadedDocumentToDraft();

	bShowMouseCursor = true;
	FInputModeGameAndUI Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
	if (UWorld* World = GetWorld())
	{
		EnsurePreviewActor();
		RefreshPreviewFromDraft();

		if (UGameViewportClient* ViewportClient = World->GetGameViewport())
		{
			ShipBuilderSlate = SNew(SSpaceshipShipBuilderRoot).OwnerPC(this);
			ViewportClient->AddViewportWidgetContent(ShipBuilderSlate.ToSharedRef(), 20);
			ShipBuilderSlate->RequestRefresh();
		}
	}
}

void ASpaceshipShipBuilderPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveShipBuilderMappingContext();
	if (PreviewActor)
	{
		PreviewActor->Destroy();
		PreviewActor = nullptr;
	}

	if (ShipBuilderSlate.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			if (UGameViewportClient* ViewportClient = World->GetGameViewport())
			{
				ViewportClient->RemoveViewportWidgetContent(ShipBuilderSlate.ToSharedRef());
			}
		}
		ShipBuilderSlate.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ASpaceshipShipBuilderPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		BindShipBuilderInput(EnhancedInput);
		AddShipBuilderMappingContext();
	}
}

void ASpaceshipShipBuilderPlayerController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	UpdateHoveredModuleUnderCursor();
	UpdateModuleDrag();
}

TArray<EShipModuleType> ASpaceshipShipBuilderPlayerController::GetCatalogModuleTypesSorted() const
{
	TSet<EShipModuleType> Seen;
	if (const UShipModuleCatalog* Cat = GetModuleCatalog())
	{
		for (UShipModuleDefinition* Def : Cat->GetAllModules())
		{
			if (Def)
			{
				Seen.Add(Def->ModuleType);
			}
		}
	}
	TArray<EShipModuleType> Out = Seen.Array();
	Out.Sort([](const EShipModuleType& A, const EShipModuleType& B)
	{
		return static_cast<uint8>(A) < static_cast<uint8>(B);
	});
	return Out;
}

void ASpaceshipShipBuilderPlayerController::EnsureCatalogCategoryIndexValid()
{
	const TArray<EShipModuleType> Types = GetCatalogModuleTypesSorted();
	if (Types.Num() == 0)
	{
		CatalogCategoryIndex = 0;
		return;
	}
	CatalogCategoryIndex = FMath::Clamp(CatalogCategoryIndex, 0, Types.Num() - 1);
}

void ASpaceshipShipBuilderPlayerController::CycleCatalogCategory(const int32 Delta)
{
	if (!bCatalogOpen || Delta == 0)
	{
		return;
	}
	const TArray<EShipModuleType> Types = GetCatalogModuleTypesSorted();
	if (Types.Num() == 0)
	{
		return;
	}
	const int32 N = Types.Num();
	CatalogCategoryIndex = ((CatalogCategoryIndex + Delta) % N + N) % N;
	EnsureCatalogCategoryIndexValid();
	if (ShipBuilderSlate.IsValid())
	{
		ShipBuilderSlate->RebuildCatalogPanel();
	}
	RefreshShipBuilderUi();
}

void ASpaceshipShipBuilderPlayerController::CatalogCyclePrev()
{
	CycleCatalogCategory(-1);
}

void ASpaceshipShipBuilderPlayerController::CatalogCycleNext()
{
	CycleCatalogCategory(1);
}

UShipModuleCatalog* ASpaceshipShipBuilderPlayerController::GetModuleCatalog() const
{
	if (UGameInstance* GI = GetGameInstance())
	{
		return GI->GetSubsystem<UShipModuleCatalog>();
	}
	return nullptr;
}

FShipBuildValidationResult ASpaceshipShipBuilderPlayerController::ComputeValidation() const
{
	const UShipModuleCatalog* Catalog = GetModuleCatalog();
	FShipBuildValidationResult Result;
	if (!Catalog)
	{
		Result.bIsValid = false;
		Result.bIsPlayReady = false;
		Result.Errors.Add(TEXT("Каталог модулей недоступен."));
		Result.PlayBlockers = Result.Errors;
		return Result;
	}

	FCatalogShipBuildModuleResolver Resolver(*Catalog);
	FShipBuildDomainModel Model(Resolver);
	FString Error;
	if (!SpaceshipCrew_BuildDomainFromDraftChain(Draft, Resolver, Model, Error))
	{
		Result.bIsValid = false;
		Result.bIsPlayReady = false;
		if (!Error.IsEmpty())
		{
			Result.Errors.Add(Error);
		}
		Result.PlayBlockers = Result.Errors;
		return Result;
	}
	return Model.Validate();
}

void ASpaceshipShipBuilderPlayerController::SetHoveredCatalogModule(const FName ModuleId)
{
	if (HoveredCatalogModuleId == ModuleId)
	{
		return;
	}
	HoveredCatalogModuleId = ModuleId;
	if (ShipBuilderSlate.IsValid())
	{
		ShipBuilderSlate->Invalidate(EInvalidateWidgetReason::LayoutAndVolatility);
	}
}

int32 ASpaceshipShipBuilderPlayerController::GetDraftTotalCreditCost() const
{
	const UShipModuleCatalog* Catalog = GetModuleCatalog();
	if (!Catalog)
	{
		return 0;
	}
	int32 Sum = 0;
	for (const FName Id : Draft.ModuleIds)
	{
		if (const UShipModuleDefinition* Mod = Catalog->FindModuleById(Id))
		{
			Sum += Mod->GetEffectiveCreditCost();
		}
	}
	return Sum;
}

void ASpaceshipShipBuilderPlayerController::AppendModuleToDraft(const FName ModuleId)
{
	if (ModuleId.IsNone())
	{
		return;
	}

	const UShipModuleCatalog* Catalog = GetModuleCatalog();

	const FName NewInstanceId = MakeNextDraftInstanceId();
	FShipBuilderDraftConfig::FPlacedModule NewModule;
	NewModule.InstanceId = NewInstanceId;
	NewModule.ModuleId = ModuleId;
	NewModule.YawStep = ((PendingPlacementYawStep % 4) + 4) % 4;
	NewModule.GridPos = Catalog
		? SpaceshipCrew_ComputeNextDraftAppendCornerCell(
			Draft,
			[Catalog](const FName Id) { return Catalog->FindModuleById(Id); },
			PendingPlacementZ)
		: FIntVector(Draft.PlacedModules.Num(), 0, PendingPlacementZ);
	Draft.PlacedModules.Add(NewModule);

	RebuildConnectionsFromAdjacency();

	SyncLegacyModuleIds();
	NotifyDraftChanged();
	RefreshPreviewFromDraft();
	RefreshShipBuilderUi();
}

UShipBlueprintSessionSubsystem* ASpaceshipShipBuilderPlayerController::GetBlueprintSession() const
{
	if (UGameInstance* GI = GetGameInstance())
	{
		return GI->GetSubsystem<UShipBlueprintSessionSubsystem>();
	}
	return nullptr;
}

void ASpaceshipShipBuilderPlayerController::ApplyLoadedDocumentToDraft()
{
	if (UShipBlueprintSessionSubsystem* Session = GetBlueprintSession())
	{
		Session->ApplyPendingToDraft(Draft);
		SyncLegacyModuleIds();

		if (Draft.PlacedModules.Num() > 0
			&& Session->GetSessionConst().PendingDocument.SchemaVersion < FShipBlueprintDocument::CurrentSchemaVersion)
		{
			if (UShipModuleCatalog* Catalog = GetModuleCatalog())
			{
				SpaceshipCrew_MigrateDraftGridPosCenterToCorner(
					Draft,
					[Catalog](const FName ModuleId) { return Catalog->FindModuleById(ModuleId); });
				Session->GetSession().PendingDocument.SchemaVersion = FShipBlueprintDocument::CurrentSchemaVersion;
				Session->MarkDirty();
			}
		}

		// Шаблоны/старые JSON без Connections: восстановить стыковки по соседству на сетке.
		if (Draft.Connections.Num() == 0 && Draft.PlacedModules.Num() >= 2)
		{
			RebuildConnectionsFromAdjacency();
			SyncLegacyModuleIds();
		}

		SyncSessionFromDraft();
	}
}

void ASpaceshipShipBuilderPlayerController::SyncSessionFromDraft()
{
	if (UShipBlueprintSessionSubsystem* Session = GetBlueprintSession())
	{
		Session->UpdatePendingLayout(Draft, GetDraftTotalCreditCost());
	}
}

void ASpaceshipShipBuilderPlayerController::NotifyDraftChanged()
{
	if (UShipBlueprintSessionSubsystem* Session = GetBlueprintSession())
	{
		Session->UpdatePendingLayout(Draft, GetDraftTotalCreditCost());
		Session->MarkDirty();
	}
}

bool ASpaceshipShipBuilderPlayerController::IsNewShipEditSession() const
{
	if (const UShipBlueprintSessionSubsystem* Session = GetBlueprintSession())
	{
		return Session->GetSessionConst().EditSource == EShipBlueprintEditSource::New;
	}
	return false;
}

FText ASpaceshipShipBuilderPlayerController::GetShipSessionTitle() const
{
	if (const UShipBlueprintSessionSubsystem* Session = GetBlueprintSession())
	{
		const FShipBlueprintSession& S = Session->GetSessionConst();
		if (!S.DisplayName.IsEmpty())
		{
			return S.DisplayName;
		}
		if (!S.SourceShipId.IsNone())
		{
			return FText::FromName(S.SourceShipId);
		}
	}
	return NSLOCTEXT("SpaceshipCrew", "NewShipTitle", "Новый корабль");
}

bool ASpaceshipShipBuilderPlayerController::CanSaveShipInPlace() const
{
	if (const UShipBlueprintSessionSubsystem* Session = GetBlueprintSession())
	{
		return Session->CanSaveInPlace();
	}
	return false;
}

bool ASpaceshipShipBuilderPlayerController::RequiresSaveShipAs() const
{
	if (const UShipBlueprintSessionSubsystem* Session = GetBlueprintSession())
	{
		return Session->RequiresSaveAs();
	}
	return true;
}

bool ASpaceshipShipBuilderPlayerController::IsShipSessionDirty() const
{
	if (const UShipBlueprintSessionSubsystem* Session = GetBlueprintSession())
	{
		return Session->GetSessionConst().bDirty;
	}
	return false;
}

bool ASpaceshipShipBuilderPlayerController::TrySaveShip(FString& OutError)
{
	if (UShipBlueprintSessionSubsystem* Session = GetBlueprintSession())
	{
		SyncSessionFromDraft();
		if (Session->RequiresSaveAs())
		{
			OutError = TEXT("Используйте «Сохранить как…».");
			return false;
		}
		return Session->SaveCurrent(OutError);
	}
	OutError = TEXT("Сессия недоступна.");
	return false;
}

bool ASpaceshipShipBuilderPlayerController::TrySaveShipAs(const FString& DisplayName, FString& OutError)
{
	if (DisplayName.IsEmpty())
	{
		OutError = TEXT("Введите имя корабля.");
		return false;
	}

	UShipBlueprintRegistry* Registry = nullptr;
	if (UGameInstance* GI = GetGameInstance())
	{
		Registry = GI->GetSubsystem<UShipBlueprintRegistry>();
	}

	const FName CandidateId = ShipBlueprintNaming::MakeShipIdFromDisplayName(DisplayName);
	FName SaveId = CandidateId;

	if (Registry && Registry->DoesPlayerBlueprintExist(CandidateId))
	{
		const FText Prompt = FText::Format(
			NSLOCTEXT(
				"SpaceshipCrew",
				"SaveAsOverwritePrompt",
				"Корабль с идентификатором «{0}» уже существует.\n\nДа — перезаписать.\nНет — сохранить как новый файл (с суффиксом)."),
			FText::FromName(CandidateId));

		const EAppReturnType::Type Choice = FMessageDialog::Open(EAppMsgType::YesNo, Prompt);
		if (Choice == EAppReturnType::Yes)
		{
			SaveId = CandidateId;
		}
		else
		{
			int32 Suffix = 1;
			while (Registry->DoesPlayerBlueprintExist(
				ShipBlueprintNaming::MakeUniquePlayerShipId(DisplayName, Suffix)))
			{
				++Suffix;
			}
			SaveId = ShipBlueprintNaming::MakeUniquePlayerShipId(DisplayName, Suffix);
		}
	}

	if (UShipBlueprintSessionSubsystem* Session = GetBlueprintSession())
	{
		SyncSessionFromDraft();
		return Session->SaveAs(SaveId, FText::FromString(DisplayName), OutError);
	}
	OutError = TEXT("Сессия недоступна.");
	return false;
}

bool ASpaceshipShipBuilderPlayerController::ConfirmDiscardDirtyAndContinue(TFunctionRef<void()> OnConfirmed)
{
	if (!IsShipSessionDirty())
	{
		OnConfirmed();
		return true;
	}

	const EAppReturnType::Type Result = FMessageDialog::Open(
		EAppMsgType::YesNo,
		NSLOCTEXT("SpaceshipCrew", "DiscardShipChanges", "Есть несохранённые изменения. Выйти без сохранения?"));
	if (Result == EAppReturnType::Yes)
	{
		OnConfirmed();
		return true;
	}
	return false;
}

void ASpaceshipShipBuilderPlayerController::RequestExitToMainMenu()
{
	ConfirmDiscardDirtyAndContinue([this]()
	{
		RequestExitToMainMenuForce();
	});
}

void ASpaceshipShipBuilderPlayerController::RequestExitToMainMenuForce()
{
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::OpenLevel(
			World,
			FName(SpaceshipCrewLevelTravel::GetPlayMapPackagePath()),
			false,
			SpaceshipCrewLevelTravel::GetMainMenuGameOptions());
	}
}

void ASpaceshipShipBuilderPlayerController::RefreshShipBuilderUi()
{
	if (ShipBuilderSlate.IsValid())
	{
		ShipBuilderSlate->Invalidate(EInvalidateWidgetReason::LayoutAndVolatility);
	}
}

void ASpaceshipShipBuilderPlayerController::EnsurePreviewActor()
{
	if (PreviewActor || !GetWorld())
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	PreviewActor = GetWorld()->SpawnActor<AShipBuilderModulePreviewActor>(
		AShipBuilderModulePreviewActor::StaticClass(),
		FVector::ZeroVector,
		FRotator::ZeroRotator,
		SpawnParams);
}

void ASpaceshipShipBuilderPlayerController::RefreshPreviewFromDraft()
{
	EnsurePreviewActor();
	if (!PreviewActor)
	{
		return;
	}

	if (UShipModuleCatalog* Catalog = GetModuleCatalog())
	{
		PreviewActor->SetSelectedModuleInstanceId(SelectedModuleInstanceId);
		PreviewActor->SetHoveredModuleInstanceId(HoveredModuleInstanceId);
		PreviewActor->SetDragGhostTarget(
			bHasDragTargetCell,
			bDraggingModule ? DraggedModuleInstanceId : SelectedModuleInstanceId,
			DragTargetCell);

		FShipBuilderDraftConfig PreviewDraft = Draft;
		if (bDraggingModule && bHasDragTargetCell && !DraggedModuleInstanceId.IsNone())
		{
			const int32 DragIndex = FindDraftModuleIndexByInstanceId(DraggedModuleInstanceId);
			if (PreviewDraft.PlacedModules.IsValidIndex(DragIndex))
			{
				PreviewDraft.PlacedModules[DragIndex].GridPos = DragTargetCell;
				SpaceshipCrew_RebuildDraftConnectionsFromAdjacency(
					PreviewDraft,
					[Catalog](const FName ModuleId) { return Catalog->FindModuleById(ModuleId); },
					SpaceshipShipBuilderInputPrivate::DragGridStepXY,
					SpaceshipShipBuilderInputPrivate::DragGridStepZ);
			}
		}

		PreviewActor->RebuildFromDraft(PreviewDraft, *Catalog);
		const FShipBuildValidationResult Validation = ComputeValidation();
		PreviewActor->SetPreviewDamageEnabled(!Validation.bIsValid);
	}
}

void ASpaceshipShipBuilderPlayerController::RotatePlacementLeft()
{
	const int32 SelectedIndex = FindDraftModuleIndexByInstanceId(SelectedModuleInstanceId);
	if (Draft.PlacedModules.IsValidIndex(SelectedIndex))
	{
		FShipBuilderDraftConfig::FPlacedModule& Selected = Draft.PlacedModules[SelectedIndex];
		Selected.YawStep = (Selected.YawStep + 3) % 4;
		RebuildConnectionsFromAdjacency();
		NotifyDraftChanged();
		RefreshPreviewFromDraft();
		RefreshShipBuilderUi();
		return;
	}
	PendingPlacementYawStep = (PendingPlacementYawStep + 3) % 4;
	RefreshShipBuilderUi();
}

void ASpaceshipShipBuilderPlayerController::RotatePlacementRight()
{
	const int32 SelectedIndex = FindDraftModuleIndexByInstanceId(SelectedModuleInstanceId);
	if (Draft.PlacedModules.IsValidIndex(SelectedIndex))
	{
		FShipBuilderDraftConfig::FPlacedModule& Selected = Draft.PlacedModules[SelectedIndex];
		Selected.YawStep = (Selected.YawStep + 1) % 4;
		RebuildConnectionsFromAdjacency();
		NotifyDraftChanged();
		RefreshPreviewFromDraft();
		RefreshShipBuilderUi();
		return;
	}
	PendingPlacementYawStep = (PendingPlacementYawStep + 1) % 4;
	RefreshShipBuilderUi();
}

void ASpaceshipShipBuilderPlayerController::MovePlacementUp()
{
	const int32 SelectedIndex = FindDraftModuleIndexByInstanceId(SelectedModuleInstanceId);
	if (Draft.PlacedModules.IsValidIndex(SelectedIndex))
	{
		++Draft.PlacedModules[SelectedIndex].GridPos.Z;
		RebuildConnectionsFromAdjacency();
		NotifyDraftChanged();
		RefreshPreviewFromDraft();
		RefreshShipBuilderUi();
		return;
	}
	++PendingPlacementZ;
	RefreshShipBuilderUi();
}

void ASpaceshipShipBuilderPlayerController::MovePlacementDown()
{
	const int32 SelectedIndex = FindDraftModuleIndexByInstanceId(SelectedModuleInstanceId);
	if (Draft.PlacedModules.IsValidIndex(SelectedIndex))
	{
		--Draft.PlacedModules[SelectedIndex].GridPos.Z;
		RebuildConnectionsFromAdjacency();
		NotifyDraftChanged();
		RefreshPreviewFromDraft();
		RefreshShipBuilderUi();
		return;
	}
	--PendingPlacementZ;
	RefreshShipBuilderUi();
}

void ASpaceshipShipBuilderPlayerController::OnBuilderLook(const FInputActionValue& Value)
{
	if (!bRightMouseLookActive)
	{
		return;
	}

	const FVector2D Look = Value.Get<FVector2D>();
	if (Look.IsNearlyZero())
	{
		return;
	}

	float FovScale = 1.0f;
	if (const UInputSettings* Settings = GetDefault<UInputSettings>())
	{
		if (Settings->bEnableFOVScaling && PlayerCameraManager)
		{
			FovScale = Settings->FOVScale * PlayerCameraManager->GetFOVAngle();
		}
	}

	constexpr float LookSensitivity = 0.12f;
	FRotator NewRotation = GetControlRotation();
	NewRotation.Yaw += Look.X * FovScale * LookSensitivity;
	NewRotation.Pitch = FMath::ClampAngle(
		NewRotation.Pitch - Look.Y * FovScale * LookSensitivity, -85.0f, 85.0f);
	SetControlRotation(NewRotation);
}

void ASpaceshipShipBuilderPlayerController::OnRightMouseLookPressed()
{
	bRightMouseLookActive = true;
}

void ASpaceshipShipBuilderPlayerController::OnRightMouseLookReleased()
{
	bRightMouseLookActive = false;
}

void ASpaceshipShipBuilderPlayerController::BuildShipBuilderInput()
{
	auto MakeDigital = [this](const TCHAR* Name) -> UInputAction*
	{
		UInputAction* Action = CreateDefaultSubobject<UInputAction>(Name);
		Action->ValueType = EInputActionValueType::Boolean;
		return Action;
	};

	LookAction = CreateDefaultSubobject<UInputAction>(TEXT("IA_BuilderLook"));
	LookAction->ValueType = EInputActionValueType::Axis2D;
	OrbitAction = MakeDigital(TEXT("IA_BuilderOrbit"));
	SelectAction = MakeDigital(TEXT("IA_BuilderSelect"));
	CatalogAction = MakeDigital(TEXT("IA_BuilderCatalog"));
	ChecklistAction = MakeDigital(TEXT("IA_BuilderChecklist"));
	ExitAction = MakeDigital(TEXT("IA_BuilderExit"));
	CatalogPrevAction = MakeDigital(TEXT("IA_BuilderCatalogPrev"));
	CatalogNextAction = MakeDigital(TEXT("IA_BuilderCatalogNext"));
	RotateRightAction = MakeDigital(TEXT("IA_BuilderRotateRight"));
	RotateLeftAction = MakeDigital(TEXT("IA_BuilderRotateLeft"));
	MoveUpAction = MakeDigital(TEXT("IA_BuilderMoveUp"));
	MoveDownAction = MakeDigital(TEXT("IA_BuilderMoveDown"));

	ShipBuilderMappingContext = CreateDefaultSubobject<UInputMappingContext>(TEXT("IMC_ShipBuilder"));
	if (!ShipBuilderMappingContext->GetMappings().IsEmpty())
	{
		return;
	}

	UInputModifierScalar* LookScale = CreateDefaultSubobject<UInputModifierScalar>(TEXT("Mod_BuilderLook"));
	LookScale->Scalar = FVector(0.07, 0.07, 0.0);
	UInputModifierSwizzleAxis* LookSwizzle = CreateDefaultSubobject<UInputModifierSwizzleAxis>(TEXT("Mod_BuilderLookSwizzle"));
	LookSwizzle->Order = EInputAxisSwizzle::YXZ;

	ShipBuilderMappingContext->MapKey(LookAction, EKeys::MouseX).Modifiers.Add(LookScale);
	FEnhancedActionKeyMapping& MouseY = ShipBuilderMappingContext->MapKey(LookAction, EKeys::MouseY);
	MouseY.Modifiers.Add(LookScale);
	MouseY.Modifiers.Add(LookSwizzle);

	ShipBuilderMappingContext->MapKey(OrbitAction, EKeys::RightMouseButton);
	ShipBuilderMappingContext->MapKey(SelectAction, EKeys::LeftMouseButton);
	ShipBuilderMappingContext->MapKey(CatalogAction, EKeys::G);
	ShipBuilderMappingContext->MapKey(ChecklistAction, EKeys::C);
	ShipBuilderMappingContext->MapKey(ExitAction, EKeys::Tab);
	ShipBuilderMappingContext->MapKey(CatalogPrevAction, EKeys::Q);
	ShipBuilderMappingContext->MapKey(CatalogNextAction, EKeys::T);
	ShipBuilderMappingContext->MapKey(RotateRightAction, EKeys::R);
	ShipBuilderMappingContext->MapKey(RotateLeftAction, EKeys::E);
	ShipBuilderMappingContext->MapKey(MoveUpAction, EKeys::PageUp);
	ShipBuilderMappingContext->MapKey(MoveDownAction, EKeys::PageDown);
}

void ASpaceshipShipBuilderPlayerController::BindShipBuilderInput(UEnhancedInputComponent* Input)
{
	const ASpaceshipShipBuilderPlayerController* Defaults = GetDefault<ASpaceshipShipBuilderPlayerController>();
	if (!Input || !Defaults || bShipBuilderInputBound)
	{
		return;
	}
	bShipBuilderInputBound = true;

	Input->BindAction(Defaults->LookAction, ETriggerEvent::Triggered, this, &ASpaceshipShipBuilderPlayerController::OnBuilderLook);
	Input->BindAction(Defaults->OrbitAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::OnRightMouseLookPressed);
	Input->BindAction(Defaults->OrbitAction, ETriggerEvent::Completed, this, &ASpaceshipShipBuilderPlayerController::OnRightMouseLookReleased);
	Input->BindAction(Defaults->OrbitAction, ETriggerEvent::Canceled, this, &ASpaceshipShipBuilderPlayerController::OnRightMouseLookReleased);
	Input->BindAction(Defaults->SelectAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::OnSelectOrBeginDragPressed);
	Input->BindAction(Defaults->SelectAction, ETriggerEvent::Completed, this, &ASpaceshipShipBuilderPlayerController::OnEndDragReleased);
	Input->BindAction(Defaults->SelectAction, ETriggerEvent::Canceled, this, &ASpaceshipShipBuilderPlayerController::OnEndDragReleased);
	Input->BindAction(Defaults->CatalogAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::ToggleCatalog);
	Input->BindAction(Defaults->ChecklistAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::ToggleChecklist);
	Input->BindAction(Defaults->ExitAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::OnExitPressed);
	Input->BindAction(Defaults->CatalogPrevAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::CatalogCyclePrev);
	Input->BindAction(Defaults->CatalogNextAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::CatalogCycleNext);
	Input->BindAction(Defaults->RotateRightAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::RotatePlacementRight);
	Input->BindAction(Defaults->RotateLeftAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::RotatePlacementLeft);
	Input->BindAction(Defaults->MoveUpAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::MovePlacementUp);
	Input->BindAction(Defaults->MoveDownAction, ETriggerEvent::Started, this, &ASpaceshipShipBuilderPlayerController::MovePlacementDown);
}

void ASpaceshipShipBuilderPlayerController::AddShipBuilderMappingContext()
{
	const ASpaceshipShipBuilderPlayerController* Defaults = GetDefault<ASpaceshipShipBuilderPlayerController>();
	if (bShipBuilderMappingAdded || !Defaults || !Defaults->ShipBuilderMappingContext)
	{
		return;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer)
	{
		return;
	}

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		Subsystem->AddMappingContext(Defaults->ShipBuilderMappingContext, 0);
		bShipBuilderMappingAdded = true;
	}
}

void ASpaceshipShipBuilderPlayerController::RemoveShipBuilderMappingContext()
{
	const ASpaceshipShipBuilderPlayerController* Defaults = GetDefault<ASpaceshipShipBuilderPlayerController>();
	if (!bShipBuilderMappingAdded || !Defaults || !Defaults->ShipBuilderMappingContext)
	{
		return;
	}

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			Subsystem->RemoveMappingContext(Defaults->ShipBuilderMappingContext);
		}
	}
	bShipBuilderMappingAdded = false;
}

void ASpaceshipShipBuilderPlayerController::OnSelectOrBeginDragPressed()
{
	bDraggingModule = TrySelectModuleUnderCursor();
	if (!bDraggingModule && !HoveredModuleInstanceId.IsNone())
	{
		SelectedModuleInstanceId = HoveredModuleInstanceId;
		bDraggingModule = true;
	}
	bDragMovementActivated = bDraggingModule;
	DraggedModuleInstanceId = bDraggingModule ? SelectedModuleInstanceId : NAME_None;
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (GetMousePosition(MouseX, MouseY))
	{
		DragStartMousePos = FVector2D(MouseX, MouseY);
	}
	if (bDraggingModule)
	{
		const int32 ModuleIndex = FindDraftModuleIndexByInstanceId(DraggedModuleInstanceId);
		if (Draft.PlacedModules.IsValidIndex(ModuleIndex))
		{
			DragTargetCell = Draft.PlacedModules[ModuleIndex].GridPos;
			bHasDragTargetCell = true;
			RefreshPreviewFromDraft();
		}
	}
}

void ASpaceshipShipBuilderPlayerController::OnEndDragReleased()
{
	if (bDraggingModule && bHasDragTargetCell)
	{
		const int32 ModuleIndex = FindDraftModuleIndexByInstanceId(DraggedModuleInstanceId);
		if (Draft.PlacedModules.IsValidIndex(ModuleIndex))
		{
			const UShipModuleCatalog* Catalog = GetModuleCatalog();
			const UShipModuleDefinition* MovingDef = Catalog
				? Catalog->FindModuleById(Draft.PlacedModules[ModuleIndex].ModuleId)
				: nullptr;
			if (MovingDef)
			{
				FShipBuilderPlacedModule CandidateModule = Draft.PlacedModules[ModuleIndex];
				CandidateModule.GridPos = DragTargetCell;

				const bool bPlacementChanged = CandidateModule.GridPos != Draft.PlacedModules[ModuleIndex].GridPos
					|| CandidateModule.YawStep != Draft.PlacedModules[ModuleIndex].YawStep;
				if (bPlacementChanged
					&& !IsFootprintOccupied(
						DragTargetCell,
						MovingDef->GetEffectiveCellSize(),
						DraggedModuleInstanceId)
					&& !SpaceshipCrew_WouldModulePlacementOverlap(
						Draft,
						DraggedModuleInstanceId,
						CandidateModule,
						*MovingDef,
						[Catalog](const FName ModuleId) { return Catalog->FindModuleById(ModuleId); },
						SpaceshipShipBuilderInputPrivate::DragGridStepXY,
						SpaceshipShipBuilderInputPrivate::DragGridStepZ))
				{
					Draft.PlacedModules[ModuleIndex].GridPos = CandidateModule.GridPos;
					RebuildConnectionsFromAdjacency();
					NotifyDraftChanged();
					RefreshPreviewFromDraft();
					RefreshShipBuilderUi();
				}
			}
		}
	}
	bDraggingModule = false;
	bDragMovementActivated = false;
	bHasDragTargetCell = false;
	DraggedModuleInstanceId = NAME_None;
	SelectedModuleInstanceId = NAME_None;
	RefreshPreviewFromDraft();
}

void ASpaceshipShipBuilderPlayerController::UpdateModuleDrag()
{
	if (!bDraggingModule || DraggedModuleInstanceId.IsNone())
	{
		return;
	}
	UShipModuleCatalog* Catalog = GetModuleCatalog();
	if (!Catalog)
	{
		return;
	}

	const int32 ModuleIndex = FindDraftModuleIndexByInstanceId(DraggedModuleInstanceId);
	if (!Draft.PlacedModules.IsValidIndex(ModuleIndex))
	{
		return;
	}

	FVector WorldOrigin = FVector::ZeroVector;
	FVector WorldDirection = FVector::ForwardVector;
	if (!DeprojectMousePositionToWorld(WorldOrigin, WorldDirection))
	{
		return;
	}

	const FIntVector& CurrentPos = Draft.PlacedModules[ModuleIndex].GridPos;
	const UShipModuleDefinition* MovingDef = Catalog->FindModuleById(Draft.PlacedModules[ModuleIndex].ModuleId);
	if (!MovingDef)
	{
		return;
	}

	const float ModuleHalfZ = MovingDef->Size.Z * 0.5f;
	const float DragPlaneZ = static_cast<float>(CurrentPos.Z) * SpaceshipShipBuilderInputPrivate::DragGridStepZ + ModuleHalfZ;
	const float Den = WorldDirection.Z;
	if (FMath::IsNearlyZero(Den))
	{
		return;
	}
	const float T = (DragPlaneZ - WorldOrigin.Z) / Den;
	if (T <= 0.0f)
	{
		return;
	}

	const FVector HitPoint = WorldOrigin + WorldDirection * T;
	const FIntVector MovingCells = MovingDef->GetEffectiveCellSize();
	const FVector DesiredCenter(
		HitPoint.X,
		HitPoint.Y,
		static_cast<float>(CurrentPos.Z) * SpaceshipShipBuilderInputPrivate::DragGridStepZ + MovingDef->Size.Z * 0.5f);
	const FIntVector RawCorner = ShipBuilderGrid::WorldCenterToGridCorner(
		DesiredCenter,
		MovingCells,
		SpaceshipShipBuilderInputPrivate::DragGridStepXY,
		SpaceshipShipBuilderInputPrivate::DragGridStepZ);
	const FIntVector PreviousCell = DragTargetCell;
	const FIntVector CandidateCell = FindBestSnappedCell(RawCorner, DraggedModuleInstanceId);
	if (bHasDragTargetCell && CandidateCell == PreviousCell)
	{
		return;
	}

	DragTargetCell = CandidateCell;
	bHasDragTargetCell = true;
	RefreshPreviewFromDraft();
}

void ASpaceshipShipBuilderPlayerController::UpdateHoveredModuleUnderCursor()
{
	const FName PreviousHover = HoveredModuleInstanceId;
	HoveredModuleInstanceId = NAME_None;

	if (Draft.PlacedModules.Num() == 0)
	{
		return;
	}
	UShipModuleCatalog* Catalog = GetModuleCatalog();
	if (!Catalog)
	{
		return;
	}

	float BestDistSq = TNumericLimits<float>::Max();
	for (const FShipBuilderDraftConfig::FPlacedModule& Placed : Draft.PlacedModules)
	{
		const UShipModuleDefinition* Def = Catalog->FindModuleById(Placed.ModuleId);
		if (!Def)
		{
			continue;
		}
		const FVector Center = SpaceshipCrew_ComputeModuleWorldCenter(
			Placed,
			*Def,
			SpaceshipShipBuilderInputPrivate::DragGridStepXY,
			SpaceshipShipBuilderInputPrivate::DragGridStepZ);
		FVector2D ScreenPos;
		if (!ProjectWorldLocationToScreen(Center, ScreenPos))
		{
			continue;
		}
		float MouseX = 0.0f;
		float MouseY = 0.0f;
		if (!GetMousePosition(MouseX, MouseY))
		{
			continue;
		}
		const float DistSq = FVector2D::DistSquared(FVector2D(MouseX, MouseY), ScreenPos);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			HoveredModuleInstanceId = Placed.InstanceId;
		}
	}

	if (BestDistSq > FMath::Square(SpaceshipShipBuilderInputPrivate::SelectionScreenRadiusPx))
	{
		HoveredModuleInstanceId = NAME_None;
	}
	if (PreviousHover != HoveredModuleInstanceId && !bDraggingModule)
	{
		RefreshPreviewFromDraft();
	}
}

bool ASpaceshipShipBuilderPlayerController::TrySelectModuleUnderCursor()
{
	const FName PreviousSelection = SelectedModuleInstanceId;
	SelectedModuleInstanceId = NAME_None;
	if (Draft.PlacedModules.Num() == 0)
	{
		return false;
	}
	UShipModuleCatalog* Catalog = GetModuleCatalog();
	if (!Catalog)
	{
		return false;
	}

	float BestDistSq = TNumericLimits<float>::Max();
	for (const FShipBuilderDraftConfig::FPlacedModule& Placed : Draft.PlacedModules)
	{
		const UShipModuleDefinition* Def = Catalog->FindModuleById(Placed.ModuleId);
		if (!Def)
		{
			continue;
		}
		const FVector Center = SpaceshipCrew_ComputeModuleWorldCenter(
			Placed,
			*Def,
			SpaceshipShipBuilderInputPrivate::DragGridStepXY,
			SpaceshipShipBuilderInputPrivate::DragGridStepZ);
		FVector2D ScreenPos;
		if (!ProjectWorldLocationToScreen(Center, ScreenPos))
		{
			continue;
		}
		float MouseX = 0.0f;
		float MouseY = 0.0f;
		if (!GetMousePosition(MouseX, MouseY))
		{
			continue;
		}
		const float DistSq = FVector2D::DistSquared(FVector2D(MouseX, MouseY), ScreenPos);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			SelectedModuleInstanceId = Placed.InstanceId;
		}
	}

	const bool bHasSelection = !SelectedModuleInstanceId.IsNone()
		&& BestDistSq <= FMath::Square(SpaceshipShipBuilderInputPrivate::SelectionScreenRadiusPx);
	if (!bHasSelection)
	{
		SelectedModuleInstanceId = NAME_None;
	}
	if (PreviousSelection != SelectedModuleInstanceId)
	{
		RefreshPreviewFromDraft();
	}
	return bHasSelection;
}

int32 ASpaceshipShipBuilderPlayerController::FindDraftModuleIndexByInstanceId(const FName InstanceId) const
{
	return Draft.PlacedModules.IndexOfByPredicate([InstanceId](const FShipBuilderDraftConfig::FPlacedModule& Placed)
	{
		return Placed.InstanceId == InstanceId;
	});
}

void ASpaceshipShipBuilderPlayerController::SyncLegacyModuleIds()
{
	Draft.ModuleIds.Reset(Draft.PlacedModules.Num());
	for (const FShipBuilderDraftConfig::FPlacedModule& Placed : Draft.PlacedModules)
	{
		Draft.ModuleIds.Add(Placed.ModuleId);
	}
}

FName ASpaceshipShipBuilderPlayerController::MakeNextDraftInstanceId() const
{
	return *FString::Printf(TEXT("Draft%d"), Draft.PlacedModules.Num());
}

void ASpaceshipShipBuilderPlayerController::RecomputeDraftConnectionSockets()
{
	auto FindPlacedByInstance = [this](const FName InstanceId) -> const FShipBuilderDraftConfig::FPlacedModule*
	{
		const int32 Index = FindDraftModuleIndexByInstanceId(InstanceId);
		return Draft.PlacedModules.IsValidIndex(Index) ? &Draft.PlacedModules[Index] : nullptr;
	};

	for (FShipBuilderDraftConfig::FConnection& Link : Draft.Connections)
	{
		const FShipBuilderDraftConfig::FPlacedModule* A = FindPlacedByInstance(Link.ModuleAInstanceId);
		const FShipBuilderDraftConfig::FPlacedModule* B = FindPlacedByInstance(Link.ModuleBInstanceId);
		if (!A || !B)
		{
			continue;
		}

		const bool bVertical = A->GridPos.Z != B->GridPos.Z;
		if (bVertical)
		{
			Link.ModuleASocketName = A->GridPos.Z > B->GridPos.Z ? FName(TEXT("Bottom")) : FName(TEXT("Top"));
			Link.ModuleBSocketName = A->GridPos.Z > B->GridPos.Z ? FName(TEXT("Top")) : FName(TEXT("Bottom"));
			continue;
		}

		const FIntVector Delta = A->GridPos - B->GridPos;
		const FIntVector DeltaFromAToB(-Delta.X, -Delta.Y, -Delta.Z);
		Link.ModuleASocketName = SpaceshipCrew_LocalSocketForGridDelta(DeltaFromAToB, A->YawStep);
		Link.ModuleBSocketName = SpaceshipCrew_LocalSocketForGridDelta(Delta, B->YawStep);
	}
}

void ASpaceshipShipBuilderPlayerController::RebuildConnectionsFromAdjacency()
{
	const UShipModuleCatalog* Catalog = GetModuleCatalog();
	if (!Catalog)
	{
		return;
	}

	SpaceshipCrew_RebuildDraftConnectionsFromAdjacency(
		Draft,
		[Catalog](const FName ModuleId) { return Catalog->FindModuleById(ModuleId); },
		SpaceshipShipBuilderInputPrivate::DragGridStepXY,
		SpaceshipShipBuilderInputPrivate::DragGridStepZ);
}

bool ASpaceshipShipBuilderPlayerController::IsFootprintOccupied(
	const FIntVector& CornerCell,
	const FIntVector& CellSize,
	const FName IgnoreInstanceId) const
{
	const UShipModuleCatalog* Catalog = GetModuleCatalog();
	for (const FShipBuilderDraftConfig::FPlacedModule& Placed : Draft.PlacedModules)
	{
		if (!IgnoreInstanceId.IsNone() && Placed.InstanceId == IgnoreInstanceId)
		{
			continue;
		}
		const UShipModuleDefinition* OtherDef = Catalog ? Catalog->FindModuleById(Placed.ModuleId) : nullptr;
		if (!OtherDef)
		{
			continue;
		}
		if (ShipBuilderGrid::DoFootprintsOverlap(
			CornerCell,
			CellSize,
			Placed.GridPos,
			OtherDef->GetEffectiveCellSize()))
		{
			return true;
		}
	}
	return false;
}

FIntVector ASpaceshipShipBuilderPlayerController::FindBestSnappedCell(
	const FIntVector& RawCornerCell,
	const FName MovingInstanceId) const
{
	const int32 MovingIndex = FindDraftModuleIndexByInstanceId(MovingInstanceId);
	if (!Draft.PlacedModules.IsValidIndex(MovingIndex))
	{
		return RawCornerCell;
	}

	const UShipModuleCatalog* Catalog = GetModuleCatalog();
	if (!Catalog)
	{
		return RawCornerCell;
	}

	const FShipBuilderDraftConfig::FPlacedModule& MovingModule = Draft.PlacedModules[MovingIndex];
	const UShipModuleDefinition* MovingDef = Catalog->FindModuleById(MovingModule.ModuleId);
	if (!MovingDef)
	{
		return RawCornerCell;
	}

	FIntVector BestCell = RawCornerCell;
	SpaceshipCrew_TryFindBestSocketSnapCell(
		Draft,
		MovingModule,
		*MovingDef,
		RawCornerCell,
		MovingInstanceId,
		[Catalog](const FName ModuleId) { return Catalog->FindModuleById(ModuleId); },
		BestCell,
		SpaceshipShipBuilderInputPrivate::DragGridStepXY,
		SpaceshipShipBuilderInputPrivate::DragGridStepZ,
		900.0f);
	return BestCell;
}

void ASpaceshipShipBuilderPlayerController::ToggleCatalog()
{
	bCatalogOpen = !bCatalogOpen;
	if (bCatalogOpen)
	{
		bChecklistOpen = false;
		EnsureCatalogCategoryIndexValid();
		if (ShipBuilderSlate.IsValid())
		{
			ShipBuilderSlate->RebuildCatalogPanel();
		}
	}
	RefreshShipBuilderUi();
}

void ASpaceshipShipBuilderPlayerController::ToggleChecklist()
{
	bChecklistOpen = !bChecklistOpen;
	if (bChecklistOpen)
	{
		bCatalogOpen = false;
	}
	RefreshShipBuilderUi();
}

void ASpaceshipShipBuilderPlayerController::OnExitPressed()
{
	RequestExitToMainMenu();
}
