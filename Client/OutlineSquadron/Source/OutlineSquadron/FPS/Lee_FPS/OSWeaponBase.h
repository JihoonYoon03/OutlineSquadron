#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/Actor.h"
#include "FPS/Lee_FPS/OSWeaponTypes.h"
#include "OSWeaponBase.generated.h"

class ACharacter;
class AController;
class APawn;
class AOSWeaponBase;
class USkeletalMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOSWeaponFired, AOSWeaponBase*, Weapon, const FOSWeaponShot&, Shot);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOSWeaponStateChanged, AOSWeaponBase*, Weapon);

/** Local weapon shared by player and AI characters. The wielder owns input bindings. */
UCLASS(Blueprintable)
class OUTLINESQUADRON_API AOSWeaponBase : public AActor
{
    GENERATED_BODY()

public:
    AOSWeaponBase();

    UFUNCTION(BlueprintCallable, Category="Weapon")
    bool Equip(ACharacter* NewWielder);

    UFUNCTION(BlueprintCallable, Category="Weapon")
    void Unequip();

    /** Call once on trigger press. Automatic fire is scheduled by this actor. */
    UFUNCTION(BlueprintCallable, Category="Weapon")
    void StartFire();

    UFUNCTION(BlueprintCallable, Category="Weapon")
    void StopFire();

    UFUNCTION(BlueprintPure, Category="Weapon")
    bool CanFire() const;

    UFUNCTION(BlueprintCallable, Category="Weapon")
    bool StartReload();

    UFUNCTION(BlueprintCallable, Category="Weapon")
    void CancelReload();

    UFUNCTION(BlueprintPure, Category="Weapon")
    FVector GetMuzzleLocation() const;

    /** Read on the game thread. The animation proxy supplies this frame's right wrist. */
    bool GetLeftHandGripInRightHandSpace(FTransform& OutGrip) const;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Weapon")
    TObjectPtr<USkeletalMeshComponent> WeaponMesh;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon")
    FOSWeaponSpec Spec;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Weapon")
    TObjectPtr<ACharacter> Wielder;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Weapon|Ammo")
    int32 MagazineAmmo = 0;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Weapon|Ammo")
    int32 ReserveAmmo = 0;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Weapon|Ammo")
    bool bReloading = false;

    /** One notification per spent round, including a miss or a multi-pellet shot. */
    UPROPERTY(BlueprintAssignable, Category="Weapon")
    FOSWeaponFired OnWeaponFired;

    /** Equipment, ammunition or reload state changed. */
    UPROPERTY(BlueprintAssignable, Category="Weapon")
    FOSWeaponStateChanged OnWeaponStateChanged;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    /** Return false if the shot could not be launched. The base handles ammo and timing. */
    virtual bool ExecuteShot(FOSWeaponShot& Shot);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Ammo", meta=(ClampMin="0"))
    int32 StartingReserve = 90;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Attachment")
    FName HandSocket = TEXT("WeaponSocket");

    /** Optional per-weapon correction after snapping to the character socket. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Attachment")
    FTransform GripOffset = FTransform::Identity;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Attachment")
    FName LeftHandSocket = TEXT("LeftHandSocket");

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Attachment")
    FName MuzzleSocket = TEXT("MuzzleSocket");

    /** Local offset for meshes without a muzzle socket. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Attachment")
    FVector MuzzleOffset = FVector(50.0, 0.0, 0.0);

    /** Requires a collision root and a UProjectileMovementComponent. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Projectile")
    TSubclassOf<AActor> ProjectileClass;

private:
    bool HasShooter() const;
    void FireRound();
    void FinishReload();
    AActor* LaunchProjectile(const FVector& Origin, const FVector& Direction);
    void ApplyRecoil() const;
    void ReleaseWielder();

    UFUNCTION()
    void HandleControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

    UFUNCTION()
    void HandleWielderEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

    FTimerHandle FireTimer;
    FTimerHandle ReloadTimer;
    double NextFireTime = 0.0;
    bool bTriggerHeld = false;
    bool bResolvingShot = false;
};
