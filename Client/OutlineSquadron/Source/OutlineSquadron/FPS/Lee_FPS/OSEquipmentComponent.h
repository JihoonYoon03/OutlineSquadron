#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FPS/Lee_FPS/OSWeaponTypes.h"
#include "OSEquipmentComponent.generated.h"

class ACharacter;
class AController;
class AOSWeaponBase;
class APawn;
class UOSWeaponDataAsset;
class UAnimSequenceBase;

UENUM(BlueprintType)
enum class EOSEquipmentState : uint8
{
    Unarmed, Equipping, Equipped, Unequipping
};

/** One editable weapon entry. Instances and ammunition belong to the individual character. */
USTRUCT(BlueprintType)
struct OUTLINESQUADRON_API FOSEquipmentSlot
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment")
    TObjectPtr<UOSWeaponDataAsset> WeaponData;
};

/** One weapon in hand at a time. Switching slots finishes the current stow before drawing the next. */
UCLASS(BlueprintType, ClassGroup=(OutlineSquadron))
class OUTLINESQUADRON_API UOSEquipmentComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UOSEquipmentComponent();

    UFUNCTION(BlueprintCallable, Category="Equipment")
    bool EquipWeapon(int32 SlotIndex);

    UFUNCTION(BlueprintCallable, Category="Equipment")
    void UnequipWeapon();

    UFUNCTION(BlueprintCallable, Category="Equipment")
    bool ToggleWeapon(int32 SlotIndex = 0);

    /** Includes the weapon being drawn or stowed. Use GetEquipmentState for readiness. */
    UFUNCTION(BlueprintPure, Category="Equipment")
    AOSWeaponBase* GetCurrentWeapon() const;

    UFUNCTION(BlueprintPure, Category="Equipment")
    EOSEquipmentState GetEquipmentState() const;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment", meta=(TitleProperty="WeaponData"))
    TArray<FOSEquipmentSlot> WeaponSlots;

    /** The character's full-body animation determines the pose key across all weapon slots. */
    UPROPERTY(EditDefaultsOnly, Category="Equipment")
    TMap<TObjectPtr<UAnimSequenceBase>, EOSWeaponPose> ActionPoses;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Equipment")
    int32 ActiveSlot = INDEX_NONE;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Equipment")
    int32 RequestedSlot = INDEX_NONE;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Equipment")
    float DrawProgress = 0.f;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UPROPERTY(Transient)
    TObjectPtr<ACharacter> Character;

    UPROPERTY(Transient)
    TArray<TObjectPtr<AOSWeaponBase>> Instances;

    bool bChangingEquipment = false;

    bool IsUsableSlot(int32 SlotIndex) const;
    bool RequestSlot(int32 SlotIndex);
    bool BeginDraw(int32 SlotIndex);
    void DetachCurrent();
    void ResetEquipment();
    void SetTransitionActive(bool bActive);

    UFUNCTION()
    void AdvanceDraw(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

    UFUNCTION()
    void ControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

    UFUNCTION()
    void WeaponStateChanged(AOSWeaponBase* Weapon);

    UFUNCTION()
    void WeaponEnded(AActor* Actor, EEndPlayReason::Type Reason);
};
