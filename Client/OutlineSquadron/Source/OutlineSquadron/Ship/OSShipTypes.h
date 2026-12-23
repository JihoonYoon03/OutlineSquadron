#pragma once

#include "CoreMinimal.h"
#include "OSShipTypes.generated.h"

/**
 * Functional category of a modular ship part.
 */
UENUM(BlueprintType)
enum class EOSModuleCategory : uint8
{
	Generator   UMETA(DisplayName = "Generator"),
	Thruster    UMETA(DisplayName = "Thruster"),
	Weapon      UMETA(DisplayName = "Weapon"),
	Storage     UMETA(DisplayName = "Storage"),
	Utility     UMETA(DisplayName = "Utility"),
	Armor       UMETA(DisplayName = "Armor"),
	Interior    UMETA(DisplayName = "Interior / Cockpit"),
	Docking     UMETA(DisplayName = "Docking / Assault")
};

/**
 * Manufacturer archetype affecting weight, durability, and weapon profiles.
 */
UENUM(BlueprintType)
enum class EOSManufacturer : uint8
{
	Balanced    UMETA(DisplayName = "Balanced"),
	Heavy       UMETA(DisplayName = "Heavy Armor"),
	Light       UMETA(DisplayName = "Light Mobility"),
	RapidFire   UMETA(DisplayName = "High ROF / Low Damage"),
	HighImpact  UMETA(DisplayName = "Low ROF / High Damage")
};

/**
 * Ship size classification derived from total mass and module count.
 */
UENUM(BlueprintType)
enum class EOSShipSizeClass : uint8
{
	Small       UMETA(DisplayName = "Small"),
	Medium      UMETA(DisplayName = "Medium"),
	Large       UMETA(DisplayName = "Large"),
	Capital     UMETA(DisplayName = "Capital (NPC)")
};

/**
 * Serializable placement entry for a single module inside a ship grid.
 * Stored in DB / sent over custom IOCP packets as part of a ship blueprint.
 */
USTRUCT(BlueprintType)
struct OUTLINESQUADRON_API FOSModulePlacement
{
	GENERATED_BODY()

	/** Unique runtime/blueprint instance ID used for per-part damage & repair sync. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Grid")
	int32 PlacementId = INDEX_NONE;

	/** Master data module identifier (matches UOSModuleDataAsset::ModuleId). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Grid")
	FName ModuleId = NAME_None;

	/** Minimum corner grid cell coordinate occupied by this module. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Grid")
	FIntVector GridOrigin = FIntVector::ZeroValue;

	/** Discrete 90-degree Z-axis rotation steps (0 = 0 deg, 1 = 90 deg, 2 = 180 deg, 3 = 270 deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Grid")
	uint8 YawSteps = 0;

	uint8 GetNormalizedYawSteps() const
	{
		return static_cast<uint8>(YawSteps & 3);
	}
};

/**
 * Serializable full ship blueprint data.
 */
USTRUCT(BlueprintType)
struct OUTLINESQUADRON_API FOSShipBlueprintData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Blueprint")
	FString ShipName = TEXT("Unnamed Vessel");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Blueprint")
	TArray<FOSModulePlacement> Placements;
};

/**
 * Aggregated runtime ship stats computed from all intact modules.
 */
USTRUCT(BlueprintType)
struct OUTLINESQUADRON_API FOSShipStats
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	int32 ModuleCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	float TotalMass = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	float PowerGenerated = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	float PowerConsumed = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	float NetPower = 0.0f;

	/** Directional thrust along ship +X (Forward), +Y (Right), +Z (Up). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	FVector ThrustPositive = FVector::ZeroVector;

	/** Directional thrust along ship -X (Reverse), -Y (Left), -Z (Down). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	FVector ThrustNegative = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	float TotalMaxHP = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	float TotalCargoCapacity = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	EOSShipSizeClass SizeClass = EOSShipSizeClass::Small;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	bool bHasCockpit = false;

	/** True when power budget is non-negative, cockpit exists, and forward thrust > 0. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Stats")
	bool bIsValidForFlight = false;
};
