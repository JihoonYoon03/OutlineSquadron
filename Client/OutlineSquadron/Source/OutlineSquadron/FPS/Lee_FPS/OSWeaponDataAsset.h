#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "FPS/Lee_FPS/OSWeaponTypes.h"
#include "OSWeaponDataAsset.generated.h"

class AOSWeaponBase;
class UAnimSequence;
class USkeletalMesh;

/** Authored settings shared by all instances of one weapon. */
UCLASS(BlueprintType)
class OUTLINESQUADRON_API UOSWeaponDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UOSWeaponDataAsset();

    virtual FPrimaryAssetId GetPrimaryAssetId() const override;

    UFUNCTION(BlueprintPure, Category="Weapon")
    bool IsUsable() const;

    /** Behavior class. Multiple weapons can use the same implementation. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon")
    TSubclassOf<AOSWeaponBase> WeaponClass;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon")
    TObjectPtr<USkeletalMesh> Mesh;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon")
    FOSWeaponSpec Spec;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Ammo", meta=(ClampMin="0"))
    int32 StartingReserve = 90;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Attachment")
    FName HandSocket = TEXT("WeaponSocket");

    /** Optional per-weapon correction after snapping to the character socket. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Attachment")
    FTransform GripOffset = FTransform::Identity;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Attachment")
    FName LeftHandSocket = TEXT("LeftHandSocket");

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Attachment")
    FName MuzzleSocket = TEXT("MuzzleSocket");

    /** Local offset for meshes without a muzzle socket. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Attachment")
    FVector MuzzleOffset = FVector(50.0, 0.0, 0.0);

    /** Requires a collision root and a UProjectileMovementComponent. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Projectile")
    TSubclassOf<AActor> ProjectileClass;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Animation", meta=(ClampMin="0.1", Units="s"))
    float DrawSeconds = 0.55f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Animation")
    TMap<EOSWeaponPose, TObjectPtr<UAnimSequence>> CarryClips;
};
