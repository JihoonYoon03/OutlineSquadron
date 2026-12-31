#include "FPS/Lee_FPS/OSWeaponDataAsset.h"

#include "Engine/SkeletalMesh.h"
#include "FPS/Lee_FPS/OSWeaponBase.h"

bool FOSWeaponSpec::IsValid() const
{
    const auto Positive = [](float Value) { return FMath::IsFinite(Value) && Value > 0.f; };
    if (WeaponId.IsNone() || MagazineSize < 1 || !Positive(Damage) || !Positive(RangeCm)
        || !Positive(FireRateRPM) || !Positive(60.f / FireRateRPM) || !Positive(ReloadSeconds)
        || !FMath::IsFinite(RecoilPitchDegrees) || RecoilPitchDegrees < 0.f
        || !FMath::IsFinite(RecoilYawDegrees) || RecoilYawDegrees < 0.f)
    {
        return false;
    }

    switch (FireMethod)
    {
    case EOSWeaponFireMethod::Hitscan:
        return PelletsPerShot >= 1 && PelletsPerShot <= 64
            && SpreadHalfAngleDegrees >= 0.f && SpreadHalfAngleDegrees < 90.f;
    case EOSWeaponFireMethod::Projectile:
        return Positive(ProjectileSpeedCmS) && Positive(RangeCm / ProjectileSpeedCmS);
    default:
        return false;
    }
}

UOSWeaponDataAsset::UOSWeaponDataAsset()
{
    WeaponClass = AOSWeaponBase::StaticClass();
}

FPrimaryAssetId UOSWeaponDataAsset::GetPrimaryAssetId() const
{
    const FName AssetName = Spec.WeaponId.IsNone() ? GetFName() : Spec.WeaponId;
    return FPrimaryAssetId(FPrimaryAssetType(TEXT("OSWeapon")), AssetName);
}

bool UOSWeaponDataAsset::IsUsable() const
{
    if (!Spec.IsValid() || StartingReserve < 0 || !FMath::IsFinite(DrawSeconds) || DrawSeconds < 0.1f
        || !WeaponClass || WeaponClass->HasAnyClassFlags(CLASS_Abstract) || !IsValid(Mesh)
        || HandSocket.IsNone() || !GripOffset.IsValid() || MuzzleOffset.ContainsNaN())
    {
        return false;
    }

    return Spec.FireMethod != EOSWeaponFireMethod::Projectile
        || (ProjectileClass && !ProjectileClass->HasAnyClassFlags(CLASS_Abstract));
}
