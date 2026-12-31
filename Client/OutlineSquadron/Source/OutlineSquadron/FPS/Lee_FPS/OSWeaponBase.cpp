#include "FPS/Lee_FPS/OSWeaponBase.h"

#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/OSLog.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/World.h"
#include "FPS/Lee_FPS/OSWeaponDataAsset.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Templates/UnrealTemplate.h"
#include "TimerManager.h"

AOSWeaponBase::AOSWeaponBase()
{
    PrimaryActorTick.bCanEverTick = false;
    WeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponMesh"));
    SetRootComponent(WeaponMesh);
    WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    WeaponMesh->SetGenerateOverlapEvents(false);
    WeaponMesh->SetCanEverAffectNavigation(false);
}

AOSWeaponBase* AOSWeaponBase::SpawnFromData(UWorld& World, UOSWeaponDataAsset* Data, const FTransform& Transform)
{
    if (!IsValid(Data) || !Data->IsUsable()) return nullptr;

    AOSWeaponBase* Weapon = World.SpawnActorDeferred<AOSWeaponBase>(
        Data->WeaponClass.Get(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!IsValid(Weapon)) return nullptr;

    Weapon->WeaponData = Data;
    Weapon->WeaponMesh->SetSkeletalMesh(Data->Mesh);
    Weapon->FinishSpawning(Transform);
    return IsValid(Weapon) && !Weapon->IsActorBeingDestroyed() ? Weapon : nullptr;
}

void AOSWeaponBase::BeginPlay()
{
    // Each instance owns its ammunition. Switching slots must never refill a magazine.
    if (IsValid(WeaponData) && WeaponData->IsUsable())
    {
        MagazineAmmo = WeaponData->Spec.MagazineSize;
        ReserveAmmo = WeaponData->StartingReserve;
    }
    SetActorHiddenInGame(true);
    Super::BeginPlay();
}

void AOSWeaponBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ReleaseWielder();
    Super::EndPlay(EndPlayReason);
}

bool AOSWeaponBase::Equip(ACharacter* NewWielder)
{
    if (bResolvingShot || !IsValid(NewWielder) || NewWielder->IsActorBeingDestroyed() || NewWielder->GetWorld() != GetWorld()
        || IsActorBeingDestroyed() || (!HasActorBegunPlay() && !IsActorBeginningPlay()))
    {
        return false;
    }
    if (Wielder)
    {
        return Wielder == NewWielder;
    }
    if (!IsValid(WeaponData) || !WeaponData->IsUsable())
    {
        UE_LOG(LogOSFPS, Warning, TEXT("%s requires valid weapon data"), *GetName());
        return false;
    }

    const FName HandSocket = WeaponData->HandSocket;
    USkeletalMeshComponent* Body = NewWielder->GetMesh();
    if (!IsValid(Body) || !Body->DoesSocketExist(HandSocket)
        || !AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, HandSocket))
    {
        UE_LOG(LogOSFPS, Warning, TEXT("%s cannot equip on %s at %s"),
            *GetName(), *NewWielder->GetName(), *HandSocket.ToString());
        return false;
    }

    Wielder = NewWielder;
    SetOwner(NewWielder);
    SetInstigator(NewWielder);
    SetActorRelativeTransform(WeaponData->GripOffset);
    SetActorHiddenInGame(false);
    Wielder->ReceiveControllerChangedDelegate.AddDynamic(this, &AOSWeaponBase::HandleControllerChanged);
    Wielder->OnEndPlay.AddDynamic(this, &AOSWeaponBase::HandleWielderEndPlay);
    OnWeaponStateChanged.Broadcast(this);
    return true;
}

void AOSWeaponBase::Unequip()
{
    if (Wielder)
    {
        ReleaseWielder();
        OnWeaponStateChanged.Broadcast(this);
    }
}

void AOSWeaponBase::ReleaseWielder()
{
    StopFire();
    GetWorldTimerManager().ClearTimer(ReloadTimer);
    bReloading = false;
    if (IsValid(Wielder))
    {
        Wielder->ReceiveControllerChangedDelegate.RemoveDynamic(this, &AOSWeaponBase::HandleControllerChanged);
        Wielder->OnEndPlay.RemoveDynamic(this, &AOSWeaponBase::HandleWielderEndPlay);
    }
    Wielder = nullptr;
    DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    SetActorHiddenInGame(true);
    SetInstigator(nullptr);
    SetOwner(nullptr);
}

void AOSWeaponBase::HandleControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
    StopFire();
    CancelReload();
}

void AOSWeaponBase::HandleWielderEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason)
{
    // Unequip explicitly before destroying a character to keep its weapon for reuse.
    ReleaseWielder();
    if (EndPlayReason == EEndPlayReason::Destroyed && !IsActorBeingDestroyed())
    {
        Destroy();
    }
}

bool AOSWeaponBase::HasShooter() const
{
    return HasActorBegunPlay() && !IsActorBeingDestroyed() && IsValid(WeaponData) && IsValid(Wielder)
        && !Wielder->IsActorBeingDestroyed() && IsValid(Wielder->GetController());
}

bool AOSWeaponBase::CanFire() const
{
    return HasShooter() && !bTriggerHeld && !bResolvingShot && !bReloading && MagazineAmmo > 0
        && GetWorld()->GetTimeSeconds() >= NextFireTime;
}

void AOSWeaponBase::StartFire()
{
    if (bTriggerHeld || bResolvingShot || !HasShooter() || bReloading || MagazineAmmo <= 0)
    {
        return;
    }

    bTriggerHeld = true;
    FireRound();
}

void AOSWeaponBase::StopFire()
{
    bTriggerHeld = false;
    GetWorldTimerManager().ClearTimer(FireTimer);
}

void AOSWeaponBase::FireRound()
{
    if (!bTriggerHeld || !HasShooter() || bReloading || MagazineAmmo <= 0)
    {
        StopFire();
        return;
    }

    const FOSWeaponSpec& Spec = WeaponData->Spec;
    // Re-pressing the trigger cannot bypass the cooldown. Never queue a late semi-auto shot.
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextFireTime)
    {
        if (Spec.bAutomatic)
        {
            GetWorldTimerManager().SetTimer(FireTimer, this, &AOSWeaponBase::FireRound,
                static_cast<float>(NextFireTime - Now), false);
        }
        return;
    }

    FOSWeaponShot Shot;
    {
        TGuardValue<bool> Guard(bResolvingShot, true);
        if (!ExecuteShot(Shot))
        {
            StopFire();
            return;
        }
    }

    --MagazineAmmo;
    const float Interval = 60.f / Spec.FireRateRPM;
    NextFireTime = Now + Interval;
    if (HasShooter())
    {
        ApplyRecoil();
        if (Spec.bAutomatic && bTriggerHeld && MagazineAmmo > 0)
        {
            GetWorldTimerManager().SetTimer(FireTimer, this, &AOSWeaponBase::FireRound, Interval, false);
        }
    }
    OnWeaponFired.Broadcast(this, Shot);
    OnWeaponStateChanged.Broadcast(this);
}

bool AOSWeaponBase::StartReload()
{
    if (!HasShooter() || bResolvingShot || bReloading || ReserveAmmo <= 0 || MagazineAmmo >= WeaponData->Spec.MagazineSize)
    {
        return false;
    }

    StopFire();
    bReloading = true;
    GetWorldTimerManager().SetTimer(ReloadTimer, this, &AOSWeaponBase::FinishReload, WeaponData->Spec.ReloadSeconds, false);
    OnWeaponStateChanged.Broadcast(this);
    return true;
}

void AOSWeaponBase::CancelReload()
{
    if (bReloading)
    {
        GetWorldTimerManager().ClearTimer(ReloadTimer);
        bReloading = false;
        OnWeaponStateChanged.Broadcast(this);
    }
}

void AOSWeaponBase::FinishReload()
{
    if (!bReloading || !HasShooter())
    {
        CancelReload();
        return;
    }

    const int32 Transfer = FMath::Clamp(WeaponData->Spec.MagazineSize - MagazineAmmo, 0, ReserveAmmo);
    MagazineAmmo += Transfer;
    ReserveAmmo -= Transfer;
    bReloading = false;
    OnWeaponStateChanged.Broadcast(this);
}

bool AOSWeaponBase::GetLeftHandGripInRightHandSpace(FTransform& OutGrip) const
{
    if (!IsValid(WeaponData)) return false;
    const FName LeftHandSocket = WeaponData->LeftHandSocket;
    const USkeletalMeshComponent* Body = IsValid(Wielder) ? Wielder->GetMesh() : nullptr;
    if (!IsValid(Body) || WeaponMesh->GetAttachParent() != Body || LeftHandSocket.IsNone()
        || !WeaponMesh->GetSocketByName(LeftHandSocket))
    {
        return false;
    }

    const USkeletalMeshSocket* Mount = Body->GetSocketByName(WeaponMesh->GetAttachSocketName());
    static const FName RightWrist(TEXT("hand_r"));
    if (!Mount || Mount->BoneName != RightWrist)
    {
        return false;
    }

    // Keep the target relative to the wrist, independent of last frame's world-space attachment.
    OutGrip = WeaponMesh->GetSocketTransform(LeftHandSocket, RTS_Component)
        * WeaponMesh->GetRelativeTransform() * Mount->GetSocketLocalTransform();
    return !OutGrip.ContainsNaN();
}

FVector AOSWeaponBase::GetMuzzleLocation() const
{
    if (!IsValid(WeaponData)) return WeaponMesh->GetComponentLocation();
    const FName MuzzleSocket = WeaponData->MuzzleSocket;
    return WeaponMesh->DoesSocketExist(MuzzleSocket)
        ? WeaponMesh->GetSocketLocation(MuzzleSocket)
        : WeaponMesh->GetComponentTransform().TransformPosition(WeaponData->MuzzleOffset);
}

bool AOSWeaponBase::ExecuteShot(FOSWeaponShot& Shot)
{
    const FOSWeaponSpec& Spec = WeaponData->Spec;
    UWorld* World = GetWorld();
    Shot.Origin = GetMuzzleLocation();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OSWeaponFire), false, Wielder.Get());
    Query.AddIgnoredActor(this);

    // A barrel protruding through a wall must not start a shot on the other side.
    if (World->LineTraceTestByChannel(Wielder->GetPawnViewLocation(), Shot.Origin, ECC_Visibility, Query))
    {
        return false;
    }

    // Use the active camera for the reticle, but measure range and cover from the muzzle.
    FVector ViewOrigin;
    FRotator ViewRotation;
    Wielder->GetController()->GetPlayerViewPoint(ViewOrigin, ViewRotation);
    const FVector Forward = ViewRotation.Vector();
    const FVector ViewEnd = ViewOrigin + Forward * (Spec.RangeCm + FVector::Dist(ViewOrigin, Shot.Origin));
    FHitResult AimHit;
    const bool bHit = World->LineTraceSingleByChannel(AimHit, ViewOrigin, ViewEnd, ECC_Visibility, Query);
    const FVector Aim = (bHit ? FVector(AimHit.ImpactPoint) : ViewEnd) - Shot.Origin;
    Shot.Direction = FVector::DotProduct(Aim, Forward) > 0.0 ? Aim.GetSafeNormal(UE_SMALL_NUMBER, Forward) : Forward;

    if (Spec.FireMethod == EOSWeaponFireMethod::Projectile)
    {
        Shot.Projectile = LaunchProjectile(Shot.Origin, Shot.Direction);
        return IsValid(Shot.Projectile);
    }

    const float Spread = FMath::DegreesToRadians(Spec.SpreadHalfAngleDegrees);
    Shot.Traces.Reserve(Spec.PelletsPerShot);
    for (int32 Index = 0; Index < Spec.PelletsPerShot; ++Index)
    {
        const FVector Direction = Spread > 0.f ? FMath::VRandCone(Shot.Direction, Spread) : Shot.Direction;
        const FVector End = Shot.Origin + Direction * Spec.RangeCm;
        FHitResult& Hit = Shot.Traces.Emplace_GetRef(Shot.Origin, End);
        World->LineTraceSingleByChannel(Hit, Shot.Origin, End, ECC_Visibility, Query);
    }
    return true;
}

AActor* AOSWeaponBase::LaunchProjectile(const FVector& Origin, const FVector& Direction)
{
    const FOSWeaponSpec& Spec = WeaponData->Spec;
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.Instigator = Wielder.Get();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
    AActor* Projectile = GetWorld()->SpawnActor<AActor>(WeaponData->ProjectileClass.Get(), Origin, Direction.Rotation(), Params);
    if (!IsValid(Projectile))
    {
        return nullptr;
    }

    auto* Collision = Cast<UPrimitiveComponent>(Projectile->GetRootComponent());
    auto* Movement = Projectile->FindComponentByClass<UProjectileMovementComponent>();
    if (!Collision || !Movement || Collision->IsSimulatingPhysics() || !Collision->IsQueryCollisionEnabled())
    {
        UE_LOG(LogOSFPS, Warning, TEXT("%s needs a non-physics collision root and ProjectileMovement"),
            *Projectile->GetName());
        Projectile->Destroy();
        return nullptr;
    }

    Collision->IgnoreActorWhenMoving(Params.Instigator, true);
    Collision->IgnoreActorWhenMoving(this, true);
    Movement->SetUpdatedComponent(Collision);
    Movement->InitialSpeed = Spec.ProjectileSpeedCmS;
    Movement->MaxSpeed = Spec.ProjectileSpeedCmS;
    Movement->Velocity = Direction * Spec.ProjectileSpeedCmS;
    Movement->UpdateComponentVelocity();
    Movement->Activate(true);

    // Keep any shorter fuse configured by the projectile itself.
    const float FlightSeconds = Spec.RangeCm / Spec.ProjectileSpeedCmS;
    const float Fuse = Projectile->GetLifeSpan();
    Projectile->SetLifeSpan(Fuse > 0.f ? FMath::Min(Fuse, FlightSeconds) : FlightSeconds);
    return Projectile;
}

void AOSWeaponBase::ApplyRecoil() const
{
    auto* Player = Cast<APlayerController>(Wielder->GetController());
    if (!Player || !Player->IsLocalController() || !Player->PlayerCameraManager)
    {
        return;
    }

    const FOSWeaponSpec& Spec = WeaponData->Spec;
    // Work in degrees so legacy mouse input scaling cannot invert the kick.
    FRotator Rotation = Player->GetControlRotation();
    Rotation.Pitch += Spec.RecoilPitchDegrees;
    Rotation.Yaw += FMath::FRandRange(-Spec.RecoilYawDegrees, Spec.RecoilYawDegrees);
    auto* Camera = Player->PlayerCameraManager.Get();
    Camera->LimitViewPitch(Rotation, Camera->ViewPitchMin, Camera->ViewPitchMax);
    Player->SetControlRotation(Rotation);
}
