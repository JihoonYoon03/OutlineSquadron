#include "Ship/OSShipBuilderPlayerController.h"

#include "Components/ArrowComponent.h"
#include "Components/InputComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/OSLog.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Ship/OSModuleActor.h"
#include "Ship/OSModuleDataAsset.h"
#include "Ship/OSShipBuilder.h"
#include "Ship/OSShipBuilderPawn.h"

AOSShipBuilderPlayerController::AOSShipBuilderPlayerController()
{
	// NOTE: APlayerController MUST keep PrimaryActorTick enabled so UE invokes PlayerTick -> ProcessPlayerInput.
	PrimaryActorTick.bCanEverTick = true;
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
}

FString AOSShipBuilderPlayerController::GetCategoryDisplayName(EOSModuleCategory Category)
{
	switch (Category)
	{
	case EOSModuleCategory::Interior:  return TEXT("Cockpit / Interior");
	case EOSModuleCategory::Generator: return TEXT("Generator");
	case EOSModuleCategory::Thruster:  return TEXT("Thruster");
	case EOSModuleCategory::Weapon:    return TEXT("Weapon");
	case EOSModuleCategory::Armor:     return TEXT("Armor");
	case EOSModuleCategory::Storage:   return TEXT("Storage");
	case EOSModuleCategory::Utility:   return TEXT("Utility");
	case EOSModuleCategory::Docking:   return TEXT("Docking");
	default:                           return TEXT("Other");
	}
}

void AOSShipBuilderPlayerController::BeginPlay()
{
	Super::BeginPlay();

	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;

	if (PlayerCameraManager)
	{
		PlayerCameraManager->ViewPitchMin = -85.0f;
		PlayerCameraManager->ViewPitchMax = 85.0f;
	}

	BuilderPawn = Cast<AOSShipBuilderPawn>(GetPawn());
	ResolveShipBuilder();
	RefreshCatalogIds();
	CreateGhostPreview();

	if (BuilderPawn && ShipBuilder)
	{
		const FVector BuilderLoc = ShipBuilder->GetActorLocation();
		const FVector InitialCamLoc = BuilderLoc + FVector(-950.0f, -650.0f, 450.0f);
		const FRotator InitialRot = BuilderPawn->PlaceAndLookAt(InitialCamLoc, BuilderLoc);
		SetControlRotation(InitialRot);
	}

	SetStatusMessage(TEXT("Ready | Space/C: Up/Down | MMB: Pick | Ctrl+Z/X: Undo/Redo | M: Mirror | Del: Clear"));
}

void AOSShipBuilderPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GhostActor)
	{
		GhostActor->Destroy();
		GhostActor = nullptr;
	}

	if (MirrorGhostActor)
	{
		MirrorGhostActor->Destroy();
		MirrorGhostActor = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void AOSShipBuilderPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (!InputComponent)
	{
		return;
	}

	InputComponent->BindAxisKey(EKeys::MouseX, this, &AOSShipBuilderPlayerController::HandleLookYaw);
	InputComponent->BindAxisKey(EKeys::MouseY, this, &AOSShipBuilderPlayerController::HandleLookPitch);

	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleLeftClick);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleRightClick);
	InputComponent->BindKey(EKeys::MiddleMouseButton, IE_Pressed, this, &AOSShipBuilderPlayerController::PickHoveredModule);

	// Wheel Down = Clockwise (+90 deg), Wheel Up = Counter-Clockwise (-90 deg)
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleRotateClockwise);
	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleRotateCounterClockwise);

	// Q Hold = Warframe-style 2-level radial quick-slot palette
	InputComponent->BindKey(EKeys::Q, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleRadialHoldPressed);
	InputComponent->BindKey(EKeys::Q, IE_Released, this, &AOSShipBuilderPlayerController::HandleRadialHoldReleased);

	// E = Ship module inventory hook (full UMG integrated in lobby/inventory milestone)
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &AOSShipBuilderPlayerController::ToggleModuleInventory);

	// M = Build-space center (Y=0) mirror mode toggle
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &AOSShipBuilderPlayerController::ToggleMirrorMode);

	// Arrow Keys = Shift entire ship 1 grid cell forward/backward/left/right
	InputComponent->BindKey(EKeys::Up, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleShiftForward);
	InputComponent->BindKey(EKeys::Down, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleShiftBackward);
	InputComponent->BindKey(EKeys::Left, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleShiftLeft);
	InputComponent->BindKey(EKeys::Right, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleShiftRight);

	// . (Period) = Center entire ship bounding box on hangar origin (0, 0)
	InputComponent->BindKey(EKeys::Period, IE_Pressed, this, &AOSShipBuilderPlayerController::CenterShipInHangar);

	// Ctrl + Z = Undo, Ctrl + X = Redo
	InputComponent->BindKey(EKeys::Z, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleUndoKey);
	InputComponent->BindKey(EKeys::X, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleRedoKey);

	// Delete = Clear all modules (opens confirmation modal)
	InputComponent->BindKey(EKeys::Delete, IE_Pressed, this, &AOSShipBuilderPlayerController::RequestClearAllModules);

	// Optional keyboard confirm/cancel while Clear Confirmation dialog is open
	InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleDialogConfirmKey);
	InputComponent->BindKey(EKeys::Y, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleDialogConfirmKey);
	InputComponent->BindKey(EKeys::N, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleDialogCancelKey);

	// Number keys 1-8 kept as optional fast fallback shortcuts
	InputComponent->BindKey(EKeys::One, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleSelectSlot<0>);
	InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleSelectSlot<1>);
	InputComponent->BindKey(EKeys::Three, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleSelectSlot<2>);
	InputComponent->BindKey(EKeys::Four, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleSelectSlot<3>);
	InputComponent->BindKey(EKeys::Five, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleSelectSlot<4>);
	InputComponent->BindKey(EKeys::Six, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleSelectSlot<5>);
	InputComponent->BindKey(EKeys::Seven, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleSelectSlot<6>);
	InputComponent->BindKey(EKeys::Eight, IE_Pressed, this, &AOSShipBuilderPlayerController::HandleSelectSlot<7>);
}

void AOSShipBuilderPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	if (!BuilderPawn)
	{
		BuilderPawn = Cast<AOSShipBuilderPawn>(GetPawn());
	}

	if (CatalogModuleIds.Num() == 0 && ShipBuilder)
	{
		RefreshCatalogIds();
	}

	if (IsClearConfirmOpen())
	{
		ActiveHistoryRepeatDir = 0;
		UpdateClearConfirmHover();
		HideAllGhosts();
		return;
	}

	if (IsRadialMenuOpen())
	{
		ActiveHistoryRepeatDir = 0;
		// Safety guard in case Q release happened while viewport focus was lost
		if (!IsInputKeyDown(EKeys::Q))
		{
			CloseRadialMenu(true);
			return;
		}

		UpdateRadialHoverSelection();
		HideAllGhosts();
		return;
	}

	UpdateHistoryKeyRepeat(DeltaTime);
	UpdateFreeFlyCamera(DeltaTime);
	UpdateCrosshairAndGhostPreview();
	if (bMirrorMode)
	{
		DrawMirrorPlaneGuide();
	}
}

void AOSShipBuilderPlayerController::ResolveShipBuilder()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AOSShipBuilder> It(World); It; ++It)
	{
		ShipBuilder = *It;
		break;
	}

	if (!ShipBuilder)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ShipBuilder = World->SpawnActor<AOSShipBuilder>(AOSShipBuilder::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
		UE_LOG(LogOSShip, Log, TEXT("Spawned default AOSShipBuilder at origin."));
	}
}

void AOSShipBuilderPlayerController::RefreshCatalogIds()
{
	CatalogModuleIds.Reset();
	if (ShipBuilder)
	{
		ShipBuilder->GetRegisteredModuleIds(CatalogModuleIds);
	}

	if (CatalogModuleIds.Num() == 0)
	{
		SelectedModuleIndex = INDEX_NONE;
	}
	else
	{
		SelectedModuleIndex = FMath::Clamp(SelectedModuleIndex, 0, CatalogModuleIds.Num() - 1);
	}
}

void AOSShipBuilderPlayerController::CreateGhostPreview()
{
	UWorld* World = GetWorld();
	if (!World || GhostActor)
	{
		return;
	}

	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	auto SpawnGhostPair = [World, BaseMat](
		const TCHAR* NamePrefix,
		TObjectPtr<AActor>& OutActor,
		TObjectPtr<USceneComponent>& OutRoot,
		TObjectPtr<UStaticMeshComponent>& OutMesh,
		TObjectPtr<UArrowComponent>& OutArrow,
		TObjectPtr<UMaterialInstanceDynamic>& OutDynMat)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		OutActor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
		if (!OutActor)
		{
			return;
		}

		// Dedicated USceneComponent root prevents Mesh->SetRelativeLocation(Zero/Offset) from overwriting Actor world position.
		OutRoot = NewObject<USceneComponent>(OutActor, *FString::Printf(TEXT("%sRoot"), NamePrefix));
		OutRoot->RegisterComponent();
		OutActor->SetRootComponent(OutRoot);

		OutMesh = NewObject<UStaticMeshComponent>(OutActor, *FString::Printf(TEXT("%sMesh"), NamePrefix));
		OutMesh->SetupAttachment(OutRoot);
		OutMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OutMesh->SetCastShadow(false);
		OutMesh->RegisterComponent();

		OutArrow = NewObject<UArrowComponent>(OutActor, *FString::Printf(TEXT("%sThrustArrow"), NamePrefix));
		OutArrow->SetupAttachment(OutMesh);
		OutArrow->ArrowSize = 2.0f;
		OutArrow->ArrowLength = 120.0f;
		OutArrow->SetHiddenInGame(true);
		OutArrow->SetVisibility(false);
		OutArrow->RegisterComponent();

		if (BaseMat)
		{
			OutDynMat = UMaterialInstanceDynamic::Create(BaseMat, OutActor);
		}

		OutActor->SetActorHiddenInGame(true);
	};

	SpawnGhostPair(TEXT("Ghost"), GhostActor, GhostRoot, GhostMeshComponent, GhostThrustArrow, GhostDynamicMaterial);
	SpawnGhostPair(TEXT("MirrorGhost"), MirrorGhostActor, MirrorGhostRoot, MirrorGhostMeshComponent, MirrorGhostThrustArrow, MirrorGhostDynamicMaterial);
}

void AOSShipBuilderPlayerController::HideAllGhosts()
{
	if (GhostActor)
	{
		GhostActor->SetActorHiddenInGame(true);
	}
	if (MirrorGhostActor)
	{
		MirrorGhostActor->SetActorHiddenInGame(true);
	}
}

void AOSShipBuilderPlayerController::UpdateGhostActorVisual(
	AActor* TargetActor,
	UStaticMeshComponent* MeshComp,
	UArrowComponent* ArrowComp,
	UMaterialInstanceDynamic* DynMat,
	const UOSModuleDataAsset* ModuleData,
	const FIntVector& GridOrigin,
	uint8 YawSteps,
	bool bPlaceable,
	bool bIsMirrorGhost)
{
	if (!TargetActor || !MeshComp || !ShipBuilder || !ModuleData)
	{
		return;
	}

	const uint8 NormalizedYaw = static_cast<uint8>(YawSteps & 3);
	const FIntVector RotatedSize = ModuleData->GetRotatedGridSize(NormalizedYaw);
	const FVector WorldCenter = ShipBuilder->GridToWorldCenter(GridOrigin, RotatedSize);
	const FRotator LocalYawRot(0.0f, static_cast<float>(NormalizedYaw) * 90.0f, 0.0f);
	const FQuat WorldRot = ShipBuilder->GetActorQuat() * LocalYawRot.Quaternion();

	TargetActor->SetActorLocationAndRotation(WorldCenter, WorldRot);
	TargetActor->SetActorHiddenInGame(false);

	const float CellSize = ShipBuilder->GetGridCellSize();

	if (ModuleData->ModuleMesh)
	{
		MeshComp->SetStaticMesh(ModuleData->ModuleMesh);
		MeshComp->SetRelativeLocation(ModuleData->MeshVisualOffset);
		MeshComp->SetRelativeScale3D(ModuleData->MeshVisualScale * 1.01f);
	}
	else if (UStaticMesh* FallbackCube = ShipBuilder->GetFallbackCubeMesh())
	{
		MeshComp->SetStaticMesh(FallbackCube);
		MeshComp->SetRelativeLocation(FVector::ZeroVector);
		const float UnitScale = (CellSize / 100.0f) * 0.96f;
		MeshComp->SetRelativeScale3D(FVector(
			FMath::Max(1, ModuleData->GridSize.X) * UnitScale,
			FMath::Max(1, ModuleData->GridSize.Y) * UnitScale,
			FMath::Max(1, ModuleData->GridSize.Z) * UnitScale));
	}

	if (DynMat)
	{
		FLinearColor PreviewColor;
		if (!bPlaceable)
		{
			PreviewColor = FLinearColor(0.95f, 0.16f, 0.16f, 1.0f);
		}
		else if (bIsMirrorGhost)
		{
			PreviewColor = FLinearColor(0.15f, 0.85f, 0.98f, 1.0f);
		}
		else
		{
			PreviewColor = FLinearColor(0.15f, 0.92f, 0.35f, 1.0f);
		}
		DynMat->SetVectorParameterValue(TEXT("Color"), PreviewColor);
		MeshComp->SetMaterial(0, DynMat);
	}

	if (ArrowComp)
	{
		const bool bShowArrow = (ModuleData->Category == EOSModuleCategory::Thruster) && !ModuleData->LocalThrustDirection.IsNearlyZero();
		ArrowComp->SetHiddenInGame(!bShowArrow);
		ArrowComp->SetVisibility(bShowArrow);
		if (bShowArrow)
		{
			ArrowComp->SetRelativeRotation(ModuleData->LocalThrustDirection.Rotation());
		}
	}

	// Draw crisp wireframe footprint outline so exact snap target is unmistakable in 3D space.
	if (UWorld* World = GetWorld())
	{
		const FVector BoxExtent(
			RotatedSize.X * CellSize * 0.5f,
			RotatedSize.Y * CellSize * 0.5f,
			RotatedSize.Z * CellSize * 0.5f);
		const FColor OutlineColor = !bPlaceable
			? FColor(255, 64, 64)
			: (bIsMirrorGhost ? FColor(64, 225, 255) : FColor(72, 255, 118));
		DrawDebugBox(World, WorldCenter, BoxExtent, ShipBuilder->GetActorQuat(), OutlineColor, false, -1.0f, 0, 3.0f);
	}
}

void AOSShipBuilderPlayerController::DrawMirrorPlaneGuide() const
{
	UWorld* World = GetWorld();
	if (!World || !ShipBuilder)
	{
		return;
	}

	const float CellSize = ShipBuilder->GetGridCellSize();
	const int32 Extent = ShipBuilder->GetMaxGridExtent();
	const float CenterY = 0.5f * CellSize; // Visual center of Y=0 spine column
	const float MinX = -Extent * CellSize;
	const float MaxX = (Extent + 1) * CellSize;
	const float FloorZ = 0.0f;
	const float GuideZ = bHasHoverTarget ? (PreviewGridOrigin.Z + 0.5f) * CellSize : (0.5f * CellSize);
	const float TopZ = 4.0f * CellSize;

	const FTransform& BuilderXf = ShipBuilder->GetActorTransform();
	const FColor AxisColor(64, 225, 255);
	const FColor PostColor(45, 165, 210);

	// Horizontal center spine lines along Y=0 plane
	DrawDebugLine(
		World,
		BuilderXf.TransformPosition(FVector(MinX, CenterY, FloorZ)),
		BuilderXf.TransformPosition(FVector(MaxX, CenterY, FloorZ)),
		AxisColor, false, -1.0f, 0, 3.5f);

	DrawDebugLine(
		World,
		BuilderXf.TransformPosition(FVector(MinX, CenterY, GuideZ)),
		BuilderXf.TransformPosition(FVector(MaxX, CenterY, GuideZ)),
		PostColor, false, -1.0f, 0, 2.0f);

	// Hangar origin (X=0, Y=0) vertical marker
	const float OriginX = 0.5f * CellSize;
	DrawDebugLine(
		World,
		BuilderXf.TransformPosition(FVector(OriginX, CenterY, FloorZ)),
		BuilderXf.TransformPosition(FVector(OriginX, CenterY, TopZ)),
		FColor(255, 230, 80), false, -1.0f, 0, 3.0f);
}

void AOSShipBuilderPlayerController::UpdateFreeFlyCamera(float DeltaTime)
{
	// WASD + Space (Up) + C (Down) + Shift (Boost)
	if (!BuilderPawn)
	{
		return;
	}

	const FRotator ViewRot = GetControlRotation();
	const FVector Forward = FRotationMatrix(ViewRot).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(ViewRot).GetUnitAxis(EAxis::Y);

	FVector MoveDir = FVector::ZeroVector;
	if (IsInputKeyDown(EKeys::W)) MoveDir += Forward;
	if (IsInputKeyDown(EKeys::S)) MoveDir -= Forward;
	if (IsInputKeyDown(EKeys::D)) MoveDir += Right;
	if (IsInputKeyDown(EKeys::A)) MoveDir -= Right;
	if (IsInputKeyDown(EKeys::SpaceBar)) MoveDir += FVector::UpVector;
	if (IsInputKeyDown(EKeys::C)) MoveDir -= FVector::UpVector;

	if (!MoveDir.IsNearlyZero())
	{
		const float Speed = FlyMoveSpeed * (IsInputKeyDown(EKeys::LeftShift) ? BoostMultiplier : 1.0f);
		BuilderPawn->MoveCameraWorld(MoveDir.GetSafeNormal() * Speed * DeltaTime);
	}
}

void AOSShipBuilderPlayerController::HandleLookYaw(float AxisValue)
{
	if (!IsRadialMenuOpen() && !IsClearConfirmOpen() && !FMath::IsNearlyZero(AxisValue))
	{
		AddYawInput(AxisValue * LookSensitivity);
	}
}

void AOSShipBuilderPlayerController::HandleLookPitch(float AxisValue)
{
	if (!IsRadialMenuOpen() && !IsClearConfirmOpen() && !FMath::IsNearlyZero(AxisValue))
	{
		// MouseY positive is up; UE legacy InputPitchScale is negative (-2.5), so -AxisValue pitches upward.
		AddPitchInput(-AxisValue * LookSensitivity);
	}
}

void AOSShipBuilderPlayerController::UpdateCrosshairAndGhostPreview()
{
	bHasHoverTarget = false;
	bPreviewPlaceable = false;
	bHasHoveredModuleCell = false;
	HoveredModuleActor = nullptr;
	PreviewFailReason.Reset();

	if (!ShipBuilder || !GhostActor || !GhostMeshComponent)
	{
		return;
	}

	const UOSModuleDataAsset* SelectedData = GetSelectedModuleData();
	if (!SelectedData)
	{
		HideAllGhosts();
		PreviewFailReason = TEXT("No modules registered in OSShipBuilder.");
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FVector ViewLoc = FVector::ZeroVector;
	FRotator ViewRot = FRotator::ZeroRotator;
	GetPlayerViewPoint(ViewLoc, ViewRot);

	const FVector RayOrigin = ViewLoc;
	const FVector RayDir = ViewRot.Vector();
	const FVector RayEnd = RayOrigin + RayDir * MaxBuildReach;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(OSShipBuilderCrosshair), false);
	QueryParams.AddIgnoredActor(GhostActor);
	if (MirrorGhostActor)
	{
		QueryParams.AddIgnoredActor(MirrorGhostActor);
	}
	if (BuilderPawn)
	{
		QueryParams.AddIgnoredActor(BuilderPawn);
	}

	FHitResult HitResult;
	const bool bHit = World->LineTraceSingleByChannel(HitResult, RayOrigin, RayEnd, ECC_Visibility, QueryParams);

	if (AOSModuleActor* HitModule = bHit ? Cast<AOSModuleActor>(HitResult.GetActor()) : nullptr)
	{
		HoveredModuleActor = HitModule;
		bHasHoveredModuleCell = true;
		HoveredModuleCell = ShipBuilder->ComputeCellFromHit(HitResult.ImpactPoint, HitResult.ImpactNormal, true);
		PreviewGridOrigin = ShipBuilder->ComputeSnapOriginFromHit(
			HitResult.ImpactPoint,
			HitResult.ImpactNormal,
			GetSelectedModuleId(),
			CurrentYawSteps);
		bHasHoverTarget = true;
	}
	else if (ShipBuilder->GetPlacedModuleCount() == 0)
	{
		// Place the first module on the builder's Z=0 plane, or in front of the camera if looking away.
		const FVector PlaneOrigin = ShipBuilder->GetActorLocation();
		const FVector PlaneNormal = ShipBuilder->GetActorUpVector();
		const float Denom = FVector::DotProduct(RayDir, PlaneNormal);

		bool bFoundPlaneHit = false;
		if (FMath::Abs(Denom) > KINDA_SMALL_NUMBER)
		{
			const float T = FVector::DotProduct(PlaneOrigin - RayOrigin, PlaneNormal) / Denom;
			if (T > 0.0f && T <= MaxBuildReach)
			{
				const FVector PlaneHit = RayOrigin + RayDir * T;
				PreviewGridOrigin = ShipBuilder->WorldToGridCoord(PlaneHit);
				PreviewGridOrigin.Z = 0;
				bFoundPlaneHit = true;
			}
		}

		if (!bFoundPlaneHit)
		{
			const FVector AirPoint = RayOrigin + RayDir * EmptyGridFallbackDistance;
			PreviewGridOrigin = ShipBuilder->WorldToGridCoord(AirPoint);
		}
		bHasHoverTarget = true;
	}

	if (!bHasHoverTarget)
	{
		HideAllGhosts();
		return;
	}

	const FName SelectedId = GetSelectedModuleId();
	bPreviewPlaceable = ShipBuilder->CanPlaceModule(SelectedId, PreviewGridOrigin, CurrentYawSteps, PreviewFailReason);

	UpdateGhostActorVisual(
		GhostActor,
		GhostMeshComponent,
		GhostThrustArrow,
		GhostDynamicMaterial,
		SelectedData,
		PreviewGridOrigin,
		CurrentYawSteps,
		bPreviewPlaceable,
		false);

	// Mirror ghost preview across hangar build-space center (Y=0) when Mirror Mode is enabled.
	const bool bShowMirrorGhost = bMirrorMode
		&& MirrorGhostActor != nullptr
		&& !ShipBuilder->DoesPlacementOverlapMirror(SelectedId, PreviewGridOrigin, CurrentYawSteps);

	if (bShowMirrorGhost)
	{
		FIntVector MirrorOrigin = FIntVector::ZeroValue;
		uint8 MirrorYawSteps = 0;
		ShipBuilder->ComputeMirroredPlacement(SelectedId, PreviewGridOrigin, CurrentYawSteps, MirrorOrigin, MirrorYawSteps);

		FString MirrorFailReason;
		const bool bMirrorPlaceable = ShipBuilder->CanPlaceModule(SelectedId, MirrorOrigin, MirrorYawSteps, MirrorFailReason);

		UpdateGhostActorVisual(
			MirrorGhostActor,
			MirrorGhostMeshComponent,
			MirrorGhostThrustArrow,
			MirrorGhostDynamicMaterial,
			SelectedData,
			MirrorOrigin,
			MirrorYawSteps,
			bMirrorPlaceable,
			true);
	}
	else if (MirrorGhostActor)
	{
		MirrorGhostActor->SetActorHiddenInGame(true);
	}
}

void AOSShipBuilderPlayerController::CenterMouseInViewport()
{
	int32 SizeX = 0;
	int32 SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	if (SizeX > 0 && SizeY > 0)
	{
		RadialCenterScreen = FVector2D(SizeX * 0.5f, SizeY * 0.5f);
		RadialCursorScreen = RadialCenterScreen;
		SetMouseLocation(SizeX / 2, SizeY / 2);
	}
}

void AOSShipBuilderPlayerController::PopulateRadialCategories()
{
	RadialCategories.Reset();
	if (!ShipBuilder)
	{
		return;
	}

	// Order categories clockwise starting from 12 o'clock; include only categories that currently have owned/registered modules.
	static const EOSModuleCategory OrderedCategories[] = {
		EOSModuleCategory::Interior,
		EOSModuleCategory::Generator,
		EOSModuleCategory::Thruster,
		EOSModuleCategory::Weapon,
		EOSModuleCategory::Armor,
		EOSModuleCategory::Storage,
		EOSModuleCategory::Utility,
		EOSModuleCategory::Docking
	};

	for (EOSModuleCategory Cat : OrderedCategories)
	{
		for (const FName& ModId : CatalogModuleIds)
		{
			const UOSModuleDataAsset* Data = ShipBuilder->FindModuleData(ModId);
			if (Data && Data->Category == Cat)
			{
				RadialCategories.Add(Cat);
				break;
			}
		}
	}
}

void AOSShipBuilderPlayerController::PopulateRadialModulesForCategory(EOSModuleCategory Category)
{
	RadialModuleIds.Reset();
	if (!ShipBuilder)
	{
		return;
	}

	// Lists all owned/available modules in this category sequentially clockwise (Warframe-style expandable wheel).
	for (const FName& ModId : CatalogModuleIds)
	{
		const UOSModuleDataAsset* Data = ShipBuilder->FindModuleData(ModId);
		if (Data && Data->Category == Category)
		{
			RadialModuleIds.Add(ModId);
		}
	}
}

void AOSShipBuilderPlayerController::EnterRadialCategory(EOSModuleCategory Category)
{
	ActiveRadialCategory = Category;
	PopulateRadialModulesForCategory(Category);
	RadialState = EOSRadialMenuState::ModuleRing;
	RadialHoveredIndex = INDEX_NONE;
	CenterMouseInViewport();
	SetStatusMessage(FString::Printf(TEXT("Category [%s]: Point to module & release Q | RMB: Back"),
		*GetCategoryDisplayName(Category)));
}

void AOSShipBuilderPlayerController::CloseRadialMenu(bool bApplySelection)
{
	if (bApplySelection
		&& RadialState == EOSRadialMenuState::ModuleRing
		&& RadialModuleIds.IsValidIndex(RadialHoveredIndex))
	{
		SelectModuleById(RadialModuleIds[RadialHoveredIndex]);
	}
	else if (RadialState != EOSRadialMenuState::Closed)
	{
		SetStatusMessage(FString::Printf(TEXT("Palette closed (keeping %s)"), *GetSelectedModuleId().ToString()));
	}

	RadialState = EOSRadialMenuState::Closed;
	RadialHoveredIndex = INDEX_NONE;

	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;
}

void AOSShipBuilderPlayerController::UpdateRadialHoverSelection()
{
	int32 SizeX = 0;
	int32 SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	if (SizeX > 0 && SizeY > 0)
	{
		RadialCenterScreen = FVector2D(SizeX * 0.5f, SizeY * 0.5f);
	}

	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (!GetMousePosition(MouseX, MouseY))
	{
		RadialHoveredIndex = INDEX_NONE;
		return;
	}

	RadialCursorScreen = FVector2D(MouseX, MouseY);
	const FVector2D Offset = RadialCursorScreen - RadialCenterScreen;
	const float Distance = Offset.Size();

	if (Distance <= RadialInnerDeadZone)
	{
		RadialHoveredIndex = INDEX_NONE;
		return;
	}

	const int32 ItemCount = (RadialState == EOSRadialMenuState::CategoryRing)
		? RadialCategories.Num()
		: RadialModuleIds.Num();
	if (ItemCount <= 0)
	{
		RadialHoveredIndex = INDEX_NONE;
		return;
	}

	// Screen coords: +X right, +Y down. Angle 0 deg = 12 o'clock (-Y), increasing clockwise.
	float AngleDeg = FMath::RadiansToDegrees(FMath::Atan2(Offset.X, -Offset.Y));
	if (AngleDeg < 0.0f)
	{
		AngleDeg += 360.0f;
	}

	const float SliceDeg = 360.0f / static_cast<float>(ItemCount);
	const float ShiftedDeg = FMath::Fmod(AngleDeg + SliceDeg * 0.5f, 360.0f);
	RadialHoveredIndex = FMath::Clamp(FMath::FloorToInt(ShiftedDeg / SliceDeg), 0, ItemCount - 1);
}

void AOSShipBuilderPlayerController::HandleRadialHoldPressed()
{
	if (IsClearConfirmOpen())
	{
		return;
	}

	RefreshCatalogIds();
	PopulateRadialCategories();
	if (RadialCategories.Num() == 0)
	{
		SetStatusMessage(TEXT("No ship modules available in catalog."));
		return;
	}

	RadialState = EOSRadialMenuState::CategoryRing;
	RadialHoveredIndex = INDEX_NONE;

	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockInFullscreen);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
	CenterMouseInViewport();

	SetStatusMessage(TEXT("Radial Palette: Point to Category & LMB to open | Release Q to cancel"));
}

void AOSShipBuilderPlayerController::HandleRadialHoldReleased()
{
	if (IsRadialMenuOpen())
	{
		CloseRadialMenu(true);
	}
}

void AOSShipBuilderPlayerController::HandleLeftClick()
{
	// Handle modal Clear Confirmation button clicks first.
	if (IsClearConfirmOpen())
	{
		UpdateClearConfirmHover();
		if (ClearConfirmHoveredChoice == EOSClearConfirmChoice::Confirm)
		{
			ConfirmClearAllModules();
		}
		else if (ClearConfirmHoveredChoice == EOSClearConfirmChoice::Cancel)
		{
			CancelClearAllModules();
		}
		return;
	}

	// In radial CategoryRing, LMB enters the highlighted category's module ring.
	if (RadialState == EOSRadialMenuState::CategoryRing)
	{
		if (RadialCategories.IsValidIndex(RadialHoveredIndex))
		{
			EnterRadialCategory(RadialCategories[RadialHoveredIndex]);
		}
		return;
	}

	// In radial ModuleRing, LMB confirms immediately if user clicks (also works on Q release).
	if (RadialState == EOSRadialMenuState::ModuleRing)
	{
		if (RadialModuleIds.IsValidIndex(RadialHoveredIndex))
		{
			SelectModuleById(RadialModuleIds[RadialHoveredIndex]);
		}
		return;
	}

	if (!ShipBuilder || !bHasHoverTarget)
	{
		return;
	}

	FString FailReason;
	const FName ModuleId = GetSelectedModuleId();

	if (bMirrorMode)
	{
		int32 PrimaryId = INDEX_NONE;
		int32 MirrorId = INDEX_NONE;
		const int32 PlacedCount = ShipBuilder->TryPlaceModuleMirrored(
			ModuleId, PreviewGridOrigin, CurrentYawSteps, PrimaryId, MirrorId, FailReason);

		if (PlacedCount == 2)
		{
			SetStatusMessage(FString::Printf(TEXT("Mirror placed 2x %s (#%d & #%d)"),
				*ModuleId.ToString(), PrimaryId, MirrorId));
		}
		else if (PlacedCount == 1)
		{
			const bool bOnCenterAxis = ShipBuilder->DoesPlacementOverlapMirror(ModuleId, PreviewGridOrigin, CurrentYawSteps);
			SetStatusMessage(bOnCenterAxis
				? FString::Printf(TEXT("Placed %s (#%d) on hangar center axis (%d, %d, %d)"),
					*ModuleId.ToString(), PrimaryId, PreviewGridOrigin.X, PreviewGridOrigin.Y, PreviewGridOrigin.Z)
				: FString::Printf(TEXT("Placed %s (#%d) only (mirror side blocked or unattached)"),
					*ModuleId.ToString(), PrimaryId));
		}
		else
		{
			SetStatusMessage(FString::Printf(TEXT("Cannot place: %s"), *FailReason));
		}
		return;
	}

	const int32 PlacedId = ShipBuilder->TryPlaceModule(ModuleId, PreviewGridOrigin, CurrentYawSteps, FailReason);
	if (PlacedId != INDEX_NONE)
	{
		SetStatusMessage(FString::Printf(TEXT("Placed %s (#%d) at (%d, %d, %d)"),
			*ModuleId.ToString(), PlacedId, PreviewGridOrigin.X, PreviewGridOrigin.Y, PreviewGridOrigin.Z));
	}
	else
	{
		SetStatusMessage(FString::Printf(TEXT("Cannot place: %s"), *FailReason));
	}
}

void AOSShipBuilderPlayerController::HandleRightClick()
{
	if (IsClearConfirmOpen())
	{
		CancelClearAllModules();
		return;
	}

	// While holding Q inside ModuleRing, RMB returns to upper CategoryRing.
	if (RadialState == EOSRadialMenuState::ModuleRing)
	{
		RadialState = EOSRadialMenuState::CategoryRing;
		RadialHoveredIndex = INDEX_NONE;
		CenterMouseInViewport();
		SetStatusMessage(TEXT("Returned to Category Palette | LMB: Open Category | Release Q: Cancel"));
		return;
	}

	if (RadialState == EOSRadialMenuState::CategoryRing)
	{
		return;
	}

	if (!ShipBuilder || !bHasHoveredModuleCell)
	{
		return;
	}

	if (bMirrorMode)
	{
		const int32 RemovedCount = ShipBuilder->RemoveModuleAtCellMirrored(HoveredModuleCell);
		if (RemovedCount > 0)
		{
			SetStatusMessage(FString::Printf(TEXT("Mirror removed %d module(s) around (%d, %d, %d)"),
				RemovedCount, HoveredModuleCell.X, HoveredModuleCell.Y, HoveredModuleCell.Z));
		}
		return;
	}

	if (ShipBuilder->RemoveModuleAtCell(HoveredModuleCell))
	{
		SetStatusMessage(FString::Printf(TEXT("Removed module at (%d, %d, %d)"),
			HoveredModuleCell.X, HoveredModuleCell.Y, HoveredModuleCell.Z));
	}
}

void AOSShipBuilderPlayerController::HandleRotateClockwise()
{
	if (!IsRadialMenuOpen() && !IsClearConfirmOpen())
	{
		RotateSelectedModuleByStep(1);
	}
}

void AOSShipBuilderPlayerController::HandleRotateCounterClockwise()
{
	if (!IsRadialMenuOpen() && !IsClearConfirmOpen())
	{
		RotateSelectedModuleByStep(-1);
	}
}

void AOSShipBuilderPlayerController::SelectModuleByIndex(int32 Index)
{
	if (CatalogModuleIds.IsValidIndex(Index))
	{
		SelectedModuleIndex = Index;
		SetStatusMessage(FString::Printf(TEXT("Selected module [%d]: %s"), Index + 1, *CatalogModuleIds[Index].ToString()));
	}
}

void AOSShipBuilderPlayerController::SelectModuleById(FName ModuleId)
{
	const int32 FoundIdx = CatalogModuleIds.IndexOfByKey(ModuleId);
	if (FoundIdx != INDEX_NONE)
	{
		SelectedModuleIndex = FoundIdx;
		SetStatusMessage(FString::Printf(TEXT("Selected module: %s"), *ModuleId.ToString()));
	}
}

void AOSShipBuilderPlayerController::RotateSelectedModuleByStep(int32 DeltaSteps)
{
	const int32 Next = ((static_cast<int32>(CurrentYawSteps) + DeltaSteps) % 4 + 4) % 4;
	CurrentYawSteps = static_cast<uint8>(Next);
	SetStatusMessage(FString::Printf(TEXT("Module rotation: %d deg (%s)"),
		static_cast<int32>(CurrentYawSteps) * 90,
		DeltaSteps >= 0 ? TEXT("CW") : TEXT("CCW")));
}

void AOSShipBuilderPlayerController::ClearAllModules()
{
	if (ShipBuilder)
	{
		ShipBuilder->ClearAllModules();
		SetStatusMessage(TEXT("Cleared all modules (Ctrl+Z to undo). Aim anywhere to place the first module."));
	}
}

void AOSShipBuilderPlayerController::GetClearConfirmLayout(
	const FVector2D& ViewportSize,
	FBox2D& OutDialogRect,
	FBox2D& OutConfirmRect,
	FBox2D& OutCancelRect) const
{
	const FVector2D Center = ViewportSize * 0.5f;
	const float DialogW = 460.0f;
	const float DialogH = 185.0f;
	const FVector2D DialogMin(Center.X - DialogW * 0.5f, Center.Y - DialogH * 0.5f);
	OutDialogRect = FBox2D(DialogMin, DialogMin + FVector2D(DialogW, DialogH));

	const float BtnW = 185.0f;
	const float BtnH = 44.0f;
	const float BtnGap = 24.0f;
	const float BtnY = OutDialogRect.Max.Y - BtnH - 22.0f;
	const float ConfirmX = Center.X - BtnW - BtnGap * 0.5f;
	const float CancelX = Center.X + BtnGap * 0.5f;

	OutConfirmRect = FBox2D(FVector2D(ConfirmX, BtnY), FVector2D(ConfirmX + BtnW, BtnY + BtnH));
	OutCancelRect = FBox2D(FVector2D(CancelX, BtnY), FVector2D(CancelX + BtnW, BtnY + BtnH));
}

void AOSShipBuilderPlayerController::UpdateClearConfirmHover()
{
	ClearConfirmHoveredChoice = EOSClearConfirmChoice::None;

	int32 SizeX = 0;
	int32 SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	if (SizeX <= 0 || SizeY <= 0)
	{
		return;
	}

	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (!GetMousePosition(MouseX, MouseY))
	{
		return;
	}

	FBox2D DialogRect, ConfirmRect, CancelRect;
	GetClearConfirmLayout(FVector2D(static_cast<float>(SizeX), static_cast<float>(SizeY)), DialogRect, ConfirmRect, CancelRect);

	const FVector2D MousePt(MouseX, MouseY);
	if (ConfirmRect.IsInside(MousePt))
	{
		ClearConfirmHoveredChoice = EOSClearConfirmChoice::Confirm;
	}
	else if (CancelRect.IsInside(MousePt))
	{
		ClearConfirmHoveredChoice = EOSClearConfirmChoice::Cancel;
	}
}

void AOSShipBuilderPlayerController::RequestClearAllModules()
{
	if (IsRadialMenuOpen())
	{
		return;
	}

	if (IsClearConfirmOpen())
	{
		CancelClearAllModules();
		return;
	}

	if (!ShipBuilder || ShipBuilder->GetPlacedModuleCount() == 0)
	{
		SetStatusMessage(TEXT("Ship is already empty."));
		return;
	}

	bClearConfirmOpen = true;
	ClearConfirmHoveredChoice = EOSClearConfirmChoice::None;
	HideAllGhosts();

	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockInFullscreen);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
	CenterMouseInViewport();

	SetStatusMessage(FString::Printf(TEXT("Clear all %d modules? Click YES / CANCEL (or press Enter / N)"),
		ShipBuilder->GetPlacedModuleCount()));
}

void AOSShipBuilderPlayerController::ConfirmClearAllModules()
{
	bClearConfirmOpen = false;
	ClearConfirmHoveredChoice = EOSClearConfirmChoice::None;

	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;

	ClearAllModules();
}

void AOSShipBuilderPlayerController::CancelClearAllModules()
{
	bClearConfirmOpen = false;
	ClearConfirmHoveredChoice = EOSClearConfirmChoice::None;

	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;

	SetStatusMessage(TEXT("Clear cancelled."));
}

void AOSShipBuilderPlayerController::HandleDialogConfirmKey()
{
	if (IsClearConfirmOpen())
	{
		ConfirmClearAllModules();
	}
}

void AOSShipBuilderPlayerController::HandleDialogCancelKey()
{
	if (IsClearConfirmOpen())
	{
		CancelClearAllModules();
	}
}

void AOSShipBuilderPlayerController::HandleUndoKey()
{
	if (IsClearConfirmOpen() || IsRadialMenuOpen())
	{
		return;
	}

	if (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl))
	{
		UndoLastAction();
		ActiveHistoryRepeatDir = -1;
		HistoryRepeatTimer = HistoryHoldInitialDelay;
	}
}

void AOSShipBuilderPlayerController::HandleRedoKey()
{
	if (IsClearConfirmOpen() || IsRadialMenuOpen())
	{
		return;
	}

	if (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl))
	{
		RedoLastAction();
		ActiveHistoryRepeatDir = 1;
		HistoryRepeatTimer = HistoryHoldInitialDelay;
	}
}

void AOSShipBuilderPlayerController::UpdateHistoryKeyRepeat(float DeltaTime)
{
	if (ActiveHistoryRepeatDir == 0 || !ShipBuilder)
	{
		return;
	}

	const bool bCtrlDown = IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl);
	const bool bKeyStillHeld = (ActiveHistoryRepeatDir < 0)
		? IsInputKeyDown(EKeys::Z)
		: IsInputKeyDown(EKeys::X);

	if (!bCtrlDown || !bKeyStillHeld)
	{
		ActiveHistoryRepeatDir = 0;
		HistoryRepeatTimer = 0.0f;
		return;
	}

	HistoryRepeatTimer -= DeltaTime;
	const float StepInterval = FMath::Max(0.02f, HistoryHoldRepeatInterval);
	int32 ExecutedThisFrame = 0;
	constexpr int32 MaxStepsPerFrame = 4;

	while (HistoryRepeatTimer <= 0.0f && ExecutedThisFrame < MaxStepsPerFrame)
	{
		if (ActiveHistoryRepeatDir < 0)
		{
			if (!ShipBuilder->CanUndo())
			{
				ActiveHistoryRepeatDir = 0;
				break;
			}
			UndoLastAction();
		}
		else
		{
			if (!ShipBuilder->CanRedo())
			{
				ActiveHistoryRepeatDir = 0;
				break;
			}
			RedoLastAction();
		}

		HistoryRepeatTimer += StepInterval;
		ExecutedThisFrame++;
	}
}

void AOSShipBuilderPlayerController::UndoLastAction()
{
	if (!ShipBuilder)
	{
		return;
	}

	if (ShipBuilder->Undo())
	{
		SetStatusMessage(FString::Printf(TEXT("Undo (Remaining Undo: %d | Redo: %d)"),
			ShipBuilder->GetUndoCount(), ShipBuilder->GetRedoCount()));
	}
	else
	{
		SetStatusMessage(TEXT("Nothing to undo."));
	}
}

void AOSShipBuilderPlayerController::RedoLastAction()
{
	if (!ShipBuilder)
	{
		return;
	}

	if (ShipBuilder->Redo())
	{
		SetStatusMessage(FString::Printf(TEXT("Redo (Remaining Undo: %d | Redo: %d)"),
			ShipBuilder->GetUndoCount(), ShipBuilder->GetRedoCount()));
	}
	else
	{
		SetStatusMessage(TEXT("Nothing to redo."));
	}
}

void AOSShipBuilderPlayerController::PickHoveredModule()
{
	if (IsClearConfirmOpen() || IsRadialMenuOpen() || !ShipBuilder)
	{
		return;
	}

	AOSModuleActor* TargetModule = HoveredModuleActor.Get();
	if (!TargetModule)
	{
		SetStatusMessage(TEXT("Aim crosshair at a placed module and click MMB to pick it."));
		return;
	}

	const FOSModulePlacement& Placement = TargetModule->GetPlacement();
	const FName TargetId = Placement.ModuleId;
	if (CatalogModuleIds.IndexOfByKey(TargetId) == INDEX_NONE)
	{
		RefreshCatalogIds();
	}

	const int32 FoundIdx = CatalogModuleIds.IndexOfByKey(TargetId);
	if (FoundIdx != INDEX_NONE)
	{
		SelectedModuleIndex = FoundIdx;
		CurrentYawSteps = Placement.GetNormalizedYawSteps();
		SetStatusMessage(FString::Printf(TEXT("Picked module: %s (Yaw %d deg)"),
			*TargetId.ToString(), static_cast<int32>(CurrentYawSteps) * 90));
	}
	else
	{
		SetStatusMessage(FString::Printf(TEXT("Hovered module '%s' is not registered in catalog."), *TargetId.ToString()));
	}
}

void AOSShipBuilderPlayerController::ToggleMirrorMode()
{
	if (IsRadialMenuOpen() || IsClearConfirmOpen())
	{
		return;
	}

	bMirrorMode = !bMirrorMode;
	if (!bMirrorMode && MirrorGhostActor)
	{
		MirrorGhostActor->SetActorHiddenInGame(true);
	}

	SetStatusMessage(bMirrorMode
		? TEXT("Mirror Mode: ON (Symmetric across hangar Y=0 center axis)")
		: TEXT("Mirror Mode: OFF"));
}

void AOSShipBuilderPlayerController::HandleShiftForward()
{
	ShiftShipByCameraDirection(1, 0);
}

void AOSShipBuilderPlayerController::HandleShiftBackward()
{
	ShiftShipByCameraDirection(-1, 0);
}

void AOSShipBuilderPlayerController::HandleShiftLeft()
{
	ShiftShipByCameraDirection(0, -1);
}

void AOSShipBuilderPlayerController::HandleShiftRight()
{
	ShiftShipByCameraDirection(0, 1);
}

void AOSShipBuilderPlayerController::ShiftShipByCameraDirection(int32 ForwardSteps, int32 RightSteps)
{
	if (IsRadialMenuOpen() || IsClearConfirmOpen() || !ShipBuilder)
	{
		return;
	}

	// Snap camera horizontal forward direction to the nearest builder-local cardinal axis (+/-X or +/-Y).
	const FRotator ViewRot = GetControlRotation();
	const FVector WorldFwd = FRotationMatrix(FRotator(0.0f, ViewRot.Yaw, 0.0f)).GetUnitAxis(EAxis::X);
	FVector LocalFwd = ShipBuilder->GetActorTransform().InverseTransformVectorNoScale(WorldFwd);
	LocalFwd.Z = 0.0f;

	FIntVector GridFwd(1, 0, 0);
	if (FMath::Abs(LocalFwd.X) >= FMath::Abs(LocalFwd.Y))
	{
		GridFwd = FIntVector(LocalFwd.X >= 0.0f ? 1 : -1, 0, 0);
	}
	else
	{
		GridFwd = FIntVector(0, LocalFwd.Y >= 0.0f ? 1 : -1, 0);
	}
	const FIntVector GridRight(-GridFwd.Y, GridFwd.X, 0);

	const FIntVector Delta = GridFwd * ForwardSteps + GridRight * RightSteps;
	FString FailReason;
	if (ShipBuilder->ShiftAllModules(Delta, FailReason))
	{
		SetStatusMessage(FString::Printf(TEXT("Shifted entire ship by (%+d, %+d, %+d)"),
			Delta.X, Delta.Y, Delta.Z));
	}
	else
	{
		SetStatusMessage(FString::Printf(TEXT("Shift blocked: %s"), *FailReason));
	}
}

void AOSShipBuilderPlayerController::CenterShipInHangar()
{
	if (IsRadialMenuOpen() || IsClearConfirmOpen() || !ShipBuilder)
	{
		return;
	}

	FIntVector BeforeMin = FIntVector::ZeroValue;
	FIntVector BeforeMax = FIntVector::ZeroValue;
	ShipBuilder->GetShipGridBounds(BeforeMin, BeforeMax);

	FString FailReason;
	if (ShipBuilder->CenterShipInGrid(FailReason, false))
	{
		FIntVector AfterMin = FIntVector::ZeroValue;
		FIntVector AfterMax = FIntVector::ZeroValue;
		ShipBuilder->GetShipGridBounds(AfterMin, AfterMax);

		if (BeforeMin == AfterMin && BeforeMax == AfterMax)
		{
			SetStatusMessage(TEXT("Ship is already centered in hangar (0, 0)."));
		}
		else
		{
			SetStatusMessage(FString::Printf(TEXT("Centered ship in hangar | Bounds X[%d..%d] Y[%d..%d]"),
				AfterMin.X, AfterMax.X, AfterMin.Y, AfterMax.Y));
		}
	}
	else
	{
		SetStatusMessage(FString::Printf(TEXT("Center failed: %s"), *FailReason));
	}
}

void AOSShipBuilderPlayerController::ToggleModuleInventory()
{
	if (IsRadialMenuOpen() || IsClearConfirmOpen())
	{
		return;
	}

	// Hook reserved for W06 Lobby/Inventory UMG integration (owned module counts from DB).
	SetStatusMessage(FString::Printf(TEXT("Module Inventory (E): %d module types available (Full Inventory UI scheduled for W06)"),
		CatalogModuleIds.Num()));
	UE_LOG(LogOSShip, Log, TEXT("ToggleModuleInventory triggered (%d catalog modules)."), CatalogModuleIds.Num());
}

FString AOSShipBuilderPlayerController::BuildBlueprintFilePath(const FString& SlotName) const
{
	const FString SafeName = SlotName.IsEmpty() ? TEXT("QuickSave") : SlotName;
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ShipBlueprints"), SafeName + TEXT(".json"));
}

bool AOSShipBuilderPlayerController::OSSaveShip(const FString& SlotName)
{
	if (!ShipBuilder)
	{
		return false;
	}

	FString JsonText;
	if (!ShipBuilder->ExportBlueprintToJson(JsonText))
	{
		SetStatusMessage(TEXT("Failed to export blueprint JSON."));
		return false;
	}

	const FString SavePath = BuildBlueprintFilePath(SlotName);
	if (FFileHelper::SaveStringToFile(JsonText, *SavePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		SetStatusMessage(FString::Printf(TEXT("Saved blueprint '%s' (%d modules)"),
			*SlotName, ShipBuilder->GetPlacedModuleCount()));
		UE_LOG(LogOSShip, Log, TEXT("Saved ship blueprint to %s"), *SavePath);
		return true;
	}

	SetStatusMessage(FString::Printf(TEXT("Failed to write blueprint file '%s'."), *SavePath));
	return false;
}

bool AOSShipBuilderPlayerController::OSLoadShip(const FString& SlotName)
{
	if (!ShipBuilder)
	{
		return false;
	}

	const FString SavePath = BuildBlueprintFilePath(SlotName);
	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *SavePath))
	{
		SetStatusMessage(FString::Printf(TEXT("Blueprint '%s' not found."), *SlotName));
		return false;
	}

	FString ErrorText;
	if (ShipBuilder->ImportBlueprintFromJson(JsonText, ErrorText))
	{
		SetStatusMessage(FString::Printf(TEXT("Loaded blueprint '%s' (%d modules)"),
			*SlotName, ShipBuilder->GetPlacedModuleCount()));
		return true;
	}

	SetStatusMessage(FString::Printf(TEXT("Load failed: %s"), *ErrorText));
	return false;
}

const UOSModuleDataAsset* AOSShipBuilderPlayerController::GetSelectedModuleData() const
{
	if (!ShipBuilder || !CatalogModuleIds.IsValidIndex(SelectedModuleIndex))
	{
		return nullptr;
	}
	return ShipBuilder->FindModuleData(CatalogModuleIds[SelectedModuleIndex]);
}

FName AOSShipBuilderPlayerController::GetSelectedModuleId() const
{
	return CatalogModuleIds.IsValidIndex(SelectedModuleIndex) ? CatalogModuleIds[SelectedModuleIndex] : NAME_None;
}

void AOSShipBuilderPlayerController::SetStatusMessage(const FString& InMessage)
{
	StatusMessage = InMessage;
}
