#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Ship/OSShipTypes.h"
#include "OSShipBuilder.generated.h"

class AOSModuleActor;
class UOSModuleDataAsset;
class USceneComponent;
class UStaticMesh;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOSOnShipStatsUpdated, const FOSShipStats&, NewStats);

/**
 * 3D grid-snapped modular ship builder & blueprint serializer.
 * Handles cell occupancy validation, adjacency checks, directional thrust/power/mass stats,
 * and JSON blueprint export/import (used for DB save/load and runtime ship spawning).
 */
UCLASS(Blueprintable)
class OUTLINESQUADRON_API AOSShipBuilder : public AActor
{
	GENERATED_BODY()

public:
	AOSShipBuilder();

	/** Registers a module DataAsset at runtime so it can be placed and deserialized by ModuleId. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void RegisterModuleData(UOSModuleDataAsset* ModuleData);

	/** Looks up a registered module DataAsset by ModuleId. */
	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	const UOSModuleDataAsset* FindModuleData(FName ModuleId) const;

	/** Returns all registered ModuleIds in catalog registration order. */
	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	void GetRegisteredModuleIds(TArray<FName>& OutModuleIds) const;

	/** Returns how many modules are currently placed. */
	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	int32 GetPlacedModuleCount() const { return PlacedDataMap.Num(); }

	/** Looks up a spawned module actor by PlacementId (used for damage sync and unit tests). */
	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	AOSModuleActor* FindModuleActorById(int32 PlacementId) const;

	/** Computes the grid cell inside (bInsideCell=true) or adjacent outside (false) a hit face. */
	UFUNCTION(BlueprintPure, Category = "Ship|Grid")
	FIntVector ComputeCellFromHit(const FVector& HitLocation, const FVector& HitNormal, bool bInsideCell) const;

	/** Computes a multi-cell-safe GridOrigin snapped flush against the hit surface face. */
	UFUNCTION(BlueprintPure, Category = "Ship|Grid")
	FIntVector ComputeSnapOriginFromHit(const FVector& HitLocation, const FVector& HitNormal, FName ModuleId, uint8 YawSteps) const;

	/** Returns the fallback cube mesh used for graybox prototyping. */
	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	UStaticMesh* GetFallbackCubeMesh() const { return FallbackCubeMesh.Get(); }

	/** Validates whether a module can be placed at GridOrigin with YawSteps. */
	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	bool CanPlaceModule(FName ModuleId, FIntVector GridOrigin, uint8 YawSteps, FString& OutFailReason) const;

	/** Attempts to place and spawn a module on the grid. Returns PlacementId on success, INDEX_NONE on failure. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	int32 TryPlaceModule(FName ModuleId, FIntVector GridOrigin, uint8 YawSteps, FString& OutFailReason);

	/** Computes the build-space center (Y=0 plane) mirrored GridOrigin and YawSteps for a placement. */
	UFUNCTION(BlueprintPure, Category = "Ship|Grid")
	void ComputeMirroredPlacement(FName ModuleId, FIntVector GridOrigin, uint8 YawSteps, FIntVector& OutMirrorOrigin, uint8& OutMirrorYawSteps) const;

	/** Returns true if a module placed at GridOrigin overlaps with its own Y=0 mirrored footprint. */
	UFUNCTION(BlueprintPure, Category = "Ship|Grid")
	bool DoesPlacementOverlapMirror(FName ModuleId, FIntVector GridOrigin, uint8 YawSteps) const;

	/** Places a module and, when non-overlapping and valid, its Y=0 build-space mirror simultaneously. Returns number placed (0, 1, or 2). */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	int32 TryPlaceModuleMirrored(FName ModuleId, FIntVector GridOrigin, uint8 YawSteps, int32& OutPrimaryId, int32& OutMirrorId, FString& OutFailReason);

	/** Removes a placed module by PlacementId. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	bool RemoveModule(int32 PlacementId);

	/** Removes whichever module currently occupies CellCoord. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	bool RemoveModuleAtCell(FIntVector CellCoord);

	/** Removes the module at CellCoord and also its Y=0 mirrored counterpart if present. Returns number removed (0, 1, or 2). */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	int32 RemoveModuleAtCellMirrored(FIntVector CellCoord);

	/** Shifts the entire assembled ship by GridDelta cells if all modules remain inside build bounds. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	bool ShiftAllModules(FIntVector GridDelta, FString& OutFailReason);

	/** Computes the axis-aligned bounding box (min/max occupied cell coordinates) of the entire ship. */
	UFUNCTION(BlueprintPure, Category = "Ship|Grid")
	bool GetShipGridBounds(FIntVector& OutMinCell, FIntVector& OutMaxCell) const;

	/** Shifts the entire ship so the center of its enclosing bounding rectangle aligns with hangar center (0, 0). Set bCenterZ=true to also center Z. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	bool CenterShipInGrid(FString& OutFailReason, bool bCenterZ = false);

	/** Destroys all spawned modules and resets the grid state. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void ClearAllModules();

	/** Reverts the last ship-editing action (place, mirror place, delete, shift, center, clear). */
	UFUNCTION(BlueprintCallable, Category = "Ship|History")
	bool Undo();

	/** Re-applies the last undone ship-editing action. */
	UFUNCTION(BlueprintCallable, Category = "Ship|History")
	bool Redo();

	UFUNCTION(BlueprintPure, Category = "Ship|History")
	bool CanUndo() const { return UndoStack.Num() > 0; }

	UFUNCTION(BlueprintPure, Category = "Ship|History")
	bool CanRedo() const { return RedoStack.Num() > 0; }

	UFUNCTION(BlueprintPure, Category = "Ship|History")
	int32 GetUndoCount() const { return UndoStack.Num(); }

	UFUNCTION(BlueprintPure, Category = "Ship|History")
	int32 GetRedoCount() const { return RedoStack.Num(); }

	UFUNCTION(BlueprintCallable, Category = "Ship|History")
	void ClearUndoHistory();

	/** Recomputes mass, power budget, directional thrust, HP, cargo, and size class from intact modules. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void RecalculateStats();

	/** Returns the current serializable blueprint data struct. */
	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	FOSShipBlueprintData ExportBlueprintData() const;

	/** Serializes the current assembled ship to JSON text. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	bool ExportBlueprintToJson(FString& OutJson) const;

	/** Clears the current ship and reconstructs all modules from a JSON blueprint string. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	bool ImportBlueprintFromJson(const FString& InJson, FString& OutError);

	/** Converts a world-space location to the nearest discrete 3D grid cell coordinate. */
	UFUNCTION(BlueprintPure, Category = "Ship|Grid")
	FIntVector WorldToGridCoord(const FVector& WorldLocation) const;

	/** Returns the world-space center of a module footprint starting at GridOrigin. */
	UFUNCTION(BlueprintPure, Category = "Ship|Grid")
	FVector GridToWorldCenter(const FIntVector& GridOrigin, const FIntVector& RotatedGridSize) const;

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	const FOSShipStats& GetCurrentStats() const { return CurrentStats; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	float GetGridCellSize() const { return GridCellSize; }

	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	int32 GetMaxGridExtent() const { return MaxGridExtent; }

	UPROPERTY(BlueprintAssignable, Category = "Ship|Builder")
	FOSOnShipStatsUpdated OnShipStatsUpdated;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> BuilderRoot;

	/** Ship display name stored in exported blueprint data. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Builder")
	FString ShipName = TEXT("Outline Prototype");

	/** Size of a single 3D grid cell in centimeters (default 200cm = 2m). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ship|Grid", meta = (ClampMin = "50.0"))
	float GridCellSize = 200.0f;

	/** Half-extent limit of the buildable grid in each axis (-MaxGridExtent .. +MaxGridExtent). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ship|Grid", meta = (ClampMin = "2", ClampMax = "64"))
	int32 MaxGridExtent = 16;

	/** Maximum number of undo/redo snapshots retained in memory. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ship|History", meta = (ClampMin = "1", ClampMax = "500"))
	int32 MaxUndoHistory = 100;

	/** When true, modules after the first must touch at least one face of an existing module. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Grid")
	bool bRequireAdjacency = true;

	/** Optional actor subclass for spawned modules (defaults to AOSModuleActor). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Builder")
	TSubclassOf<AOSModuleActor> ModuleActorClass;

	/** Fallback static mesh used when a ModuleDataAsset has no mesh assigned yet (graybox prototyping). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Builder")
	TObjectPtr<UStaticMesh> FallbackCubeMesh;

	/** Module catalog configured in the editor; indexed into ModuleCatalogMap at BeginPlay. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ship|Catalog")
	TArray<TObjectPtr<UOSModuleDataAsset>> RegisteredModules;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	FOSShipStats CurrentStats;

private:
	void RebuildCatalogMap();
	void GatherFootprintCells(const FIntVector& GridOrigin, const FIntVector& RotatedSize, TArray<FIntVector>& OutCells) const;
	bool IsCellWithinBounds(const FIntVector& Cell) const;
	bool HasAdjacentOccupiedCell(const TArray<FIntVector>& CandidateCells) const;
	int32 PlaceModuleInternal(const UOSModuleDataAsset* ModuleData, const FOSModulePlacement& Placement);
	void PushUndoSnapshot();
	bool RestoreBlueprintSnapshotInternal(const FOSShipBlueprintData& Snapshot, FString& OutError);

	UFUNCTION()
	void HandleModuleDestroyed(AOSModuleActor* DestroyedModule);

	UPROPERTY()
	TMap<FName, TObjectPtr<UOSModuleDataAsset>> ModuleCatalogMap;

	/** Grid cell -> PlacementId occupancy lookup for O(cells) overlap checks. */
	TMap<FIntVector, int32> OccupiedCells;

	UPROPERTY()
	TMap<int32, FOSModulePlacement> PlacedDataMap;

	UPROPERTY()
	TMap<int32, TObjectPtr<AOSModuleActor>> SpawnedModuleActors;

	TArray<FOSShipBlueprintData> UndoStack;
	TArray<FOSShipBlueprintData> RedoStack;
	bool bSuppressUndoRecording = false;

	int32 NextPlacementId = 1;
};
