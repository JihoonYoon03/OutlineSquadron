#include "Ship/OSModuleActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/OSLog.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Ship/OSModuleDataAsset.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	UMaterialInterface* LoadBasicShapeMaterial()
	{
		return LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
}

AOSModuleActor::AOSModuleActor()
{
	// AGENTS.md rule: disable Tick by default for 48-player fleet scalability.
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComponent"));
	MeshComponent->SetupAttachment(SceneRoot);
	MeshComponent->SetCollisionProfileName(TEXT("BlockAllDynamic"));
}

FLinearColor AOSModuleActor::GetCategoryDebugColor(EOSModuleCategory Category)
{
	switch (Category)
	{
	case EOSModuleCategory::Interior:  return FLinearColor(0.15f, 0.40f, 0.92f, 1.0f); // Blue (Cockpit)
	case EOSModuleCategory::Generator: return FLinearColor(0.96f, 0.65f, 0.05f, 1.0f); // Amber (Power)
	case EOSModuleCategory::Thruster:  return FLinearColor(0.92f, 0.22f, 0.22f, 1.0f); // Red (Thruster)
	case EOSModuleCategory::Weapon:    return FLinearColor(0.98f, 0.45f, 0.10f, 1.0f); // Orange (Weapon)
	case EOSModuleCategory::Storage:   return FLinearColor(0.08f, 0.72f, 0.50f, 1.0f); // Emerald (Cargo)
	case EOSModuleCategory::Utility:   return FLinearColor(0.05f, 0.72f, 0.84f, 1.0f); // Cyan (Utility)
	case EOSModuleCategory::Docking:   return FLinearColor(0.55f, 0.36f, 0.96f, 1.0f); // Violet (Docking)
	case EOSModuleCategory::Armor:
	default:                           return FLinearColor(0.38f, 0.44f, 0.52f, 1.0f); // Slate Gray (Armor)
	}
}

void AOSModuleActor::InitializeFromData(
	const UOSModuleDataAsset* InModuleData,
	const FOSModulePlacement& InPlacement,
	float GridCellSize,
	UStaticMesh* FallbackCubeMesh)
{
	ModuleData = InModuleData;
	Placement = InPlacement;
	Placement.YawSteps = InPlacement.GetNormalizedYawSteps();

	if (!ModuleData)
	{
		UE_LOG(LogOSShip, Warning, TEXT("AOSModuleActor::InitializeFromData called with null ModuleData."));
		return;
	}

	MaxHP = FMath::Max(1.0f, ModuleData->MaxHP);
	CurrentHP = MaxHP;
	bIsDestroyed = false;
	DynamicMaterial = nullptr;

	if (ModuleData->ModuleMesh)
	{
		MeshComponent->SetStaticMesh(ModuleData->ModuleMesh);
		MeshComponent->SetRelativeLocation(ModuleData->MeshVisualOffset);
		MeshComponent->SetRelativeScale3D(ModuleData->MeshVisualScale);
	}
	else if (FallbackCubeMesh)
	{
		// Engine basic cube is 100x100x100 cm; scale slightly smaller (0.96) so grid seams stay visible.
		MeshComponent->SetStaticMesh(FallbackCubeMesh);
		const FIntVector Size = FIntVector(
			FMath::Max(1, ModuleData->GridSize.X),
			FMath::Max(1, ModuleData->GridSize.Y),
			FMath::Max(1, ModuleData->GridSize.Z));
		const float UnitScale = (GridCellSize / 100.0f) * 0.96f;
		MeshComponent->SetRelativeScale3D(FVector(Size.X * UnitScale, Size.Y * UnitScale, Size.Z * UnitScale));

		if (UMaterialInterface* BaseMat = LoadBasicShapeMaterial())
		{
			DynamicMaterial = UMaterialInstanceDynamic::Create(BaseMat, this);
			if (DynamicMaterial)
			{
				MeshComponent->SetMaterial(0, DynamicMaterial);
				ApplyTintColor(GetCategoryDebugColor(ModuleData->Category));
			}
		}
	}
}

float AOSModuleActor::ApplyModuleDamage(float DamageAmount)
{
	if (bIsDestroyed || DamageAmount <= 0.0f)
	{
		return CurrentHP;
	}

	CurrentHP = FMath::Clamp(CurrentHP - DamageAmount, 0.0f, MaxHP);
	OnModuleHPChanged.Broadcast(this, CurrentHP);

	if (CurrentHP <= 0.0f)
	{
		bIsDestroyed = true;
		UpdateVisualForDamageState();
		OnModuleDestroyed.Broadcast(this);

		UE_LOG(LogOSShip, Log, TEXT("Module destroyed: PlacementId=%d ModuleId=%s"),
			Placement.PlacementId, *Placement.ModuleId.ToString());
	}

	return CurrentHP;
}

float AOSModuleActor::RepairModule(float RepairAmount)
{
	if (RepairAmount <= 0.0f)
	{
		return CurrentHP;
	}

	const bool bWasDestroyed = bIsDestroyed;
	CurrentHP = FMath::Clamp(CurrentHP + RepairAmount, 0.0f, MaxHP);
	if (bWasDestroyed && CurrentHP > 0.0f)
	{
		bIsDestroyed = false;
		UpdateVisualForDamageState();
	}

	OnModuleHPChanged.Broadcast(this, CurrentHP);
	return CurrentHP;
}

void AOSModuleActor::UpdateVisualForDamageState()
{
	if (!ModuleData || !MeshComponent)
	{
		return;
	}

	if (bIsDestroyed && ModuleData->DestroyedMesh)
	{
		MeshComponent->SetStaticMesh(ModuleData->DestroyedMesh);
	}
	else if (!bIsDestroyed && ModuleData->ModuleMesh)
	{
		MeshComponent->SetStaticMesh(ModuleData->ModuleMesh);
	}
	else if (DynamicMaterial)
	{
		const FLinearColor TargetColor = bIsDestroyed
			? FLinearColor(0.08f, 0.08f, 0.09f, 1.0f)
			: GetCategoryDebugColor(ModuleData->Category);
		ApplyTintColor(TargetColor);
	}
}

void AOSModuleActor::ApplyTintColor(const FLinearColor& Color)
{
	if (DynamicMaterial)
	{
		DynamicMaterial->SetVectorParameterValue(TEXT("Color"), Color);
	}
}
