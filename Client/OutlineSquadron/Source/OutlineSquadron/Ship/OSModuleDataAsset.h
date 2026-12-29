#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Ship/OSShipTypes.h"
#include "OSModuleDataAsset.generated.h"

class UStaticMesh;

/**
 * Static definition for a modular ship part (mesh, grid footprint, mass, power, thrust, HP).
 */
UCLASS(BlueprintType)
class OUTLINESQUADRON_API UOSModuleDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Unique identifier shared with Server and Shared/Data master tables. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	FName ModuleId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	EOSModuleCategory Category = EOSModuleCategory::Armor;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	EOSManufacturer Manufacturer = EOSManufacturer::Balanced;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity", meta = (ClampMin = "1", ClampMax = "5"))
	int32 Tier = 1;

	/** Number of grid cells occupied in local (X, Y, Z) when YawSteps == 0. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grid", meta = (ClampMin = "1"))
	FIntVector GridSize = FIntVector(1, 1, 1);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats", meta = (ClampMin = "0.1"))
	float Mass = 100.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats", meta = (ClampMin = "1.0"))
	float MaxHP = 250.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats|Power", meta = (ClampMin = "0.0"))
	float PowerGeneration = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats|Power", meta = (ClampMin = "0.0"))
	float PowerConsumption = 10.0f;

	/**
	 * Local push direction applied to the ship when this thruster fires (e.g., (+1,0,0) pushes forward).
	 * Rotated automatically by the module's placement YawSteps.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats|Thruster")
	FVector LocalThrustDirection = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats|Thruster", meta = (ClampMin = "0.0"))
	float ThrustForce = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats|Storage", meta = (ClampMin = "0.0"))
	float CargoCapacity = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
	TObjectPtr<UStaticMesh> ModuleMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
	TObjectPtr<UStaticMesh> DestroyedMesh;

	/** Optional local offset to align asymmetric/off-center 3D models cleanly inside GridSize cells. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
	FVector MeshVisualOffset = FVector::ZeroVector;

	/** Optional scale multiplier for imported 3D module meshes (default 1,1,1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
	FVector MeshVisualScale = FVector::OneVector;

	/** Returns the grid footprint after applying discrete 90-degree Z-axis rotation steps. */
	UFUNCTION(BlueprintPure, Category = "Ship|Module")
	FIntVector GetRotatedGridSize(uint8 YawSteps) const;

	/** Returns normalized ship-space thrust direction after applying placement YawSteps. */
	UFUNCTION(BlueprintPure, Category = "Ship|Module")
	FVector GetShipThrustDirection(uint8 YawSteps) const;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
};
