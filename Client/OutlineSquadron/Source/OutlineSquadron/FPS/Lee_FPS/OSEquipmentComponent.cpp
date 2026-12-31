#include "FPS/Lee_FPS/OSEquipmentComponent.h"

#include "Core/OSLog.h"
#include "Engine/World.h"
#include "FPS/Lee_FPS/OSWeaponBase.h"
#include "FPS/Lee_FPS/OSWeaponDataAsset.h"
#include "GameFramework/Character.h"
#include "Templates/UnrealTemplate.h"

namespace
{
    constexpr float WeaponVisibleAt = 0.32f;
}

UOSEquipmentComponent::UOSEquipmentComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UOSEquipmentComponent::BeginPlay()
{
    Super::BeginPlay();
    Character = Cast<ACharacter>(GetOwner());
    if (Character)
    {
        Instances.SetNum(WeaponSlots.Num());
        Character->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &UOSEquipmentComponent::ControllerChanged);
    }
}

bool UOSEquipmentComponent::IsUsableSlot(int32 SlotIndex) const
{
    if (!WeaponSlots.IsValidIndex(SlotIndex) || !Instances.IsValidIndex(SlotIndex)) return false;
    const UOSWeaponDataAsset* Data = WeaponSlots[SlotIndex].WeaponData;
    return IsValid(Data) && Data->IsUsable();
}

AOSWeaponBase* UOSEquipmentComponent::GetCurrentWeapon() const
{
    AOSWeaponBase* Weapon = Instances.IsValidIndex(ActiveSlot) ? Instances[ActiveSlot].Get() : nullptr;
    return IsValid(Weapon) && Weapon->Wielder == Character ? Weapon : nullptr;
}

EOSEquipmentState UOSEquipmentComponent::GetEquipmentState() const
{
    if (!GetCurrentWeapon()) return EOSEquipmentState::Unarmed;
    if (RequestedSlot != ActiveSlot) return EOSEquipmentState::Unequipping;
    return DrawProgress >= 1.f ? EOSEquipmentState::Equipped : EOSEquipmentState::Equipping;
}

bool UOSEquipmentComponent::ToggleWeapon(int32 SlotIndex)
{
    if (!IsUsableSlot(SlotIndex)) return false;
    return RequestSlot(RequestedSlot == SlotIndex ? INDEX_NONE : SlotIndex);
}

bool UOSEquipmentComponent::EquipWeapon(int32 SlotIndex)
{
    return IsUsableSlot(SlotIndex) && RequestSlot(SlotIndex);
}

void UOSEquipmentComponent::UnequipWeapon()
{
    RequestSlot(INDEX_NONE);
}

bool UOSEquipmentComponent::RequestSlot(int32 SlotIndex)
{
    if (bChangingEquipment || !IsValid(Character) || !Character->IsLocallyControlled()) return false;
    if (SlotIndex == RequestedSlot) return true;

    // Weapon callbacks may broadcast synchronously during Equip, Unequip or CancelReload.
    TGuardValue<bool> Guard(bChangingEquipment, true);
    RequestedSlot = SlotIndex;
    if (ActiveSlot == INDEX_NONE && !BeginDraw(SlotIndex))
    {
        ResetEquipment();
        return false;
    }

    // Selecting the active slot reverses a stow without reattaching or resetting ammo.
    if (ActiveSlot != RequestedSlot)
    {
        if (AOSWeaponBase* Weapon = GetCurrentWeapon())
        {
            Weapon->StopFire();
            Weapon->CancelReload();
        }
    }
    SetTransitionActive(ActiveSlot != INDEX_NONE && (ActiveSlot != RequestedSlot || DrawProgress < 1.f));
    return RequestedSlot == SlotIndex;
}

bool UOSEquipmentComponent::BeginDraw(int32 SlotIndex)
{
    if (!IsUsableSlot(SlotIndex) || !IsValid(Character) || !Character->IsLocallyControlled()) return false;
    AOSWeaponBase* Weapon = Instances[SlotIndex];
    if (!IsValid(Weapon))
    {
        const FTransform Transform(Character->GetActorRotation(), Character->GetActorLocation());
        Weapon = AOSWeaponBase::SpawnFromData(*GetWorld(), WeaponSlots[SlotIndex].WeaponData, Transform);
        if (!IsValid(Weapon)) return false;
        Instances[SlotIndex] = Weapon;
    }
    if (!Weapon->Equip(Character) || !IsValid(Weapon) || Weapon->Wielder != Character)
    {
        UE_LOG(LogOSFPS, Warning, TEXT("Cannot equip weapon slot %d on %s"), SlotIndex, *GetNameSafe(Character));
        return false;
    }

    if (RequestedSlot != SlotIndex)
    {
        // A controller change during the equip notification canceled the draw.
        Weapon->Unequip();
        return false;
    }

    ActiveSlot = SlotIndex;
    DrawProgress = 0.f;
    Weapon->SetActorHiddenInGame(true);
    Weapon->OnWeaponStateChanged.AddUniqueDynamic(this, &UOSEquipmentComponent::WeaponStateChanged);
    Weapon->OnEndPlay.AddUniqueDynamic(this, &UOSEquipmentComponent::WeaponEnded);
    return true;
}

void UOSEquipmentComponent::SetTransitionActive(bool bActive)
{
    if (!IsValid(Character)) return;
    if (bActive)
    {
        Character->OnCharacterMovementUpdated.AddUniqueDynamic(this, &UOSEquipmentComponent::AdvanceDraw);
    }
    else
    {
        Character->OnCharacterMovementUpdated.RemoveDynamic(this, &UOSEquipmentComponent::AdvanceDraw);
    }
}

void UOSEquipmentComponent::AdvanceDraw(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
    TGuardValue<bool> Guard(bChangingEquipment, true);
    AOSWeaponBase* Weapon = GetCurrentWeapon();
    if (!Weapon || !IsValid(Weapon->WeaponData))
    {
        ResetEquipment();
        return;
    }

    const bool bDrawing = RequestedSlot == ActiveSlot;
    const float Step = DeltaSeconds / FMath::Max(0.1f, Weapon->WeaponData->DrawSeconds);
    DrawProgress = FMath::Clamp(DrawProgress + (bDrawing ? Step : -Step), 0.f, 1.f);
    Weapon->SetActorHiddenInGame(DrawProgress < WeaponVisibleAt);
    if (bDrawing && DrawProgress >= 1.f)
    {
        SetTransitionActive(false);
    }
    else if (!bDrawing && DrawProgress <= 0.f)
    {
        DetachCurrent();
        if (RequestedSlot == INDEX_NONE || !BeginDraw(RequestedSlot))
        {
            ResetEquipment();
        }
    }
}

void UOSEquipmentComponent::DetachCurrent()
{
    AOSWeaponBase* Weapon = Instances.IsValidIndex(ActiveSlot) ? Instances[ActiveSlot].Get() : nullptr;
    ActiveSlot = INDEX_NONE;
    DrawProgress = 0.f;
    if (IsValid(Weapon))
    {
        Weapon->OnWeaponStateChanged.RemoveDynamic(this, &UOSEquipmentComponent::WeaponStateChanged);
        Weapon->OnEndPlay.RemoveDynamic(this, &UOSEquipmentComponent::WeaponEnded);
        if (Weapon->Wielder == Character) Weapon->Unequip();
    }
}

void UOSEquipmentComponent::ResetEquipment()
{
    TGuardValue<bool> Guard(bChangingEquipment, true);
    SetTransitionActive(false);
    RequestedSlot = INDEX_NONE;
    DetachCurrent();
}

void UOSEquipmentComponent::WeaponStateChanged(AOSWeaponBase* Weapon)
{
    if (Weapon->Wielder != Character) ResetEquipment();
}

void UOSEquipmentComponent::WeaponEnded(AActor* Actor, EEndPlayReason::Type Reason)
{
    ResetEquipment();
}

void UOSEquipmentComponent::ControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
    ResetEquipment();
}

void UOSEquipmentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (IsValid(Character))
    {
        Character->ReceiveControllerChangedDelegate.RemoveDynamic(this, &UOSEquipmentComponent::ControllerChanged);
    }
    ResetEquipment();
    for (AOSWeaponBase* Weapon : Instances)
    {
        if (IsValid(Weapon) && !Weapon->Wielder && !Weapon->IsActorBeingDestroyed()) Weapon->Destroy();
    }
    Instances.Reset();
    Character = nullptr;
    Super::EndPlay(EndPlayReason);
}
