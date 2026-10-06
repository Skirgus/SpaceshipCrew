#include "ShipBuilder/ShipBuilderModulePreviewActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ShipBuilder/ShipBuilderDomainGlue.h"
#include "ShipBuilder/ShipBuilderGridConstants.h"
#include "ShipModule/ShipBuildDomain.h"
#include "ShipModule/ShipModuleCatalog.h"
#include "ShipModule/ShipModuleDefinition.h"
#include "ShipModule/ShipModuleTypes.h"
#include "ShipModule/ShipModuleVisualOverride.h"
#include "UsableEquipment.h"
#include "Engine/World.h"
#include "Math/RotationMatrix.h"
#include "UObject/ConstructorHelpers.h"

namespace ShipBuilderPreviewActorPrivate
{
	static constexpr float GridStepXY = 800.0f;
	static constexpr float GridStepZ = 400.0f;

	static bool IsHorizontalDoorwaySocket(const UShipModuleDefinition& Def, const FName SocketName)
	{
		TArray<FShipModuleContactPoint> PlacementSockets;
		Def.GatherContactPointsForPlacement(PlacementSockets);
		for (const FShipModuleContactPoint& CP : PlacementSockets)
		{
			if (CP.SocketName == SocketName)
			{
				return CP.SocketType == EShipModuleSocketType::Horizontal
					|| CP.SocketType == EShipModuleSocketType::Universal;
			}
		}

		const FString Socket = SocketName.ToString().ToLower();
		return Socket.Contains(TEXT("front"))
			|| Socket.Contains(TEXT("back"))
			|| Socket.Contains(TEXT("rear"))
			|| Socket.Contains(TEXT("left"))
			|| Socket.Contains(TEXT("right"));
	}

	static bool IsVerticalDoorwaySocket(const UShipModuleDefinition& Def, const FName SocketName)
	{
		TArray<FShipModuleContactPoint> PlacementSockets;
		Def.GatherContactPointsForPlacement(PlacementSockets);
		for (const FShipModuleContactPoint& CP : PlacementSockets)
		{
			if (CP.SocketName == SocketName)
			{
				return CP.SocketType == EShipModuleSocketType::Vertical
					|| CP.SocketType == EShipModuleSocketType::Universal;
			}
		}

		const FString Socket = SocketName.ToString().ToLower();
		return Socket.Contains(TEXT("top")) || Socket.Contains(TEXT("bottom"));
	}

	static bool FindSocketRelativeLocation(const UShipModuleDefinition& Def, const FName SocketName, FVector& OutLocation)
	{
		TArray<FShipModuleContactPoint> PlacementSockets;
		Def.GatherContactPointsForPlacement(PlacementSockets);
		for (const FShipModuleContactPoint& CP : PlacementSockets)
		{
			if (CP.SocketName == SocketName)
			{
				OutLocation = CP.RelativeLocation;
				return true;
			}
		}

		for (const FShipModuleContactPoint& CP : PlacementSockets)
		{
			if (SpaceshipCrew_DoPanelSocketsMatch(SocketName, CP.SocketName))
			{
				OutLocation = CP.RelativeLocation;
				return true;
			}
		}

		return false;
	}

	static FVector DoorFrameCenterOnWallPlane(const FVector& SocketLocation, const FVector& Half, const float T)
	{
		if (FMath::IsNearlyEqual(FMath::Abs(SocketLocation.X), Half.X, 1.0f))
		{
			return FVector(FMath::Sign(SocketLocation.X) * (Half.X - T * 0.5f), SocketLocation.Y, SocketLocation.Z);
		}
		if (FMath::IsNearlyEqual(FMath::Abs(SocketLocation.Y), Half.Y, 1.0f))
		{
			return FVector(SocketLocation.X, FMath::Sign(SocketLocation.Y) * (Half.Y - T * 0.5f), SocketLocation.Z);
		}
		return SocketLocation;
	}

	static FName MakePanelSocketName(const TCHAR* FacePrefix, const int32 IX, const int32 IY, const int32 IZ)
	{
		return FName(*FString::Printf(TEXT("%s_X%d_Y%d_Z%d"), FacePrefix, IX, IY, IZ));
	}

	static FName ForcedOpeningSocketForSide(const FIntVector& Cells, const EShipModuleOpeningSide Side)
	{
		const int32 MidY = FMath::Max(0, (Cells.Y - 1) / 2);
		const int32 MidZ = FMath::Max(0, (Cells.Z - 1) / 2);
		const int32 MidX = FMath::Max(0, (Cells.X - 1) / 2);
		switch (Side)
		{
		case EShipModuleOpeningSide::Front:
			return MakePanelSocketName(TEXT("Front"), Cells.X - 1, MidY, MidZ);
		case EShipModuleOpeningSide::Back:
			return MakePanelSocketName(TEXT("Back"), 0, MidY, MidZ);
		case EShipModuleOpeningSide::Left:
			return MakePanelSocketName(TEXT("Left"), MidX, 0, MidZ);
		case EShipModuleOpeningSide::Right:
			return MakePanelSocketName(TEXT("Right"), MidX, Cells.Y - 1, MidZ);
		default:
			return NAME_None;
		}
	}
}

AShipBuilderModulePreviewActor::AShipBuilderModulePreviewActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (CubeMesh.Succeeded())
	{
		PanelMesh = CubeMesh.Object;
		DoorFrameMesh = CubeMesh.Object;
		DamagedPanelMesh = CubeMesh.Object;
		SolidModuleMesh = CubeMesh.Object;
	}
	if (BasicShapeMaterial.Succeeded())
	{
		SocketMarkerBaseMaterial = BasicShapeMaterial.Object;
	}
}

UInstancedStaticMeshComponent& AShipBuilderModulePreviewActor::GetOrCreatePool(
	TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>>& Pools,
	UStaticMesh* Mesh,
	const TCHAR* NamePrefix,
	bool bEnableCollision)
{
	check(Mesh);
	if (TObjectPtr<UInstancedStaticMeshComponent>* Existing = Pools.Find(Mesh))
	{
		return *Existing->Get();
	}

	const FName ComponentName = *FString::Printf(TEXT("%s_%s"), NamePrefix, *Mesh->GetName());
	UInstancedStaticMeshComponent* NewComponent = NewObject<UInstancedStaticMeshComponent>(this, ComponentName);
	NewComponent->SetupAttachment(Root);
	NewComponent->SetMobility(EComponentMobility::Static);
	if (bEnableCollision)
	{
		// Profile first — SetCollisionEnabled alone leaves default "NoCollision" profile on new ISMs.
		NewComponent->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		NewComponent->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	else
	{
		NewComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	NewComponent->SetCastShadow(true);
	NewComponent->SetStaticMesh(Mesh);
	// ISM must explicitly inherit mesh materials; missing "Used with Instanced Static Meshes"
	// on a material otherwise falls back to WorldGrid/Default in PIE.
	NewComponent->EmptyOverrideMaterials();
	const TArray<FStaticMaterial>& MeshMaterials = Mesh->GetStaticMaterials();
	for (int32 MaterialIndex = 0; MaterialIndex < MeshMaterials.Num(); ++MaterialIndex)
	{
		if (UMaterialInterface* Material = Mesh->GetMaterial(MaterialIndex))
		{
			NewComponent->SetMaterial(MaterialIndex, Material);
		}
	}
	NewComponent->RegisterComponent();

	Pools.Add(Mesh, NewComponent);
	return *NewComponent;
}

void AShipBuilderModulePreviewActor::ClearPools(
	TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>>& Pools)
{
	for (TPair<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>>& Entry : Pools)
	{
		if (Entry.Value)
		{
			Entry.Value->ClearInstances();
		}
	}
}

void AShipBuilderModulePreviewActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearSpawnedDoors();
	ClearSpawnedEquipment();
	Super::EndPlay(EndPlayReason);
}

void AShipBuilderModulePreviewActor::ClearSpawnedEquipment()
{
	for (AUsableEquipment* Equipment : SpawnedEquipment)
	{
		if (IsValid(Equipment))
		{
			Equipment->Destroy();
		}
	}
	SpawnedEquipment.Reset();
}

void AShipBuilderModulePreviewActor::ClearSpawnedDoors()
{
	for (AModuleDoor* Door : SpawnedDoors)
	{
		if (IsValid(Door))
		{
			Door->Destroy();
		}
	}
	SpawnedDoors.Reset();
}

void AShipBuilderModulePreviewActor::SpawnModuleEquipment(
	const UShipModuleDefinition& Def,
	const FTransform& ModuleTransform)
{
	const UShipModuleVisualOverride* VisualOverride = Def.GetVisualOverride();
	UWorld* World = GetWorld();
	if (!VisualOverride || !World)
	{
		return;
	}

	for (const FShipModuleEquipmentPlacement& Placement : VisualOverride->EquipmentPlacements)
	{
		UClass* EquipmentClass = Placement.EquipmentClass.IsNull()
			? nullptr
			: Placement.EquipmentClass.LoadSynchronous();
		if (!EquipmentClass || !EquipmentClass->IsChildOf(AUsableEquipment::StaticClass()))
		{
			continue;
		}

		const FTransform WorldTransform = Placement.RelativeTransform * ModuleTransform;
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AUsableEquipment* Equipment = World->SpawnActor<AUsableEquipment>(EquipmentClass, WorldTransform, Params);
		if (!Equipment)
		{
			continue;
		}
		Equipment->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
		SpawnedEquipment.Add(Equipment);
	}
}

void AShipBuilderModulePreviewActor::ConfigureSelectionComponent(UInstancedStaticMeshComponent& Component) const
{
	Component.SetRenderCustomDepth(true);
	Component.SetCustomDepthStencilValue(252);
}

void AShipBuilderModulePreviewActor::ConfigureSocketMarkerComponent(UInstancedStaticMeshComponent& Component) const
{
	Component.SetRenderCustomDepth(true);
	Component.SetCustomDepthStencilValue(253);
	if (SocketMarkerBaseMaterial && !Cast<UMaterialInstanceDynamic>(Component.GetMaterial(0)))
	{
		Component.SetMaterial(0, SocketMarkerBaseMaterial);
	}
	if (UMaterialInstanceDynamic* ExistingMid = Cast<UMaterialInstanceDynamic>(Component.GetMaterial(0)))
	{
		ExistingMid->SetVectorParameterValue(TEXT("Color"), SocketMarkerColor);
		ExistingMid->SetVectorParameterValue(TEXT("BaseColor"), SocketMarkerColor);
		ExistingMid->SetVectorParameterValue(TEXT("Tint"), SocketMarkerColor);
		ExistingMid->SetVectorParameterValue(TEXT("EmissiveColor"), SocketMarkerColor * 4.0f);
		return;
	}
	if (UMaterialInterface* BaseMaterial = Component.GetMaterial(0))
	{
		if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BaseMaterial, const_cast<AShipBuilderModulePreviewActor*>(this)))
		{
			Mid->SetVectorParameterValue(TEXT("Color"), SocketMarkerColor);
			Mid->SetVectorParameterValue(TEXT("BaseColor"), SocketMarkerColor);
			Mid->SetVectorParameterValue(TEXT("Tint"), SocketMarkerColor);
			Mid->SetVectorParameterValue(TEXT("EmissiveColor"), SocketMarkerColor * 4.0f);
			Component.SetMaterial(0, Mid);
		}
	}
}

FVector AShipBuilderModulePreviewActor::GetDragGhostWorldCenter(const FVector& ModuleSize) const
{
	const FVector CornerWorld(
		static_cast<float>(DragGhostGridPos.X) * ShipBuilderGrid::PanelUnitXY,
		static_cast<float>(DragGhostGridPos.Y) * ShipBuilderGrid::PanelUnitXY,
		static_cast<float>(DragGhostGridPos.Z) * ShipBuilderGrid::PanelUnitZ);
	return CornerWorld + ModuleSize * 0.5f;
}

void AShipBuilderModulePreviewActor::AddBoxInstance(
	UInstancedStaticMeshComponent& Component,
	const FVector& Center,
	const FVector& Size) const
{
	const FVector Scale = Size / 100.0f;
	const FTransform Transform(FRotator::ZeroRotator, Center, Scale);
	AddTransformInstance(Component, Transform);
}

void AShipBuilderModulePreviewActor::AddEffectiveSocketMarkerInstances(
	const UShipModuleDefinition& Def,
	const FTransform& ModuleTransform,
	UInstancedStaticMeshComponent& SocketPool,
	const float MarkerSize,
	const float InSocketMarkerOffset) const
{
	TArray<FShipModuleContactPoint> Effective;
	Def.GatherContactPointsForPlacement(Effective);
	for (const FShipModuleContactPoint& CP : Effective)
	{
		const FVector N = CP.RelativeLocation.GetSafeNormal();
		const FVector Pos = ModuleTransform.TransformPosition(CP.RelativeLocation + N * InSocketMarkerOffset);
		AddBoxInstance(SocketPool, Pos, FVector(MarkerSize, MarkerSize, MarkerSize));
	}
}

void AShipBuilderModulePreviewActor::AddTransformInstance(
	UInstancedStaticMeshComponent& Component,
	const FTransform& Transform) const
{
	Component.AddInstance(Transform);
}

void AShipBuilderModulePreviewActor::AddShellPanel(
	UInstancedStaticMeshComponent& NormalComponent,
	UInstancedStaticMeshComponent* DamagedComponent,
	const FVector& Center,
	const FVector& Size,
	int32& InOutPanelOrdinal) const
{
	const bool bUseDamaged = bPreviewDamage
		&& DamageEveryNthPanel > 1
		&& DamagedComponent != nullptr
		&& ((InOutPanelOrdinal + 1) % DamageEveryNthPanel == 0);

	AddBoxInstance(bUseDamaged ? *DamagedComponent : NormalComponent, Center, Size);
	++InOutPanelOrdinal;
}

void AShipBuilderModulePreviewActor::AddRotatedSelectionOutline(
	UInstancedStaticMeshComponent& SelectionPool,
	const FRotator& ModuleYaw,
	const FVector& Center,
	const FVector& Size,
	const float Pad,
	const float Thickness) const
{
	const float OutlineTopZ = Size.Z * 0.5f + Thickness * 0.5f + Pad * 0.15f;
	const float OuterX = Size.X + 2.0f * Pad;
	const float OuterY = Size.Y + 2.0f * Pad;

	const auto AddBar = [&](const FVector& LocalCenter, const FVector& BarSize)
	{
		const FTransform BarTransform(
			ModuleYaw,
			Center + ModuleYaw.RotateVector(LocalCenter),
			BarSize / 100.0f);
		AddTransformInstance(SelectionPool, BarTransform);
	};

	AddBar(FVector(0.0f, -OuterY * 0.5f + Thickness * 0.5f, OutlineTopZ), FVector(OuterX, Thickness, Thickness));
	AddBar(FVector(0.0f, OuterY * 0.5f - Thickness * 0.5f, OutlineTopZ), FVector(OuterX, Thickness, Thickness));
	AddBar(FVector(-OuterX * 0.5f + Thickness * 0.5f, 0.0f, OutlineTopZ), FVector(Thickness, OuterY, Thickness));
	AddBar(FVector(OuterX * 0.5f - Thickness * 0.5f, 0.0f, OutlineTopZ), FVector(Thickness, OuterY, Thickness));
}

void AShipBuilderModulePreviewActor::AddDoorOpeningFrame(
	UInstancedStaticMeshComponent& FrameComponent,
	const FRotator& ModuleYaw,
	const FVector& ModuleCenter,
	const FVector& LocalWallCenter,
	const float WallThickness,
	const float WallSpan,
	const float WallHeight,
	const bool bNormalAlongX,
	const float InOpenWidth,
	const float InOpenHeight) const
{
	// Коридорный вырез 240×260; дверь может передать свой размер (корма шлюза шире).
	const float OpenWidth = FMath::Clamp(InOpenWidth, 80.0f, FMath::Max(80.0f, WallSpan - 2.0f * WallThickness));
	const float OpenHeight = FMath::Clamp(InOpenHeight, 120.0f, FMath::Max(120.0f, WallHeight - 2.0f * WallThickness));

	const auto AddFrameBox = [&](const FVector& LocalCenter, const FVector& Size)
	{
		const FTransform FrameTransform(
			ModuleYaw,
			ModuleCenter + ModuleYaw.RotateVector(LocalCenter),
			Size / 100.0f);
		AddTransformInstance(FrameComponent, FrameTransform);
	};

	const float SideWidth = (WallSpan - OpenWidth) * 0.5f;
	if (SideWidth > 1.0f)
	{
		if (bNormalAlongX)
		{
			AddFrameBox(
				LocalWallCenter + FVector(0.0f, -WallSpan * 0.5f + SideWidth * 0.5f, 0.0f),
				FVector(WallThickness, SideWidth, WallHeight));
			AddFrameBox(
				LocalWallCenter + FVector(0.0f, WallSpan * 0.5f - SideWidth * 0.5f, 0.0f),
				FVector(WallThickness, SideWidth, WallHeight));
		}
		else
		{
			AddFrameBox(
				LocalWallCenter + FVector(-WallSpan * 0.5f + SideWidth * 0.5f, 0.0f, 0.0f),
				FVector(SideWidth, WallThickness, WallHeight));
			AddFrameBox(
				LocalWallCenter + FVector(WallSpan * 0.5f - SideWidth * 0.5f, 0.0f, 0.0f),
				FVector(SideWidth, WallThickness, WallHeight));
		}
	}

	// Walkable threshold across the dock seam. Module floors meet edge-to-edge at the
	// shared wall; without a sill the character falls through the hatch gap.
	constexpr float SillHeight = 16.0f;
	{
		constexpr float SillDepthExtra = 40.0f; // overlap into both modules
		const float SillDepth = WallThickness + SillDepthExtra;
		const float SillCenterZ = -WallHeight * 0.5f + SillHeight * 0.5f; // top ≈ FloorTopLocalZ
		if (bNormalAlongX)
		{
			AddFrameBox(
				LocalWallCenter + FVector(0.0f, 0.0f, SillCenterZ),
				FVector(SillDepth, OpenWidth, SillHeight));
		}
		else
		{
			AddFrameBox(
				LocalWallCenter + FVector(0.0f, 0.0f, SillCenterZ),
				FVector(OpenWidth, SillDepth, SillHeight));
		}
	}

	// Lintel above the opening (opening starts at sill top).
	const float OpeningTopZ = -WallHeight * 0.5f + SillHeight + OpenHeight;
	const float TopHeight = WallHeight * 0.5f - OpeningTopZ;
	if (TopHeight > 1.0f)
	{
		if (bNormalAlongX)
		{
			AddFrameBox(
				LocalWallCenter + FVector(0.0f, 0.0f, OpeningTopZ + TopHeight * 0.5f),
				FVector(WallThickness, OpenWidth, TopHeight));
		}
		else
		{
			AddFrameBox(
				LocalWallCenter + FVector(0.0f, 0.0f, OpeningTopZ + TopHeight * 0.5f),
				FVector(OpenWidth, WallThickness, TopHeight));
		}
	}
}

void AShipBuilderModulePreviewActor::AddPanelHatchFrame(
	UInstancedStaticMeshComponent& FrameComponent,
	const FRotator& ModuleYaw,
	const FVector& ModuleCenter,
	const FVector& LocalPanelCenter,
	const float Thickness,
	const float HatchSpan) const
{
	const float OpenSize = FMath::Clamp(160.0f, 80.0f, FMath::Max(80.0f, HatchSpan - 2.0f * Thickness));
	const float SideWidth = (HatchSpan - OpenSize) * 0.5f;

	const auto AddFrameBox = [&](const FVector& LocalCenter, const FVector& Size)
	{
		const FTransform FrameTransform(
			ModuleYaw,
			ModuleCenter + ModuleYaw.RotateVector(LocalCenter),
			Size / 100.0f);
		AddTransformInstance(FrameComponent, FrameTransform);
	};

	if (SideWidth > 1.0f)
	{
		AddFrameBox(
			LocalPanelCenter + FVector(-HatchSpan * 0.5f + SideWidth * 0.5f, 0.0f, 0.0f),
			FVector(SideWidth, HatchSpan, Thickness));
		AddFrameBox(
			LocalPanelCenter + FVector(HatchSpan * 0.5f - SideWidth * 0.5f, 0.0f, 0.0f),
			FVector(SideWidth, HatchSpan, Thickness));
		AddFrameBox(
			LocalPanelCenter + FVector(0.0f, -HatchSpan * 0.5f + SideWidth * 0.5f, 0.0f),
			FVector(OpenSize, SideWidth, Thickness));
		AddFrameBox(
			LocalPanelCenter + FVector(0.0f, HatchSpan * 0.5f - SideWidth * 0.5f, 0.0f),
			FVector(OpenSize, SideWidth, Thickness));
	}
}

bool AShipBuilderModulePreviewActor::ShouldForceOpeningForSide(
	const UShipModuleDefinition& Definition,
	const EShipModuleOpeningSide Side)
{
	return Definition.ModuleType == EShipModuleType::Airlock
		&& Definition.ForcedOpeningSide == Side;
}

UStaticMesh* AShipBuilderModulePreviewActor::ResolveMeshForType(
	const TMap<EShipModuleType, TObjectPtr<UStaticMesh>>& Overrides,
	const UStaticMesh* DefaultMesh,
	const EShipModuleType ModuleType)
{
	if (const TObjectPtr<UStaticMesh>* OverrideMesh = Overrides.Find(ModuleType))
	{
		return OverrideMesh->Get();
	}
	return const_cast<UStaticMesh*>(DefaultMesh);
}

void AShipBuilderModulePreviewActor::RebuildFromDraft(
	const FShipBuilderDraftConfig& Draft,
	const UShipModuleCatalog& Catalog)
{
	if (!Root)
	{
		return;
	}

	ClearPools(PanelMeshPools);
	ClearPools(DamagedPanelMeshPools);
	ClearPools(DoorFrameMeshPools);
	ClearPools(SolidMeshPools);
	ClearPools(OverrideMeshPools);
	ClearPools(OpeningMeshPools);
	ClearPools(PassageCollisionPools);
	ClearPools(SelectionMeshPools);
	ClearPools(SocketMarkerPools);
	ClearSpawnedDoors();
	ClearSpawnedEquipment();

	if (Draft.ModuleIds.Num() == 0)
	{
		return;
	}
	if (!PanelMesh)
	{
		return;
	}

	TArray<FPreviewModule> Resolved;
	const int32 PlannedCount = Draft.PlacedModules.Num() > 0 ? Draft.PlacedModules.Num() : Draft.ModuleIds.Num();
	Resolved.Reserve(PlannedCount);

	FCatalogShipBuildModuleResolver Resolver(Catalog);
	FShipBuildDomainModel DomainModel(Resolver);
	FString BuildDomainError;
	const bool bHasDomainChain = SpaceshipCrew_BuildDomainFromDraftChain(Draft, Resolver, DomainModel, BuildDomainError);

	float CursorX = 0.0f;
	if (Draft.PlacedModules.Num() > 0)
	{
		for (const FShipBuilderDraftConfig::FPlacedModule& Placed : Draft.PlacedModules)
		{
			const UShipModuleDefinition* Def = Catalog.FindModuleById(Placed.ModuleId);
			if (!Def)
			{
				continue;
			}

			FPreviewModule Entry;
			Entry.Def = Def;
			Entry.InstanceId = Placed.InstanceId;
			Entry.YawStep = Placed.YawStep;
			Entry.Center = SpaceshipCrew_ComputeModuleWorldCenter(
				Placed,
				*Def,
				ShipBuilderPreviewActorPrivate::GridStepXY,
				ShipBuilderPreviewActorPrivate::GridStepZ);
			Resolved.Add(Entry);
		}
	}
	else
	{
		for (const FName ModuleId : Draft.ModuleIds)
		{
			const UShipModuleDefinition* Def = Catalog.FindModuleById(ModuleId);
			if (!Def)
			{
				continue;
			}

			FPreviewModule Entry;
			Entry.Def = Def;
			Entry.InstanceId = *FString::Printf(TEXT("Draft%d"), Resolved.Num());
			Entry.Center = FVector(CursorX + Def->Size.X * 0.5f, 0.0f, Def->Size.Z * 0.5f);
			Resolved.Add(Entry);
			CursorX += Def->Size.X + ModuleGap;
		}
	}

	int32 GlobalPanelOrdinal = 0;
	TMap<FName, int32> IndexByInstanceId;
	for (int32 i = 0; i < Resolved.Num(); ++i)
	{
		IndexByInstanceId.Add(Resolved[i].InstanceId, i);
	}
	for (int32 Index = 0; Index < Resolved.Num(); ++Index)
	{
		const UShipModuleDefinition* Def = Resolved[Index].Def;
		if (!Def)
		{
			continue;
		}

		const FVector Size = Def->Size.ComponentMax(FVector(20.0f, 20.0f, 20.0f));
		const bool bIsSelected = !SelectedModuleInstanceId.IsNone()
			&& SelectedModuleInstanceId == Resolved[Index].InstanceId;
		const bool bIsHovered = !HoveredModuleInstanceId.IsNone()
			&& HoveredModuleInstanceId == Resolved[Index].InstanceId;
		const bool bIsDragGhostTarget = bShowDragGhost && DragGhostInstanceId == Resolved[Index].InstanceId;
		const FRotator ModuleYaw(0.0f, static_cast<float>(Resolved[Index].YawStep) * 90.0f, 0.0f);
		const FVector Center = bIsDragGhostTarget ? GetDragGhostWorldCenter(Size) : Resolved[Index].Center;
		const FTransform ModuleTransform(ModuleYaw, Center, FVector::OneVector);
		SpawnModuleEquipment(*Def, ModuleTransform);

		// Ручной override: VisualParts + замена стен с WallSocketName на OpeningMesh при стыковке.
		if (const UShipModuleVisualOverride* VisualOverride = Def->GetVisualOverride())
		{
			if (VisualOverride->VisualParts.Num() > 0)
			{
				const FName CurrentInstanceId = Resolved[Index].InstanceId;
				const FIntVector Cells = Def->GetEffectiveCellSize();
				const FShipBuilderPlacedModule* CurrentPlaced = Draft.PlacedModules.FindByPredicate(
					[CurrentInstanceId](const FShipBuilderPlacedModule& Placed)
					{
						return Placed.InstanceId == CurrentInstanceId;
					});
				const FShipBuilderModuleWorldPlacement CurrentPlacement = CurrentPlaced
					? SpaceshipCrew_BuildModuleWorldPlacement(
						*CurrentPlaced,
						*Def,
						ShipBuilderPreviewActorPrivate::GridStepXY,
						ShipBuilderPreviewActorPrivate::GridStepZ)
					: FShipBuilderModuleWorldPlacement();

				TSet<FName> OpenWallSockets;
				auto AddResolvedConnectionSocket = [&](const FName ConnectionSocketName)
				{
					const FName PanelSocket = CurrentPlaced
						? SpaceshipCrew_ResolvePanelSocketName(
							*Def,
							ConnectionSocketName,
							&CurrentPlacement,
							Resolved[Index].YawStep)
						: ConnectionSocketName;
					OpenWallSockets.Add(PanelSocket);
					OpenWallSockets.Add(ConnectionSocketName);
				};

				auto ShouldCreateOpeningTowardNeighbor = [&](const FName NeighborInstanceId) -> bool
				{
					const FShipBuilderPlacedModule* NeighborPlaced = Draft.PlacedModules.FindByPredicate(
						[NeighborInstanceId](const FShipBuilderPlacedModule& Placed)
						{
							return Placed.InstanceId == NeighborInstanceId;
						});
					if (!NeighborPlaced)
					{
						return true;
					}
					const UShipModuleDefinition* NeighborDef = Catalog.FindModuleById(NeighborPlaced->ModuleId);
					return !NeighborDef || NeighborDef->bHasInterior;
				};

				for (const FShipBuilderDraftConnection& Connection : Draft.Connections)
				{
					const bool bCurrentAsA = Connection.ModuleAInstanceId == CurrentInstanceId;
					const bool bCurrentAsB = Connection.ModuleBInstanceId == CurrentInstanceId;
					if (!bCurrentAsA && !bCurrentAsB)
					{
						continue;
					}
					const FName NeighborInstanceId = bCurrentAsA
						? Connection.ModuleBInstanceId
						: Connection.ModuleAInstanceId;
					if (!ShouldCreateOpeningTowardNeighbor(NeighborInstanceId))
					{
						continue;
					}
					AddResolvedConnectionSocket(bCurrentAsA ? Connection.ModuleASocketName : Connection.ModuleBSocketName);
				}

				if (Draft.Connections.Num() == 0 && bHasDomainChain)
				{
					for (const FShipBuildModuleConnection& Connection : DomainModel.GetConnections())
					{
						const bool bCurrentAsA = Connection.ModuleAInstanceId == CurrentInstanceId;
						const bool bCurrentAsB = Connection.ModuleBInstanceId == CurrentInstanceId;
						if (!bCurrentAsA && !bCurrentAsB)
						{
							continue;
						}
						const FName NeighborInstanceId = bCurrentAsA
							? Connection.ModuleBInstanceId
							: Connection.ModuleAInstanceId;
						if (!ShouldCreateOpeningTowardNeighbor(NeighborInstanceId))
						{
							continue;
						}
						AddResolvedConnectionSocket(bCurrentAsA ? Connection.ModuleASocketName : Connection.ModuleBSocketName);
					}
				}

				if (ShouldForceOpeningForSide(*Def, EShipModuleOpeningSide::Front))
				{
					OpenWallSockets.Add(ShipBuilderPreviewActorPrivate::ForcedOpeningSocketForSide(Cells, EShipModuleOpeningSide::Front));
				}
				if (ShouldForceOpeningForSide(*Def, EShipModuleOpeningSide::Back))
				{
					OpenWallSockets.Add(ShipBuilderPreviewActorPrivate::ForcedOpeningSocketForSide(Cells, EShipModuleOpeningSide::Back));
				}
				if (ShouldForceOpeningForSide(*Def, EShipModuleOpeningSide::Left))
				{
					OpenWallSockets.Add(ShipBuilderPreviewActorPrivate::ForcedOpeningSocketForSide(Cells, EShipModuleOpeningSide::Left));
				}
				if (ShouldForceOpeningForSide(*Def, EShipModuleOpeningSide::Right))
				{
					OpenWallSockets.Add(ShipBuilderPreviewActorPrivate::ForcedOpeningSocketForSide(Cells, EShipModuleOpeningSide::Right));
				}

				auto IsWallSocketOpen = [&](const FName WallSocketName) -> bool
				{
					if (WallSocketName.IsNone())
					{
						return false;
					}
					for (const FName OpenName : OpenWallSockets)
					{
						if (SpaceshipCrew_DoPanelSocketsMatch(WallSocketName, OpenName))
						{
							return true;
						}
					}
					return false;
				};

				for (const FShipModuleVisualPart& Part : VisualOverride->VisualParts)
				{
					const bool bSocketOpen = IsWallSocketOpen(Part.WallSocketName);
					UStaticMesh* PartMesh = nullptr;
					FTransform LocalTransform = Part.RelativeTransform;
					if (bSocketOpen)
					{
						// Открытый сокет: рамка. Створки спавнятся отдельно, один раз на стык.
						PartMesh = Part.OpeningMesh.Get();
						if (Part.bUseOpeningRelativeTransform)
						{
							LocalTransform = Part.OpeningRelativeTransform;
						}
					}
					else
					{
						PartMesh = Part.Mesh.Get();
					}

					if (!PartMesh && !bSocketOpen)
					{
						continue;
					}

					// UE Python иногда сохраняет yaw±90 как pitch → панель «ложится» и соседний
					// модуль выглядит как пол/потолок. Для стен форсим yaw по сокету; пол/потолок — identity.
					const FString Sock = Part.WallSocketName.ToString();
					float YawDeg = 0.0f;
					bool bWallSocket = false;
					if (Sock.StartsWith(TEXT("Front")))
					{
						YawDeg = 180.0f;
						bWallSocket = true;
					}
					else if (Sock.StartsWith(TEXT("Back")))
					{
						YawDeg = 0.0f;
						bWallSocket = true;
					}
					else if (Sock.StartsWith(TEXT("Left")))
					{
						YawDeg = 0.0f;
						bWallSocket = true;
					}
					else if (Sock.StartsWith(TEXT("Right")))
					{
						YawDeg = 180.0f;
						bWallSocket = true;
					}

					{
						const FVector Translation = LocalTransform.GetTranslation();
						const FVector Scale3D = LocalTransform.GetScale3D();
						if (bWallSocket)
						{
							LocalTransform = FTransform(
								FRotator(0.0f, YawDeg, 0.0f),
								Translation,
								Scale3D);
						}
						else
						{
							LocalTransform = FTransform(FRotator::ZeroRotator, Translation, Scale3D);
						}
					}

					// Визуал открытого проёма (рамка) — без коллизии bbox.
					// Коллизия стены с вырезом двери — отдельными боксами ниже.
					// Non-socket: Floor/Ceiling + Shell/cheeks + Glass/Frame/Porthole collide.
					// Collar stays off (convex flange filled the doorway). Shell is open-forward.
					if (PartMesh)
					{
						const FString MeshName = PartMesh->GetName();
						const bool bIsFloorPart = MeshName.Contains(TEXT("Floor"));
						const bool bIsCeilingPart = MeshName.Contains(TEXT("Ceiling"));
						const bool bIsShellPart = MeshName.Contains(TEXT("Shell"));
						const bool bIsCheekPart = MeshName.Contains(TEXT("SideWalls"));
						const bool bIsGlassPart = MeshName.Contains(TEXT("Glass"));
						const bool bIsFramePart = MeshName.Contains(TEXT("Frame"));
						const bool bIsPortholePart = MeshName.Contains(TEXT("Porthole"));
						const bool bEnableOverrideCollision = bWallSocket
							? !bSocketOpen
							: (bIsFloorPart || bIsCeilingPart || bIsShellPart || bIsCheekPart
								|| bIsGlassPart || bIsFramePart || bIsPortholePart);
						UInstancedStaticMeshComponent& OverridePool = bSocketOpen
							? GetOrCreatePool(OpeningMeshPools, PartMesh, TEXT("Opening"), false)
							: GetOrCreatePool(OverrideMeshPools, PartMesh, TEXT("Override"), bEnableOverrideCollision);
						FTransform FinalTransform = LocalTransform * ModuleTransform;
						AddTransformInstance(OverridePool, FinalTransform);
					}

					if (bSocketOpen && bWallSocket && PanelMesh)
					{
						UInstancedStaticMeshComponent& PassageCol = GetOrCreatePool(
							PassageCollisionPools, PanelMesh, TEXT("PassageCol"), true);
						PassageCol.SetVisibility(false);
						PassageCol.SetHiddenInGame(true);
						PassageCol.SetCastShadow(false);

						const bool bNormalAlongX =
							Sock.StartsWith(TEXT("Front")) || Sock.StartsWith(TEXT("Back"));
						const FVector WallLocal = LocalTransform.GetTranslation();
						float OpenWidth = 240.0f;
						float OpenHeight = 260.0f;
						if (!Part.OpeningActorClass.IsNull())
						{
							if (UClass* DoorClass = Part.OpeningActorClass.LoadSynchronous())
							{
								if (const AModuleDoor* DoorDefaults = Cast<AModuleDoor>(DoorClass->GetDefaultObject()))
								{
									OpenWidth = DoorDefaults->PassageHalfExtent.X * 2.0f;
									OpenHeight = DoorDefaults->PassageHalfExtent.Z * 2.0f;
								}
							}
						}
						AddDoorOpeningFrame(
							PassageCol,
							ModuleYaw,
							Center,
							WallLocal,
							PanelThickness,
							ShipBuilderGrid::PanelUnitXY,
							ShipBuilderGrid::PanelUnitZ,
							bNormalAlongX,
							OpenWidth,
							OpenHeight);
					}
				}

				// Для override-модулей тоже показываем hover/selection и сокеты.
				if (bIsSelected || bIsHovered || (bShowDragGhost && DragGhostInstanceId == Resolved[Index].InstanceId))
				{
					UInstancedStaticMeshComponent& SelectionPoolOverride = GetOrCreatePool(SelectionMeshPools, PanelMesh, TEXT("SelectionOverride"));
					UInstancedStaticMeshComponent& SocketPoolOverride = GetOrCreatePool(SocketMarkerPools, PanelMesh, TEXT("SocketMarkerOverride"));
					ConfigureSelectionComponent(SelectionPoolOverride);
					ConfigureSocketMarkerComponent(SocketPoolOverride);

					const float Pad = FMath::Max(0.0f, bIsHovered ? SelectionOutlinePadding * 0.6f : SelectionOutlinePadding);
					const float Thickness = FMath::Clamp(SelectionOutlineThickness, 1.0f, 40.0f);
					if (bIsSelected || bIsHovered)
					{
						AddRotatedSelectionOutline(SelectionPoolOverride, ModuleYaw, Center, Size, Pad, Thickness);
					}
					if (bShowDragGhost && DragGhostInstanceId == Resolved[Index].InstanceId)
					{
						const FVector GhostCenter = GetDragGhostWorldCenter(Size);
						AddRotatedSelectionOutline(SelectionPoolOverride, ModuleYaw, GhostCenter, Size, Pad, Thickness);
					}

					if (bIsHovered || bIsSelected)
					{
						const float Marker = FMath::Clamp(SocketMarkerSize, 8.0f, 64.0f);
						AddEffectiveSocketMarkerInstances(
							*Def,
							ModuleTransform,
							SocketPoolOverride,
							Marker,
							SocketMarkerOffset);
					}
				}
				continue;
			}
		}

		if (!Def->bHasInterior)
		{
			UStaticMesh* SolidMesh = ResolveMeshForType(
				ModuleTypeSolidMeshOverrides,
				SolidModuleMesh ? SolidModuleMesh : PanelMesh,
				Def->ModuleType);
			if (SolidMesh)
			{
				UInstancedStaticMeshComponent& SolidPool = GetOrCreatePool(SolidMeshPools, SolidMesh, TEXT("Solid"));
				AddTransformInstance(SolidPool, FTransform(ModuleYaw, Center, Size / 100.0f));
			}

			if (bIsSelected || bIsHovered || (bShowDragGhost && DragGhostInstanceId == Resolved[Index].InstanceId))
			{
				UInstancedStaticMeshComponent& SelectionPoolSolid = GetOrCreatePool(SelectionMeshPools, PanelMesh, TEXT("SelectionSolid"));
				UInstancedStaticMeshComponent& SocketPoolSolid = GetOrCreatePool(SocketMarkerPools, PanelMesh, TEXT("SocketMarkerSolid"));
				if (bIsSelected || bIsHovered)
				{
					ConfigureSelectionComponent(SelectionPoolSolid);
					ConfigureSocketMarkerComponent(SocketPoolSolid);
					const float Pad = FMath::Max(0.0f, bIsHovered ? SelectionOutlinePadding * 0.6f : SelectionOutlinePadding);
					const float Thickness = FMath::Clamp(SelectionOutlineThickness, 1.0f, 40.0f);
					AddRotatedSelectionOutline(SelectionPoolSolid, ModuleYaw, Center, Size, Pad, Thickness);
					const float Marker = FMath::Clamp(SocketMarkerSize, 8.0f, 64.0f);
					AddEffectiveSocketMarkerInstances(*Def, ModuleTransform, SocketPoolSolid, Marker, SocketMarkerOffset);
				}
				if (bShowDragGhost && DragGhostInstanceId == Resolved[Index].InstanceId)
				{
					ConfigureSelectionComponent(SelectionPoolSolid);
					const float Pad = FMath::Max(0.0f, SelectionOutlinePadding);
					const float Thickness = FMath::Clamp(SelectionOutlineThickness, 1.0f, 40.0f);
					const FVector GhostCenter = GetDragGhostWorldCenter(Size);
					AddRotatedSelectionOutline(SelectionPoolSolid, ModuleYaw, GhostCenter, Size, Pad, Thickness);
				}
			}
			continue;
		}

		const FName CurrentInstanceId = Resolved[Index].InstanceId;
		const FIntVector Cells = Def->GetEffectiveCellSize();
		const FVector Half = Size * 0.5f;
		const float PanelXY = ShipBuilderGrid::PanelUnitXY;
		const float PanelZ = ShipBuilderGrid::PanelUnitZ;

		TSet<FName> ConnectedHorizontalDoorSockets;
		TSet<FName> ConnectedVerticalDoorSockets;
		const FShipBuilderPlacedModule* CurrentPlaced = Draft.PlacedModules.FindByPredicate(
			[CurrentInstanceId](const FShipBuilderPlacedModule& Placed)
			{
				return Placed.InstanceId == CurrentInstanceId;
			});
		const FShipBuilderModuleWorldPlacement CurrentPlacement = CurrentPlaced
			? SpaceshipCrew_BuildModuleWorldPlacement(
				*CurrentPlaced,
				*Def,
				ShipBuilderPreviewActorPrivate::GridStepXY,
				ShipBuilderPreviewActorPrivate::GridStepZ)
			: FShipBuilderModuleWorldPlacement();

		auto AddResolvedConnectionSocket = [&](const FName ConnectionSocketName)
		{
			const FName PanelSocket = CurrentPlaced
				? SpaceshipCrew_ResolvePanelSocketName(
					*Def,
					ConnectionSocketName,
					&CurrentPlacement,
					Resolved[Index].YawStep)
				: ConnectionSocketName;
			if (ShipBuilderPreviewActorPrivate::IsHorizontalDoorwaySocket(*Def, PanelSocket)
				|| ShipBuilderPreviewActorPrivate::IsHorizontalDoorwaySocket(*Def, ConnectionSocketName))
			{
				ConnectedHorizontalDoorSockets.Add(PanelSocket);
				ConnectedHorizontalDoorSockets.Add(ConnectionSocketName);
			}
			else if (ShipBuilderPreviewActorPrivate::IsVerticalDoorwaySocket(*Def, PanelSocket)
				|| ShipBuilderPreviewActorPrivate::IsVerticalDoorwaySocket(*Def, ConnectionSocketName))
			{
				ConnectedVerticalDoorSockets.Add(PanelSocket);
				ConnectedVerticalDoorSockets.Add(ConnectionSocketName);
			}
		};

		auto ShouldCreateOpeningTowardNeighbor = [&](const FName NeighborInstanceId) -> bool
		{
			const FShipBuilderPlacedModule* NeighborPlaced = Draft.PlacedModules.FindByPredicate(
				[NeighborInstanceId](const FShipBuilderPlacedModule& Placed)
				{
					return Placed.InstanceId == NeighborInstanceId;
				});
			if (!NeighborPlaced)
			{
				return true;
			}
			const UShipModuleDefinition* NeighborDef = Catalog.FindModuleById(NeighborPlaced->ModuleId);
			return !NeighborDef || NeighborDef->bHasInterior;
		};

		for (const FShipBuilderDraftConnection& Connection : Draft.Connections)
		{
			const bool bCurrentAsA = Connection.ModuleAInstanceId == CurrentInstanceId;
			const bool bCurrentAsB = Connection.ModuleBInstanceId == CurrentInstanceId;
			if (!bCurrentAsA && !bCurrentAsB)
			{
				continue;
			}
			const FName NeighborInstanceId = bCurrentAsA
				? Connection.ModuleBInstanceId
				: Connection.ModuleAInstanceId;
			if (!ShouldCreateOpeningTowardNeighbor(NeighborInstanceId))
			{
				continue;
			}
			AddResolvedConnectionSocket(bCurrentAsA ? Connection.ModuleASocketName : Connection.ModuleBSocketName);
		}

		if (Draft.Connections.Num() == 0 && bHasDomainChain)
		{
			for (const FShipBuildModuleConnection& Connection : DomainModel.GetConnections())
			{
				const bool bCurrentAsA = Connection.ModuleAInstanceId == CurrentInstanceId;
				const bool bCurrentAsB = Connection.ModuleBInstanceId == CurrentInstanceId;
				if (!bCurrentAsA && !bCurrentAsB)
				{
					continue;
				}
				const FName NeighborInstanceId = bCurrentAsA
					? Connection.ModuleBInstanceId
					: Connection.ModuleAInstanceId;
				if (!ShouldCreateOpeningTowardNeighbor(NeighborInstanceId))
				{
					continue;
				}
				AddResolvedConnectionSocket(bCurrentAsA ? Connection.ModuleASocketName : Connection.ModuleBSocketName);
			}
		}

		TSet<FName> ForcedOpeningSockets;
		if (ShouldForceOpeningForSide(*Def, EShipModuleOpeningSide::Front))
		{
			ForcedOpeningSockets.Add(ShipBuilderPreviewActorPrivate::ForcedOpeningSocketForSide(Cells, EShipModuleOpeningSide::Front));
		}
		if (ShouldForceOpeningForSide(*Def, EShipModuleOpeningSide::Back))
		{
			ForcedOpeningSockets.Add(ShipBuilderPreviewActorPrivate::ForcedOpeningSocketForSide(Cells, EShipModuleOpeningSide::Back));
		}
		if (ShouldForceOpeningForSide(*Def, EShipModuleOpeningSide::Left))
		{
			ForcedOpeningSockets.Add(ShipBuilderPreviewActorPrivate::ForcedOpeningSocketForSide(Cells, EShipModuleOpeningSide::Left));
		}
		if (ShouldForceOpeningForSide(*Def, EShipModuleOpeningSide::Right))
		{
			ForcedOpeningSockets.Add(ShipBuilderPreviewActorPrivate::ForcedOpeningSocketForSide(Cells, EShipModuleOpeningSide::Right));
		}

		const float X = Size.X;
		const float Y = Size.Y;
		const float Z = Size.Z;
		const float T = FMath::Clamp(PanelThickness, 2.0f, FMath::Min3(X, Y, Z) * 0.25f);

		UStaticMesh* SelectedPanelMesh = ResolveMeshForType(ModuleTypePanelMeshOverrides, PanelMesh, Def->ModuleType);
		if (!SelectedPanelMesh)
		{
			continue;
		}
		UStaticMesh* SelectedDamagedMesh = DamagedPanelMesh.Get() ? DamagedPanelMesh.Get() : SelectedPanelMesh;
		UStaticMesh* SelectedFrameMesh = DoorFrameMesh.Get() ? DoorFrameMesh.Get() : SelectedPanelMesh;

		UInstancedStaticMeshComponent& PanelPool = GetOrCreatePool(PanelMeshPools, SelectedPanelMesh, TEXT("Panel"));
		UInstancedStaticMeshComponent* DamagedPool = SelectedDamagedMesh
			? &GetOrCreatePool(DamagedPanelMeshPools, SelectedDamagedMesh, TEXT("Damaged"))
			: nullptr;
		UInstancedStaticMeshComponent& FramePool = GetOrCreatePool(
			DoorFrameMeshPools, SelectedFrameMesh, TEXT("DoorFrame"), true);
		UInstancedStaticMeshComponent& SelectionPool = GetOrCreatePool(SelectionMeshPools, SelectedFrameMesh, TEXT("Selection"));
		UInstancedStaticMeshComponent& SocketPool = GetOrCreatePool(SocketMarkerPools, SelectedFrameMesh, TEXT("SocketMarker"));

		if (bIsSelected || bIsHovered)
		{
			ConfigureSelectionComponent(SelectionPool);
			const float Pad = FMath::Max(0.0f, bIsHovered ? SelectionOutlinePadding * 0.6f : SelectionOutlinePadding);
			const float Thickness = FMath::Clamp(SelectionOutlineThickness, 1.0f, 40.0f);
			AddRotatedSelectionOutline(SelectionPool, ModuleYaw, Center, Size, Pad, Thickness);
		}

		if (bIsHovered || bIsSelected)
		{
			ConfigureSocketMarkerComponent(SocketPool);
			const float Marker = FMath::Clamp(SocketMarkerSize, 8.0f, 64.0f);
			AddEffectiveSocketMarkerInstances(
				*Def,
				ModuleTransform,
				SocketPool,
				Marker,
				SocketMarkerOffset);
		}

		if (bShowDragGhost && DragGhostInstanceId == Resolved[Index].InstanceId)
		{
			const float Pad = FMath::Max(0.0f, SelectionOutlinePadding);
			const float Thickness = FMath::Clamp(SelectionOutlineThickness, 1.0f, 40.0f);
			const FVector GhostCenter = GetDragGhostWorldCenter(Size);

			ConfigureSelectionComponent(SelectionPool);
			AddRotatedSelectionOutline(SelectionPool, ModuleYaw, GhostCenter, Size, Pad, Thickness);
		}

		auto AddOrientedShellPanel = [&](const FVector& LocalCenter, const FVector& PanelSize)
		{
			const bool bUseDamaged = bPreviewDamage
				&& DamageEveryNthPanel > 1
				&& DamagedPool != nullptr
				&& ((GlobalPanelOrdinal + 1) % DamageEveryNthPanel == 0);
			const FTransform PanelTransform(
				ModuleYaw,
				Center + ModuleYaw.RotateVector(LocalCenter),
				PanelSize / 100.0f);
			AddTransformInstance(bUseDamaged ? *DamagedPool : PanelPool, PanelTransform);
			++GlobalPanelOrdinal;
		};

		auto PanelSolidCenter = [&](const TCHAR* Face, const int32 IX, const int32 IY, const int32 IZ) -> FVector
		{
			const float Px = -Half.X + (static_cast<float>(IX) + 0.5f) * PanelXY;
			const float Py = -Half.Y + (static_cast<float>(IY) + 0.5f) * PanelXY;
			const float Pz = -Half.Z + (static_cast<float>(IZ) + 0.5f) * PanelZ;
			if (FCString::Strcmp(Face, TEXT("Back")) == 0)
			{
				return FVector(-Half.X + T * 0.5f, Py, Pz);
			}
			if (FCString::Strcmp(Face, TEXT("Front")) == 0)
			{
				return FVector(Half.X - T * 0.5f, Py, Pz);
			}
			if (FCString::Strcmp(Face, TEXT("Left")) == 0)
			{
				return FVector(Px, -Half.Y + T * 0.5f, Pz);
			}
			if (FCString::Strcmp(Face, TEXT("Right")) == 0)
			{
				return FVector(Px, Half.Y - T * 0.5f, Pz);
			}
			if (FCString::Strcmp(Face, TEXT("Bottom")) == 0)
			{
				return FVector(Px, Py, -Half.Z + T * 0.5f);
			}
			return FVector(Px, Py, Half.Z - T * 0.5f);
		};

		auto ShouldOpenPanel = [&](const FName PanelSocketName) -> bool
		{
			if (ForcedOpeningSockets.Contains(PanelSocketName))
			{
				return true;
			}
			for (const FName Connected : ConnectedHorizontalDoorSockets)
			{
				if (SpaceshipCrew_DoPanelSocketsMatch(PanelSocketName, Connected))
				{
					return true;
				}
			}
			for (const FName Connected : ConnectedVerticalDoorSockets)
			{
				if (SpaceshipCrew_DoPanelSocketsMatch(PanelSocketName, Connected))
				{
					return true;
				}
			}
			return false;
		};

		auto TryAddVerticalWallPanel = [&](
			const TCHAR* Face,
			const int32 IX,
			const int32 IY,
			const int32 IZ,
			const bool bNormalAlongX)
		{
			const FName SocketName = ShipBuilderPreviewActorPrivate::MakePanelSocketName(Face, IX, IY, IZ);
			if (ShouldOpenPanel(SocketName))
			{
				FVector FrameCenter = PanelSolidCenter(Face, IX, IY, IZ);
				FVector SocketLoc = FVector::ZeroVector;
				if (ShipBuilderPreviewActorPrivate::FindSocketRelativeLocation(*Def, SocketName, SocketLoc))
				{
					FrameCenter = ShipBuilderPreviewActorPrivate::DoorFrameCenterOnWallPlane(SocketLoc, Half, T);
				}
				AddDoorOpeningFrame(FramePool, ModuleYaw, Center, FrameCenter, T, PanelXY, PanelZ, bNormalAlongX);
				return;
			}

			const FVector PanelSize = bNormalAlongX ? FVector(T, PanelXY, PanelZ) : FVector(PanelXY, T, PanelZ);
			AddOrientedShellPanel(PanelSolidCenter(Face, IX, IY, IZ), PanelSize);
		};

		auto TryAddHorizontalDeckPanel = [&](const TCHAR* Face, const int32 IX, const int32 IY, const int32 IZ)
		{
			const FName SocketName = ShipBuilderPreviewActorPrivate::MakePanelSocketName(Face, IX, IY, IZ);
			const FVector PanelCenter = PanelSolidCenter(Face, IX, IY, IZ);
			if (ShouldOpenPanel(SocketName)
				&& ShipBuilderPreviewActorPrivate::IsVerticalDoorwaySocket(*Def, SocketName))
			{
				AddPanelHatchFrame(FramePool, ModuleYaw, Center, PanelCenter, T, PanelXY);
				return;
			}
			AddOrientedShellPanel(PanelCenter, FVector(PanelXY, PanelXY, T));
		};

		for (int32 IX = 0; IX < Cells.X; ++IX)
		{
			for (int32 IY = 0; IY < Cells.Y; ++IY)
			{
				TryAddHorizontalDeckPanel(TEXT("Bottom"), IX, IY, 0);
				TryAddHorizontalDeckPanel(TEXT("Top"), IX, IY, Cells.Z - 1);
			}
		}

		for (int32 IY = 0; IY < Cells.Y; ++IY)
		{
			for (int32 IZ = 0; IZ < Cells.Z; ++IZ)
			{
				TryAddVerticalWallPanel(TEXT("Back"), 0, IY, IZ, true);
				TryAddVerticalWallPanel(TEXT("Front"), Cells.X - 1, IY, IZ, true);
			}
		}

		for (int32 IX = 0; IX < Cells.X; ++IX)
		{
			for (int32 IZ = 0; IZ < Cells.Z; ++IZ)
			{
				TryAddVerticalWallPanel(TEXT("Left"), IX, 0, IZ, false);
				TryAddVerticalWallPanel(TEXT("Right"), IX, Cells.Y - 1, IZ, false);
			}
		}
	}

	SpawnConnectedDoors(Draft, Catalog, Resolved);
}

void AShipBuilderModulePreviewActor::SpawnConnectedDoors(
	const FShipBuilderDraftConfig& Draft,
	const UShipModuleCatalog& Catalog,
	const TArray<FPreviewModule>& Modules)
{
	UWorld* World = GetWorld();
	if (!World || Modules.Num() == 0)
	{
		return;
	}

	const auto FindModule = [&Modules](const FName InstanceId) -> const FPreviewModule*
	{
		return Modules.FindByPredicate(
			[InstanceId](const FPreviewModule& Module)
			{
				return Module.InstanceId == InstanceId;
			});
	};

	const auto FindDoorPart = [](const UShipModuleDefinition& Def, const FName SocketName) -> const FShipModuleVisualPart*
	{
		const UShipModuleVisualOverride* Visual = Def.GetVisualOverride();
		if (!Visual || SocketName.IsNone())
		{
			return nullptr;
		}
		const FShipModuleVisualPart* Fallback = nullptr;
		for (const FShipModuleVisualPart& Part : Visual->VisualParts)
		{
			if (Part.WallSocketName.IsNone()
				|| !SpaceshipCrew_DoPanelSocketsMatch(Part.WallSocketName, SocketName))
			{
				continue;
			}
			if (!Fallback)
			{
				Fallback = &Part;
			}
			if (!Part.OpeningActorClass.IsNull())
			{
				return &Part;
			}
		}
		return Fallback;
	};

	const auto LoadDoorClass = [](const FShipModuleVisualPart* Part) -> UClass*
	{
		if (!Part || Part->OpeningActorClass.IsNull())
		{
			return nullptr;
		}
		UClass* Class = Part->OpeningActorClass.LoadSynchronous();
		if (!Class || !Class->IsChildOf(AModuleDoor::StaticClass()))
		{
			return nullptr;
		}
		return Class;
	};

	const auto SocketKey = [](const FName InstanceId, const FName SocketName)
	{
		return InstanceId.ToString() + TEXT("|") + SocketName.ToString();
	};

	const auto InwardLocalForSocket = [](const FName SocketName) -> FVector
	{
		const FString Sock = SocketName.ToString();
		if (Sock.StartsWith(TEXT("Front")))
		{
			return FVector(-1.0f, 0.0f, 0.0f);
		}
		if (Sock.StartsWith(TEXT("Back")))
		{
			return FVector(1.0f, 0.0f, 0.0f);
		}
		if (Sock.StartsWith(TEXT("Left")))
		{
			return FVector(0.0f, 1.0f, 0.0f);
		}
		if (Sock.StartsWith(TEXT("Right")))
		{
			return FVector(0.0f, -1.0f, 0.0f);
		}
		return FVector::ZeroVector;
	};

	const auto SpawnDoor = [&](
		UClass* DoorClass,
		const FPreviewModule& OwnerModule,
		const FShipModuleVisualPart& Part,
		const FPreviewModule* NeighborModule,
		const FShipModuleVisualPart* NeighborPart)
	{
		if (!DoorClass || !OwnerModule.Def)
		{
			return;
		}
		const FVector InwardLocal = InwardLocalForSocket(Part.WallSocketName);
		if (InwardLocal.IsNearlyZero())
		{
			return;
		}

		const FRotator ModuleYaw(0.0f, static_cast<float>(OwnerModule.YawStep) * 90.0f, 0.0f);
		const FTransform ModuleTransform(ModuleYaw, OwnerModule.Center, FVector::OneVector);
		const FVector InwardWorld = ModuleTransform.GetRotation().RotateVector(InwardLocal).GetSafeNormal();
		const FVector SlideWorld = FVector::CrossProduct(InwardWorld, FVector::UpVector).GetSafeNormal();
		if (SlideWorld.IsNearlyZero())
		{
			return;
		}

		const AModuleDoor* Defaults = Cast<AModuleDoor>(DoorClass->GetDefaultObject());
		const FVector OpeningOffset = Defaults ? Defaults->OpeningCenterOffset : FVector::ZeroVector;
		const FVector WorldPos = ModuleTransform.TransformPosition(
			Part.RelativeTransform.GetTranslation() + OpeningOffset);
		const FQuat Rotation = FRotationMatrix::MakeFromXY(SlideWorld, InwardWorld).ToQuat();
		const FTransform DoorTransform(Rotation, WorldPos, FVector::OneVector);

		// Стена 20 см, пластина панели 10 см. Центр панели — сразу за внутренней гранью своей стены.
		constexpr float WallHalfThickness = 10.0f;
		constexpr float PanelHalfThickness = 5.0f;
		constexpr float FaceGap = 0.5f;
		const float Proud = WallHalfThickness + PanelHalfThickness + FaceGap;
		float NegativeY = -Proud;
		if (NeighborModule && NeighborModule->Def && NeighborPart)
		{
			const FRotator NeighborYaw(0.0f, static_cast<float>(NeighborModule->YawStep) * 90.0f, 0.0f);
			const FTransform NeighborTransform(NeighborYaw, NeighborModule->Center, FVector::OneVector);
			const FVector NeighborWallWorld = NeighborTransform.TransformPosition(
				NeighborPart->RelativeTransform.GetTranslation());
			const float NeighborCenterY = FVector::DotProduct(NeighborWallWorld - WorldPos, InwardWorld);
			NegativeY = NeighborCenterY - Proud;
		}

		AModuleDoor* Door = World->SpawnActorDeferred<AModuleDoor>(
			DoorClass,
			DoorTransform,
			this,
			nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Door)
		{
			return;
		}
		Door->SetPanelSides(true, true);
		Door->SetPanelOffsets(Proud, NegativeY);
		if (NeighborModule)
		{
			const bool bAirtight = Part.bAirtightWhenClosed
				&& Part.OpeningKind == EShipModuleWallOpeningKind::SlidingDoor;
			Door->SetOxygenConnection(
				OwnerModule.InstanceId,
				NeighborModule->InstanceId,
				bAirtight,
				Part.bAffectsOxygenVolume);
		}
		Door->FinishSpawning(DoorTransform);
		Door->EnsureInitialized();
		Door->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
		SpawnedDoors.Add(Door);
	};

	TSet<FString> CoveredSockets;
	const auto ConsumeConnection = [&](
		const FName InstanceA,
		const FName SocketA,
		const FName InstanceB,
		const FName SocketB)
	{
		const FPreviewModule* ModA = FindModule(InstanceA);
		const FPreviewModule* ModB = FindModule(InstanceB);
		if (!ModA || !ModB || !ModA->Def || !ModB->Def)
		{
			return;
		}
		if (!ModA->Def->bHasInterior || !ModB->Def->bHasInterior)
		{
			return;
		}

		CoveredSockets.Add(SocketKey(InstanceA, SocketA));
		CoveredSockets.Add(SocketKey(InstanceB, SocketB));

		const FShipModuleVisualPart* PartA = FindDoorPart(*ModA->Def, SocketA);
		const FShipModuleVisualPart* PartB = FindDoorPart(*ModB->Def, SocketB);
		UClass* ClassA = LoadDoorClass(PartA);
		UClass* ClassB = LoadDoorClass(PartB);
		const bool bPreferA = ClassA && (!ClassB || ModA->InstanceId.LexicalLess(ModB->InstanceId));
		UClass* DoorClass = bPreferA ? ClassA : ClassB;
		const FShipModuleVisualPart* Part = bPreferA ? PartA : PartB;
		const FPreviewModule* Owner = bPreferA ? ModA : ModB;
		if (!DoorClass || !Part || !Owner)
		{
			return;
		}
		const FPreviewModule* Neighbor = bPreferA ? ModB : ModA;
		const FShipModuleVisualPart* NeighborPart = bPreferA ? PartB : PartA;
		SpawnDoor(DoorClass, *Owner, *Part, Neighbor, NeighborPart);
	};

	if (Draft.Connections.Num() > 0)
	{
		for (const FShipBuilderDraftConnection& Connection : Draft.Connections)
		{
			ConsumeConnection(
				Connection.ModuleAInstanceId,
				Connection.ModuleASocketName,
				Connection.ModuleBInstanceId,
				Connection.ModuleBSocketName);
		}
	}
	else
	{
		FCatalogShipBuildModuleResolver Resolver(Catalog);
		FShipBuildDomainModel DomainModel(Resolver);
		FString DomainError;
		if (SpaceshipCrew_BuildDomainFromDraftChain(Draft, Resolver, DomainModel, DomainError))
		{
			for (const FShipBuildModuleConnection& Connection : DomainModel.GetConnections())
			{
				ConsumeConnection(
					Connection.ModuleAInstanceId,
					Connection.ModuleASocketName,
					Connection.ModuleBInstanceId,
					Connection.ModuleBSocketName);
			}
		}
	}

	for (const FPreviewModule& Module : Modules)
	{
		if (!Module.Def || Module.Def->ForcedOpeningSide == EShipModuleOpeningSide::None)
		{
			continue;
		}
		if (!ShouldForceOpeningForSide(*Module.Def, Module.Def->ForcedOpeningSide))
		{
			continue;
		}
		const FName SocketName = ShipBuilderPreviewActorPrivate::ForcedOpeningSocketForSide(
			Module.Def->GetEffectiveCellSize(),
			Module.Def->ForcedOpeningSide);
		if (SocketName.IsNone() || CoveredSockets.Contains(SocketKey(Module.InstanceId, SocketName)))
		{
			continue;
		}
		const FShipModuleVisualPart* Part = FindDoorPart(*Module.Def, SocketName);
		UClass* DoorClass = LoadDoorClass(Part);
		if (!DoorClass || !Part)
		{
			continue;
		}
		SpawnDoor(DoorClass, Module, *Part, nullptr, nullptr);
	}
}

