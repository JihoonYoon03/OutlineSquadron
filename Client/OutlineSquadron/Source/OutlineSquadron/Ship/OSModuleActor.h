#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Ship/OSShipTypes.h"
#include "OSModuleActor.generated.h"

class UMaterialInstanceDynamic;
class UOSModuleDataAsset;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOSOnModuleDestroyed, AOSModuleActor*, DestroyedModule);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOSOnModuleHPChanged, AOSModuleActor*, Module, float, NewHP);

/**
 * Runtime actor representing a single placed module on a ship.
 * Holds per-module HP and destroyed state for part-destruction gameplay.
 */
UCLASS(Blueprintable)
class OUTLINESQUADRON_API AOSModuleActor : public AActor
{
	GENERATED_BODY()

public:
	AOSModuleActor();

	/** Initializes visual mesh, grid footprint scaling (if fallback cube), and HP from DataAsset. */
	void InitializeFromData(
		const UOSModuleDataAsset* InModuleData,
		const FOSModulePlacement& InPlacement,
		float GridCellSize,
		UStaticMesh* FallbackCubeMesh = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Ship|Module")
	float ApplyModuleDamage(float DamageAmount);

	UFUNCTION(BlueprintCallable, Category = "Ship|Module")
	float RepairModule(float RepairAmount);

	UFUNCTION(BlueprintPure, Category = "Ship|Module")
	const UOSModuleDataAsset* GetModuleData() const { return ModuleData; }

	UFUNCTION(BlueprintPure, Category = "Ship|Module")
	const FOSModulePlacement& GetPlacement() const { return Placement; }

	/** Updates cached GridOrigin when the parent ship builder shifts the entire ship. */
	void UpdateGridOrigin(FIntVector NewGridOrigin) { Placement.GridOrigin = NewGridOrigin; }

	UFUNCTION(BlueprintPure, Category = "Ship|Module")
	int32 GetPlacementId() const { return Placement.PlacementId; }

	UFUNCTION(BlueprintPure, Category = "Ship|Module")
	float GetCurrentHP() const { return CurrentHP; }

	UFUNCTION(BlueprintPure, Category = "Ship|Module")
	float GetMaxHP() const { return MaxHP; }

	UFUNCTION(BlueprintPure, Category = "Ship|Module")
	bool IsDestroyed() const { return bIsDestroyed; }

	/** Returns a distinct graybox debug color for each module category. */
	UFUNCTION(BlueprintPure, Category = "Ship|Module")
	static FLinearColor GetCategoryDebugColor(EOSModuleCategory Category);

	UPROPERTY(BlueprintAssignable, Category = "Ship|Module")
	FOSOnModuleDestroyed OnModuleDestroyed;

	UPROPERTY(BlueprintAssignable, Category = "Ship|Module")
	FOSOnModuleHPChanged OnModuleHPChanged;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Module")
	TObjectPtr<const UOSModuleDataAsset> ModuleData;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Module")
	FOSModulePlacement Placement;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Module")
	float CurrentHP = 100.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Module")
	float MaxHP = 100.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Module")
	bool bIsDestroyed = false;

private:
	void UpdateVisualForDamageState();
	void ApplyTintColor(const FLinearColor& Color);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DynamicMaterial;
};
