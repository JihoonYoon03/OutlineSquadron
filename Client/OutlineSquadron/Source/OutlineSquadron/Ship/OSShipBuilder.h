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

	/** Validates whether a module can be placed at GridOrigin with YawSteps. */
	UFUNCTION(BlueprintPure, Category = "Ship|Builder")
	bool CanPlaceModule(FName ModuleId, FIntVector GridOrigin, uint8 YawSteps, FString& OutFailReason) const;

	/** Attempts to place and spawn a module on the grid. Returns PlacementId on success, INDEX_NONE on failure. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	int32 TryPlaceModule(FName ModuleId, FIntVector GridOrigin, uint8 YawSteps, FString& OutFailReason);

	/** Removes a placed module by PlacementId. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	bool RemoveModule(int32 PlacementId);

	/** Removes whichever module currently occupies CellCoord. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	bool RemoveModuleAtCell(FIntVector CellCoord);

	/** Destroys all spawned modules and resets the grid state. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Builder")
	void ClearAllModules();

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

	int32 NextPlacementId = 1;
};
