#include "Ship/OSShipBuilder.h"

#include "Components/SceneComponent.h"
#include "Core/OSLog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "JsonObjectConverter.h"
#include "Ship/OSModuleActor.h"
#include "Ship/OSModuleDataAsset.h"
#include "Templates/UnrealTemplate.h"
#include "UObject/ConstructorHelpers.h"

AOSShipBuilder::AOSShipBuilder()
{
	// AGENTS.md rule: disable Tick by default; update stats via events only.
	PrimaryActorTick.bCanEverTick = false;

	BuilderRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BuilderRoot"));
	SetRootComponent(BuilderRoot);

	ModuleActorClass = AOSModuleActor::StaticClass();

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		FallbackCubeMesh = CubeFinder.Object;
	}
}

void AOSShipBuilder::BeginPlay()
{
	Super::BeginPlay();
	RebuildCatalogMap();
	RecalculateStats();
}

void AOSShipBuilder::RebuildCatalogMap()
{
	ModuleCatalogMap.Reset();
	for (UOSModuleDataAsset* Data : RegisteredModules)
	{
		RegisterModuleData(Data);
	}
}

void AOSShipBuilder::RegisterModuleData(UOSModuleDataAsset* ModuleData)
{
	if (!ModuleData)
	{
		return;
	}

	const FName Id = ModuleData->ModuleId.IsNone() ? ModuleData->GetFName() : ModuleData->ModuleId;
	ModuleCatalogMap.Add(Id, ModuleData);
}

const UOSModuleDataAsset* AOSShipBuilder::FindModuleData(FName ModuleId) const
{
	if (const TObjectPtr<UOSModuleDataAsset>* Found = ModuleCatalogMap.Find(ModuleId))
	{
		return Found->Get();
	}

	// Fallback linear scan in case called before BeginPlay (e.g., construction or editor tool).
	for (const TObjectPtr<UOSModuleDataAsset>& Data : RegisteredModules)
	{
		if (Data)
		{
			const FName Id = Data->ModuleId.IsNone() ? Data->GetFName() : Data->ModuleId;
			if (Id == ModuleId)
			{
				return Data.Get();
			}
		}
	}

	return nullptr;
}

void AOSShipBuilder::GetRegisteredModuleIds(TArray<FName>& OutModuleIds) const
{
	OutModuleIds.Reset();
	for (const TObjectPtr<UOSModuleDataAsset>& Data : RegisteredModules)
	{
		if (Data)
		{
			const FName Id = Data->ModuleId.IsNone() ? Data->GetFName() : Data->ModuleId;
			OutModuleIds.AddUnique(Id);
		}
	}

	for (const auto& Pair : ModuleCatalogMap)
	{
		OutModuleIds.AddUnique(Pair.Key);
	}
}

AOSModuleActor* AOSShipBuilder::FindModuleActorById(int32 PlacementId) const
{
	if (const TObjectPtr<AOSModuleActor>* Found = SpawnedModuleActors.Find(PlacementId))
	{
		return Found->Get();
	}
	return nullptr;
}

FIntVector AOSShipBuilder::ComputeCellFromHit(const FVector& HitLocation, const FVector& HitNormal, bool bInsideCell) const
{
	const float Epsilon = GridCellSize * 0.1f;
	const FVector SamplePoint = bInsideCell
		? (HitLocation - HitNormal * Epsilon)
		: (HitLocation + HitNormal * Epsilon);
	return WorldToGridCoord(SamplePoint);
}

FIntVector AOSShipBuilder::ComputeSnapOriginFromHit(const FVector& HitLocation, const FVector& HitNormal, FName ModuleId, uint8 YawSteps) const
{
	FIntVector Origin = ComputeCellFromHit(HitLocation, HitNormal, false);
	const UOSModuleDataAsset* ModuleData = FindModuleData(ModuleId);
	if (!ModuleData)
	{
		return Origin;
	}

	const FIntVector RotatedSize = ModuleData->GetRotatedGridSize(YawSteps);
	const FVector LocalNormal = GetActorTransform().InverseTransformVectorNoScale(HitNormal).GetSafeNormal();

	if (LocalNormal.X < -0.5f) Origin.X -= (RotatedSize.X - 1);
	if (LocalNormal.Y < -0.5f) Origin.Y -= (RotatedSize.Y - 1);
	if (LocalNormal.Z < -0.5f) Origin.Z -= (RotatedSize.Z - 1);

	return Origin;
}

bool AOSShipBuilder::CanPlaceModule(FName ModuleId, FIntVector GridOrigin, uint8 YawSteps, FString& OutFailReason) const
{
	const UOSModuleDataAsset* ModuleData = FindModuleData(ModuleId);
	if (!ModuleData)
	{
		OutFailReason = FString::Printf(TEXT("Unknown ModuleId '%s'."), *ModuleId.ToString());
		return false;
	}

	const FIntVector RotatedSize = ModuleData->GetRotatedGridSize(YawSteps);
	TArray<FIntVector> CandidateCells;
	GatherFootprintCells(GridOrigin, RotatedSize, CandidateCells);

	for (const FIntVector& Cell : CandidateCells)
	{
		if (!IsCellWithinBounds(Cell))
		{
			OutFailReason = FString::Printf(TEXT("Cell (%d, %d, %d) is outside build bounds (+/-%d)."),
				Cell.X, Cell.Y, Cell.Z, MaxGridExtent);
			return false;
		}

		if (OccupiedCells.Contains(Cell))
		{
			OutFailReason = FString::Printf(TEXT("Cell (%d, %d, %d) is already occupied."),
				Cell.X, Cell.Y, Cell.Z);
			return false;
		}
	}

	if (bRequireAdjacency && OccupiedCells.Num() > 0 && !HasAdjacentOccupiedCell(CandidateCells))
	{
		OutFailReason = TEXT("Module must be adjacent to at least one existing module.");
		return false;
	}

	OutFailReason.Reset();
	return true;
}

int32 AOSShipBuilder::TryPlaceModule(FName ModuleId, FIntVector GridOrigin, uint8 YawSteps, FString& OutFailReason)
{
	if (!CanPlaceModule(ModuleId, GridOrigin, YawSteps, OutFailReason))
	{
		UE_LOG(LogOSShip, Verbose, TEXT("TryPlaceModule rejected (%s): %s"), *ModuleId.ToString(), *OutFailReason);
		return INDEX_NONE;
	}

	const UOSModuleDataAsset* ModuleData = FindModuleData(ModuleId);
	if (!ModuleData || !GetWorld())
	{
		return INDEX_NONE;
	}

	PushUndoSnapshot();

	FOSModulePlacement NewPlacement;
	NewPlacement.PlacementId = NextPlacementId++;
	NewPlacement.ModuleId = ModuleId;
	NewPlacement.GridOrigin = GridOrigin;
	NewPlacement.YawSteps = static_cast<uint8>(YawSteps & 3);

	const int32 PlacedId = PlaceModuleInternal(ModuleData, NewPlacement);
	if (PlacedId != INDEX_NONE)
	{
		RecalculateStats();
	}
	return PlacedId;
}

void AOSShipBuilder::ComputeMirroredPlacement(
	FName ModuleId,
	FIntVector GridOrigin,
	uint8 YawSteps,
	FIntVector& OutMirrorOrigin,
	uint8& OutMirrorYawSteps) const
{
	const uint8 NormalizedYaw = static_cast<uint8>(YawSteps & 3);
	// Mirror across Y=0 build-space plane: 0(+X)->0, 1(+Y)->3(-Y), 2(-X)->2, 3(-Y)->1(+Y)
	OutMirrorYawSteps = static_cast<uint8>((4 - NormalizedYaw) & 3);

	FIntVector RotatedSize(1, 1, 1);
	if (const UOSModuleDataAsset* ModuleData = FindModuleData(ModuleId))
	{
		RotatedSize = ModuleData->GetRotatedGridSize(OutMirrorYawSteps);
	}

	// Reflect occupied Y interval [Origin.Y, Origin.Y + SizeY - 1] across Y = 0 center cell.
	OutMirrorOrigin = FIntVector(
		GridOrigin.X,
		-(GridOrigin.Y + RotatedSize.Y - 1),
		GridOrigin.Z);
}

bool AOSShipBuilder::DoesPlacementOverlapMirror(FName ModuleId, FIntVector GridOrigin, uint8 YawSteps) const
{
	const UOSModuleDataAsset* ModuleData = FindModuleData(ModuleId);
	if (!ModuleData)
	{
		return true;
	}

	FIntVector MirrorOrigin = FIntVector::ZeroValue;
	uint8 MirrorYawSteps = 0;
	ComputeMirroredPlacement(ModuleId, GridOrigin, YawSteps, MirrorOrigin, MirrorYawSteps);

	TArray<FIntVector> PrimaryCells;
	TArray<FIntVector> MirrorCells;
	GatherFootprintCells(GridOrigin, ModuleData->GetRotatedGridSize(YawSteps), PrimaryCells);
	GatherFootprintCells(MirrorOrigin, ModuleData->GetRotatedGridSize(MirrorYawSteps), MirrorCells);

	for (const FIntVector& Cell : PrimaryCells)
	{
		if (MirrorCells.Contains(Cell))
		{
			return true;
		}
	}
	return false;
}

int32 AOSShipBuilder::TryPlaceModuleMirrored(
	FName ModuleId,
	FIntVector GridOrigin,
	uint8 YawSteps,
	int32& OutPrimaryId,
	int32& OutMirrorId,
	FString& OutFailReason)
{
	OutPrimaryId = INDEX_NONE;
	OutMirrorId = INDEX_NONE;

	if (!CanPlaceModule(ModuleId, GridOrigin, YawSteps, OutFailReason))
	{
		return 0;
	}

	// Record a single atomic undo step covering both primary and mirrored modules.
	PushUndoSnapshot();
	TGuardValue<bool> SuppressUndoGuard(bSuppressUndoRecording, true);

	OutPrimaryId = TryPlaceModule(ModuleId, GridOrigin, YawSteps, OutFailReason);
	if (OutPrimaryId == INDEX_NONE)
	{
		return 0;
	}

	int32 PlacedCount = 1;

	// If primary and mirror overlap (e.g., placed on Y=0 spine), place only once cleanly.
	if (!DoesPlacementOverlapMirror(ModuleId, GridOrigin, YawSteps))
	{
		FIntVector MirrorOrigin = FIntVector::ZeroValue;
		uint8 MirrorYawSteps = 0;
		ComputeMirroredPlacement(ModuleId, GridOrigin, YawSteps, MirrorOrigin, MirrorYawSteps);

		FString MirrorFailReason;
		// Check bounds/occupancy directly for mirror side; allow mirrored placement even when building symmetrically on detached wing pairs.
		const UOSModuleDataAsset* ModuleData = FindModuleData(ModuleId);
		if (ModuleData)
		{
			const bool bSavedAdjacency = bRequireAdjacency;
			// If the primary was the very first module or attached to symmetric hull, check mirror normally first.
			if (CanPlaceModule(ModuleId, MirrorOrigin, MirrorYawSteps, MirrorFailReason))
			{
				FOSModulePlacement MirrorPlacement;
				MirrorPlacement.PlacementId = NextPlacementId++;
				MirrorPlacement.ModuleId = ModuleId;
				MirrorPlacement.GridOrigin = MirrorOrigin;
				MirrorPlacement.YawSteps = MirrorYawSteps;

				OutMirrorId = PlaceModuleInternal(ModuleData, MirrorPlacement);
				if (OutMirrorId != INDEX_NONE)
				{
					PlacedCount = 2;
					RecalculateStats();
				}
			}
			else if (PlacedDataMap.Num() == 1)
			{
				// Special case: very first placement off-center (Y != 0) with Mirror ON places both left & right starters.
				bRequireAdjacency = false;
				const bool bMirrorFree = CanPlaceModule(ModuleId, MirrorOrigin, MirrorYawSteps, MirrorFailReason);
				bRequireAdjacency = bSavedAdjacency;

				if (bMirrorFree)
				{
					FOSModulePlacement MirrorPlacement;
					MirrorPlacement.PlacementId = NextPlacementId++;
					MirrorPlacement.ModuleId = ModuleId;
					MirrorPlacement.GridOrigin = MirrorOrigin;
					MirrorPlacement.YawSteps = MirrorYawSteps;

					OutMirrorId = PlaceModuleInternal(ModuleData, MirrorPlacement);
					if (OutMirrorId != INDEX_NONE)
					{
						PlacedCount = 2;
						RecalculateStats();
					}
				}
			}
		}
	}

	OutFailReason.Reset();
	return PlacedCount;
}

int32 AOSShipBuilder::PlaceModuleInternal(const UOSModuleDataAsset* ModuleData, const FOSModulePlacement& Placement)
{
	UWorld* World = GetWorld();
	if (!World || !ModuleData)
	{
		return INDEX_NONE;
	}

	const uint8 NormalizedYaw = Placement.GetNormalizedYawSteps();
	const FIntVector RotatedSize = ModuleData->GetRotatedGridSize(NormalizedYaw);

	const FVector LocalCenter(
		(Placement.GridOrigin.X + RotatedSize.X * 0.5f) * GridCellSize,
		(Placement.GridOrigin.Y + RotatedSize.Y * 0.5f) * GridCellSize,
		(Placement.GridOrigin.Z + RotatedSize.Z * 0.5f) * GridCellSize);
	const FRotator LocalRotation(0.0f, static_cast<float>(NormalizedYaw) * 90.0f, 0.0f);

	const FTransform SpawnTransform = FTransform(LocalRotation, LocalCenter) * GetActorTransform();

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	UClass* SpawnClass = ModuleActorClass ? ModuleActorClass.Get() : AOSModuleActor::StaticClass();
	AOSModuleActor* ModuleActor = World->SpawnActor<AOSModuleActor>(SpawnClass, SpawnTransform, SpawnParams);
	if (!ModuleActor)
	{
		UE_LOG(LogOSShip, Error, TEXT("Failed to spawn AOSModuleActor for ModuleId '%s'."), *Placement.ModuleId.ToString());
		return INDEX_NONE;
	}

	ModuleActor->AttachToComponent(BuilderRoot, FAttachmentTransformRules::KeepWorldTransform);
	ModuleActor->InitializeFromData(ModuleData, Placement, GridCellSize, FallbackCubeMesh);
	ModuleActor->OnModuleDestroyed.AddDynamic(this, &AOSShipBuilder::HandleModuleDestroyed);

	TArray<FIntVector> FootprintCells;
	GatherFootprintCells(Placement.GridOrigin, RotatedSize, FootprintCells);
	for (const FIntVector& Cell : FootprintCells)
	{
		OccupiedCells.Add(Cell, Placement.PlacementId);
	}

	PlacedDataMap.Add(Placement.PlacementId, Placement);
	SpawnedModuleActors.Add(Placement.PlacementId, ModuleActor);

	return Placement.PlacementId;
}

bool AOSShipBuilder::RemoveModule(int32 PlacementId)
{
	const FOSModulePlacement* PlacementPtr = PlacedDataMap.Find(PlacementId);
	if (!PlacementPtr)
	{
		return false;
	}

	PushUndoSnapshot();

	const UOSModuleDataAsset* ModuleData = FindModuleData(PlacementPtr->ModuleId);
	if (ModuleData)
	{
		const FIntVector RotatedSize = ModuleData->GetRotatedGridSize(PlacementPtr->YawSteps);
		TArray<FIntVector> FootprintCells;
		GatherFootprintCells(PlacementPtr->GridOrigin, RotatedSize, FootprintCells);
		for (const FIntVector& Cell : FootprintCells)
		{
			if (const int32* OwnerId = OccupiedCells.Find(Cell))
			{
				if (*OwnerId == PlacementId)
				{
					OccupiedCells.Remove(Cell);
				}
			}
		}
	}
	else
	{
		// Defensive cleanup if module catalog changed.
		for (auto It = OccupiedCells.CreateIterator(); It; ++It)
		{
			if (It.Value() == PlacementId)
			{
				It.RemoveCurrent();
			}
		}
	}

	if (TObjectPtr<AOSModuleActor>* ActorPtr = SpawnedModuleActors.Find(PlacementId))
	{
		if (ActorPtr->Get())
		{
			ActorPtr->Get()->Destroy();
		}
		SpawnedModuleActors.Remove(PlacementId);
	}

	PlacedDataMap.Remove(PlacementId);
	RecalculateStats();
	return true;
}

bool AOSShipBuilder::RemoveModuleAtCell(FIntVector CellCoord)
{
	if (const int32* PlacementIdPtr = OccupiedCells.Find(CellCoord))
	{
		return RemoveModule(*PlacementIdPtr);
	}
	return false;
}

int32 AOSShipBuilder::RemoveModuleAtCellMirrored(FIntVector CellCoord)
{
	int32 RemovedCount = 0;
	const FIntVector MirrorCell(CellCoord.X, -CellCoord.Y, CellCoord.Z);

	int32 PrimaryId = INDEX_NONE;
	if (const int32* FoundPrimary = OccupiedCells.Find(CellCoord))
	{
		PrimaryId = *FoundPrimary;
	}

	int32 MirrorId = INDEX_NONE;
	if (const int32* FoundMirror = OccupiedCells.Find(MirrorCell))
	{
		MirrorId = *FoundMirror;
	}

	if (PrimaryId == INDEX_NONE && MirrorId == INDEX_NONE)
	{
		return 0;
	}

	// Record a single atomic undo step for mirrored deletion.
	PushUndoSnapshot();
	TGuardValue<bool> SuppressUndoGuard(bSuppressUndoRecording, true);

	if (PrimaryId != INDEX_NONE && RemoveModule(PrimaryId))
	{
		RemovedCount++;
	}

	if (MirrorId != INDEX_NONE && MirrorId != PrimaryId && RemoveModule(MirrorId))
	{
		RemovedCount++;
	}

	return RemovedCount;
}

bool AOSShipBuilder::ShiftAllModules(FIntVector GridDelta, FString& OutFailReason)
{
	if (PlacedDataMap.Num() == 0)
	{
		OutFailReason = TEXT("No modules to move.");
		return false;
	}

	if (GridDelta == FIntVector::ZeroValue)
	{
		OutFailReason.Reset();
		return true;
	}

	// 1. Validate that every single occupied cell stays inside build bounds after shifting.
	for (const auto& Pair : OccupiedCells)
	{
		const FIntVector NewCell = Pair.Key + GridDelta;
		if (!IsCellWithinBounds(NewCell))
		{
			OutFailReason = FString::Printf(TEXT("Cannot shift: cell (%d, %d, %d) exceeds build bounds (+/-%d)."),
				NewCell.X, NewCell.Y, NewCell.Z, MaxGridExtent);
			return false;
		}
	}

	PushUndoSnapshot();

	// 2. Apply shift to placement records, rebuild OccupiedCells, and move spawned actors in place.
	OccupiedCells.Reset();
	for (auto& Pair : PlacedDataMap)
	{
		const int32 PlacementId = Pair.Key;
		FOSModulePlacement& Placement = Pair.Value;
		Placement.GridOrigin += GridDelta;

		const UOSModuleDataAsset* ModuleData = FindModuleData(Placement.ModuleId);
		const FIntVector RotatedSize = ModuleData
			? ModuleData->GetRotatedGridSize(Placement.YawSteps)
			: FIntVector(1, 1, 1);

		TArray<FIntVector> Cells;
		GatherFootprintCells(Placement.GridOrigin, RotatedSize, Cells);
		for (const FIntVector& Cell : Cells)
		{
			OccupiedCells.Add(Cell, PlacementId);
		}

		if (TObjectPtr<AOSModuleActor>* ActorPtr = SpawnedModuleActors.Find(PlacementId))
		{
			if (AOSModuleActor* ModuleActor = ActorPtr->Get())
			{
				const FVector NewWorldCenter = GridToWorldCenter(Placement.GridOrigin, RotatedSize);
				ModuleActor->UpdateGridOrigin(Placement.GridOrigin);
				ModuleActor->SetActorLocation(NewWorldCenter);
			}
		}
	}

	OutFailReason.Reset();
	return true;
}

bool AOSShipBuilder::GetShipGridBounds(FIntVector& OutMinCell, FIntVector& OutMaxCell) const
{
	if (OccupiedCells.Num() == 0)
	{
		OutMinCell = FIntVector::ZeroValue;
		OutMaxCell = FIntVector::ZeroValue;
		return false;
	}

	bool bFirst = true;
	for (const auto& Pair : OccupiedCells)
	{
		const FIntVector& Cell = Pair.Key;
		if (bFirst)
		{
			OutMinCell = Cell;
			OutMaxCell = Cell;
			bFirst = false;
		}
		else
		{
			OutMinCell.X = FMath::Min(OutMinCell.X, Cell.X);
			OutMinCell.Y = FMath::Min(OutMinCell.Y, Cell.Y);
			OutMinCell.Z = FMath::Min(OutMinCell.Z, Cell.Z);
			OutMaxCell.X = FMath::Max(OutMaxCell.X, Cell.X);
			OutMaxCell.Y = FMath::Max(OutMaxCell.Y, Cell.Y);
			OutMaxCell.Z = FMath::Max(OutMaxCell.Z, Cell.Z);
		}
	}
	return true;
}

bool AOSShipBuilder::CenterShipInGrid(FString& OutFailReason, bool bCenterZ)
{
	FIntVector MinCell = FIntVector::ZeroValue;
	FIntVector MaxCell = FIntVector::ZeroValue;
	if (!GetShipGridBounds(MinCell, MaxCell))
	{
		OutFailReason = TEXT("No modules to center.");
		return false;
	}

	// Enclosing bounding-rectangle center in discrete grid coordinates -> align to hangar center (X=0, Y=0), preserving Z by default.
	const FIntVector BoxCenter(
		FMath::FloorToInt((MinCell.X + MaxCell.X) * 0.5f),
		FMath::FloorToInt((MinCell.Y + MaxCell.Y) * 0.5f),
		bCenterZ ? FMath::FloorToInt((MinCell.Z + MaxCell.Z) * 0.5f) : 0);

	const FIntVector ShiftDelta(-BoxCenter.X, -BoxCenter.Y, -BoxCenter.Z);
	return ShiftAllModules(ShiftDelta, OutFailReason);
}

void AOSShipBuilder::ClearAllModules()
{
	if (PlacedDataMap.Num() > 0)
	{
		PushUndoSnapshot();
	}

	for (auto& Pair : SpawnedModuleActors)
	{
		if (Pair.Value)
		{
			Pair.Value->Destroy();
		}
	}

	SpawnedModuleActors.Reset();
	PlacedDataMap.Reset();
	OccupiedCells.Reset();
	NextPlacementId = 1;

	RecalculateStats();
}

void AOSShipBuilder::PushUndoSnapshot()
{
	if (bSuppressUndoRecording)
	{
		return;
	}

	UndoStack.Add(ExportBlueprintData());
	const int32 SafeMax = FMath::Max(1, MaxUndoHistory);
	if (UndoStack.Num() > SafeMax)
	{
		UndoStack.RemoveAt(0, UndoStack.Num() - SafeMax);
	}
	RedoStack.Reset();
}

bool AOSShipBuilder::RestoreBlueprintSnapshotInternal(const FOSShipBlueprintData& Snapshot, FString& OutError)
{
	TGuardValue<bool> SuppressUndoGuard(bSuppressUndoRecording, true);

	ClearAllModules();
	ShipName = Snapshot.ShipName;

	int32 MaxRestoredId = 0;
	for (const FOSModulePlacement& Entry : Snapshot.Placements)
	{
		const UOSModuleDataAsset* ModuleData = FindModuleData(Entry.ModuleId);
		if (!ModuleData)
		{
			OutError = FString::Printf(TEXT("Blueprint references unknown ModuleId '%s'."), *Entry.ModuleId.ToString());
			UE_LOG(LogOSShip, Error, TEXT("%s"), *OutError);
			ClearAllModules();
			return false;
		}

		FOSModulePlacement Sanitized = Entry;
		if (Sanitized.PlacementId <= 0 || PlacedDataMap.Contains(Sanitized.PlacementId))
		{
			Sanitized.PlacementId = ++MaxRestoredId;
		}
		else
		{
			MaxRestoredId = FMath::Max(MaxRestoredId, Sanitized.PlacementId);
		}

		if (PlaceModuleInternal(ModuleData, Sanitized) == INDEX_NONE)
		{
			OutError = FString::Printf(TEXT("Failed to spawn ModuleId '%s' during restore."), *Sanitized.ModuleId.ToString());
			ClearAllModules();
			return false;
		}
	}

	NextPlacementId = MaxRestoredId + 1;
	RecalculateStats();
	OutError.Reset();
	return true;
}

bool AOSShipBuilder::Undo()
{
	if (UndoStack.Num() == 0)
	{
		return false;
	}

	RedoStack.Add(ExportBlueprintData());
	const FOSShipBlueprintData PreviousState = UndoStack.Pop();

	FString RestoreError;
	if (!RestoreBlueprintSnapshotInternal(PreviousState, RestoreError))
	{
		UE_LOG(LogOSShip, Error, TEXT("Undo failed: %s"), *RestoreError);
		return false;
	}
	return true;
}

bool AOSShipBuilder::Redo()
{
	if (RedoStack.Num() == 0)
	{
		return false;
	}

	UndoStack.Add(ExportBlueprintData());
	const FOSShipBlueprintData NextState = RedoStack.Pop();

	FString RestoreError;
	if (!RestoreBlueprintSnapshotInternal(NextState, RestoreError))
	{
		UE_LOG(LogOSShip, Error, TEXT("Redo failed: %s"), *RestoreError);
		return false;
	}
	return true;
}

void AOSShipBuilder::ClearUndoHistory()
{
	UndoStack.Reset();
	RedoStack.Reset();
}

void AOSShipBuilder::RecalculateStats()
{
	FOSShipStats Stats;

	for (const auto& Pair : PlacedDataMap)
	{
		const int32 PlacementId = Pair.Key;
		const FOSModulePlacement& Placement = Pair.Value;

		const UOSModuleDataAsset* Data = FindModuleData(Placement.ModuleId);
		if (!Data)
		{
			continue;
		}

		// Mass always counts even for destroyed husks; functional output requires intact module.
		Stats.ModuleCount++;
		Stats.TotalMass += Data->Mass;
		Stats.TotalMaxHP += Data->MaxHP;

		const TObjectPtr<AOSModuleActor>* ActorPtr = SpawnedModuleActors.Find(PlacementId);
		const bool bIntact = !ActorPtr || !ActorPtr->Get() || !ActorPtr->Get()->IsDestroyed();
		if (!bIntact)
		{
			continue;
		}

		Stats.PowerGenerated += Data->PowerGeneration;
		Stats.PowerConsumed += Data->PowerConsumption;
		Stats.TotalCargoCapacity += Data->CargoCapacity;

		if (Data->Category == EOSModuleCategory::Interior)
		{
			Stats.bHasCockpit = true;
		}

		if (Data->Category == EOSModuleCategory::Thruster && Data->ThrustForce > 0.0f)
		{
			const FVector Dir = Data->GetShipThrustDirection(Placement.YawSteps);
			const FVector ForceVec = Dir * Data->ThrustForce;

			if (ForceVec.X > 0.0f) Stats.ThrustPositive.X += ForceVec.X; else Stats.ThrustNegative.X += -ForceVec.X;
			if (ForceVec.Y > 0.0f) Stats.ThrustPositive.Y += ForceVec.Y; else Stats.ThrustNegative.Y += -ForceVec.Y;
			if (ForceVec.Z > 0.0f) Stats.ThrustPositive.Z += ForceVec.Z; else Stats.ThrustNegative.Z += -ForceVec.Z;
		}
	}

	Stats.NetPower = Stats.PowerGenerated - Stats.PowerConsumed;

	if (Stats.ModuleCount <= 12 && Stats.TotalMass <= 2000.0f)
	{
		Stats.SizeClass = EOSShipSizeClass::Small;
	}
	else if (Stats.ModuleCount <= 30 && Stats.TotalMass <= 6000.0f)
	{
		Stats.SizeClass = EOSShipSizeClass::Medium;
	}
	else
	{
		Stats.SizeClass = EOSShipSizeClass::Large;
	}

	Stats.bIsValidForFlight = Stats.bHasCockpit && (Stats.NetPower >= 0.0f) && (Stats.ThrustPositive.X > KINDA_SMALL_NUMBER);

	CurrentStats = Stats;
	OnShipStatsUpdated.Broadcast(CurrentStats);
}

FOSShipBlueprintData AOSShipBuilder::ExportBlueprintData() const
{
	FOSShipBlueprintData Blueprint;
	Blueprint.ShipName = ShipName;
	Blueprint.Placements.Reserve(PlacedDataMap.Num());

	for (const auto& Pair : PlacedDataMap)
	{
		Blueprint.Placements.Add(Pair.Value);
	}

	Blueprint.Placements.Sort([](const FOSModulePlacement& A, const FOSModulePlacement& B)
	{
		return A.PlacementId < B.PlacementId;
	});

	return Blueprint;
}

bool AOSShipBuilder::ExportBlueprintToJson(FString& OutJson) const
{
	const FOSShipBlueprintData Blueprint = ExportBlueprintData();
	return FJsonObjectConverter::UStructToJsonObjectString(Blueprint, OutJson);
}

bool AOSShipBuilder::ImportBlueprintFromJson(const FString& InJson, FString& OutError)
{
	FOSShipBlueprintData Blueprint;
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(InJson, &Blueprint))
	{
		OutError = TEXT("Failed to parse ship blueprint JSON.");
		UE_LOG(LogOSShip, Error, TEXT("%s"), *OutError);
		return false;
	}

	// Pre-validate all entries before mutating the current ship or undo stack.
	TSet<FIntVector> ValidatedCells;
	for (const FOSModulePlacement& Entry : Blueprint.Placements)
	{
		const UOSModuleDataAsset* ModuleData = FindModuleData(Entry.ModuleId);
		if (!ModuleData)
		{
			OutError = FString::Printf(TEXT("Blueprint references unknown ModuleId '%s'."), *Entry.ModuleId.ToString());
			UE_LOG(LogOSShip, Error, TEXT("%s"), *OutError);
			return false;
		}

		const FIntVector RotatedSize = ModuleData->GetRotatedGridSize(Entry.YawSteps);
		TArray<FIntVector> Cells;
		GatherFootprintCells(Entry.GridOrigin, RotatedSize, Cells);
		for (const FIntVector& Cell : Cells)
		{
			if (!IsCellWithinBounds(Cell) || ValidatedCells.Contains(Cell))
			{
				OutError = FString::Printf(TEXT("Invalid or overlapping placement for ModuleId '%s' at (%d,%d,%d)."),
					*Entry.ModuleId.ToString(), Cell.X, Cell.Y, Cell.Z);
				UE_LOG(LogOSShip, Error, TEXT("%s"), *OutError);
				return false;
			}
			ValidatedCells.Add(Cell);
		}
	}

	PushUndoSnapshot();
	return RestoreBlueprintSnapshotInternal(Blueprint, OutError);
}

FIntVector AOSShipBuilder::WorldToGridCoord(const FVector& WorldLocation) const
{
	const FVector LocalPos = GetActorTransform().InverseTransformPosition(WorldLocation);
	return FIntVector(
		FMath::FloorToInt(LocalPos.X / GridCellSize),
		FMath::FloorToInt(LocalPos.Y / GridCellSize),
		FMath::FloorToInt(LocalPos.Z / GridCellSize));
}

FVector AOSShipBuilder::GridToWorldCenter(const FIntVector& GridOrigin, const FIntVector& RotatedGridSize) const
{
	const FVector LocalCenter(
		(GridOrigin.X + FMath::Max(1, RotatedGridSize.X) * 0.5f) * GridCellSize,
		(GridOrigin.Y + FMath::Max(1, RotatedGridSize.Y) * 0.5f) * GridCellSize,
		(GridOrigin.Z + FMath::Max(1, RotatedGridSize.Z) * 0.5f) * GridCellSize);
	return GetActorTransform().TransformPosition(LocalCenter);
}

void AOSShipBuilder::GatherFootprintCells(const FIntVector& GridOrigin, const FIntVector& RotatedSize, TArray<FIntVector>& OutCells) const
{
	OutCells.Reset(RotatedSize.X * RotatedSize.Y * RotatedSize.Z);
	for (int32 dx = 0; dx < RotatedSize.X; ++dx)
	{
		for (int32 dy = 0; dy < RotatedSize.Y; ++dy)
		{
			for (int32 dz = 0; dz < RotatedSize.Z; ++dz)
			{
				OutCells.Add(FIntVector(GridOrigin.X + dx, GridOrigin.Y + dy, GridOrigin.Z + dz));
			}
		}
	}
}

bool AOSShipBuilder::IsCellWithinBounds(const FIntVector& Cell) const
{
	return FMath::Abs(Cell.X) <= MaxGridExtent
		&& FMath::Abs(Cell.Y) <= MaxGridExtent
		&& FMath::Abs(Cell.Z) <= MaxGridExtent;
}

bool AOSShipBuilder::HasAdjacentOccupiedCell(const TArray<FIntVector>& CandidateCells) const
{
	static const FIntVector Directions[6] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};

	for (const FIntVector& Cell : CandidateCells)
	{
		for (const FIntVector& Dir : Directions)
		{
			if (OccupiedCells.Contains(Cell + Dir))
			{
				return true;
			}
		}
	}
	return false;
}

void AOSShipBuilder::HandleModuleDestroyed(AOSModuleActor* DestroyedModule)
{
	RecalculateStats();
}
