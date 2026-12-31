#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"
#include "OSWeaponTypes.generated.h"

class AActor;

UENUM(BlueprintType)
enum class EOSWeaponDamageType : uint8
{
    Kinetic,
    Energy
};

UENUM(BlueprintType)
enum class EOSWeaponFireMethod : uint8
{
    Hitscan,
    Projectile
};

UENUM(BlueprintType)
enum class EOSWeaponPose : uint8
{
    Draw, Idle, Walk, Run, Stop, Jump, Fall, Land, Crouch, CrouchWalk, Slide, Roll, Hop
};

/** Static weapon tuning. Live ammunition belongs to each spawned actor. */
USTRUCT(BlueprintType)
struct OUTLINESQUADRON_API FOSWeaponSpec
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon")
    FName WeaponId = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon")
    EOSWeaponDamageType DamageType = EOSWeaponDamageType::Kinetic;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon")
    EOSWeaponFireMethod FireMethod = EOSWeaponFireMethod::Hitscan;

    /** Raw damage per round before armor or shields. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon", meta=(ClampMin="0.01"))
    float Damage = 20.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon")
    bool bAutomatic = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon", meta=(ClampMin="1"))
    float FireRateRPM = 600.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon", meta=(ClampMin="1"))
    int32 MagazineSize = 30;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon", meta=(ClampMin="1", Units="cm"))
    float RangeCm = 15000.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon", meta=(ClampMin="0.01", Units="s"))
    float ReloadSeconds = 2.2f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon",
        meta=(EditCondition="FireMethod == EOSWeaponFireMethod::Projectile", ClampMin="1", Units="cm/s"))
    float ProjectileSpeedCmS = 4500.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon",
        meta=(EditCondition="FireMethod == EOSWeaponFireMethod::Hitscan", ClampMin="1", ClampMax="64"))
    int32 PelletsPerShot = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon",
        meta=(EditCondition="FireMethod == EOSWeaponFireMethod::Hitscan", ClampMin="0", ClampMax="89"))
    float SpreadHalfAngleDegrees = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Recoil", meta=(ClampMin="0"))
    float RecoilPitchDegrees = 0.7f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Weapon|Recoil", meta=(ClampMin="0"))
    float RecoilYawDegrees = 0.15f;

    bool IsValid() const;
};

/** Local firing result for presentation and later hit reporting. */
USTRUCT(BlueprintType)
struct OUTLINESQUADRON_API FOSWeaponShot
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Weapon")
    FVector Origin = FVector::ZeroVector;

    UPROPERTY(BlueprintReadOnly, Category="Weapon")
    FVector Direction = FVector::ForwardVector;

    /** One trace per pellet, including misses. Check bBlockingHit on each result. */
    UPROPERTY(BlueprintReadOnly, Category="Weapon")
    TArray<FHitResult> Traces;

    UPROPERTY(BlueprintReadOnly, Category="Weapon")
    TObjectPtr<AActor> Projectile = nullptr;
};
