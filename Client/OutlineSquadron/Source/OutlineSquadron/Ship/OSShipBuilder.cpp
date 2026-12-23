#include "Ship/OSShipBuilder.h"

#include "Components/SceneComponent.h"
#include "Core/OSLog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "JsonObjectConverter.h"
#include "Ship/OSModuleActor.h"
#include "Ship/OSModuleDataAsset.h"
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

void AOSShipBuilder::ClearAllModules()
{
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

	Stats.bIsValidForFlight = Stats.bHasCockpit && (Stats.NetPower >= 0.0f) && (Stats.ThrustPositive.X > 0.0f);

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

	ClearAllModules();
	ShipName = Blueprint.ShipName;

	int32 MaxImportedId = 0;
	for (const FOSModulePlacement& Entry : Blueprint.Placements)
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
			Sanitized.PlacementId = ++MaxImportedId;
		}
		else
		{
			MaxImportedId = FMath::Max(MaxImportedId, Sanitized.PlacementId);
		}

		// Validate overlap without forcing strict insertion-order adjacency during import.
		const FIntVector RotatedSize = ModuleData->GetRotatedGridSize(Sanitized.YawSteps);
		TArray<FIntVector> Cells;
		GatherFootprintCells(Sanitized.GridOrigin, RotatedSize, Cells);
		for (const FIntVector& Cell : Cells)
		{
			if (!IsCellWithinBounds(Cell) || OccupiedCells.Contains(Cell))
			{
				OutError = FString::Printf(TEXT("Invalid or overlapping placement for ModuleId '%s' at (%d,%d,%d)."),
					*Sanitized.ModuleId.ToString(), Cell.X, Cell.Y, Cell.Z);
				UE_LOG(LogOSShip, Error, TEXT("%s"), *OutError);
				ClearAllModules();
				return false;
			}
		}

		if (PlaceModuleInternal(ModuleData, Sanitized) == INDEX_NONE)
		{
			OutError = FString::Printf(TEXT("Failed to spawn ModuleId '%s' during import."), *Sanitized.ModuleId.ToString());
			ClearAllModules();
			return false;
		}
	}

	NextPlacementId = MaxImportedId + 1;
	RecalculateStats();
	OutError.Reset();
	return true;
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
