#include "Ship/OSModuleActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/OSLog.h"
#include "Engine/StaticMesh.h"
#include "Ship/OSModuleDataAsset.h"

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

	if (ModuleData->ModuleMesh)
	{
		MeshComponent->SetStaticMesh(ModuleData->ModuleMesh);
		MeshComponent->SetRelativeScale3D(FVector::OneVector);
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
}
