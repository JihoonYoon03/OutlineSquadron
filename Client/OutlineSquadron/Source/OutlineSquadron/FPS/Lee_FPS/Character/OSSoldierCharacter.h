#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "OSSoldierCharacter.generated.h"

class UOSAnimationComponent;
class UOSCharacterActionComponent;
class UOSEquipmentComponent;
class UOSLocomotionComponent;

/** Shared character base. Derived Blueprints own their component templates and assets. */
UCLASS(Abstract, Blueprintable)
class OUTLINESQUADRON_API AOSSoldierCharacter : public ACharacter
{
    GENERATED_BODY()

public:
    explicit AOSSoldierCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Character Actions")
    TObjectPtr<UOSCharacterActionComponent> CharacterActions;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Equipment")
    TObjectPtr<UOSEquipmentComponent> Equipment;

    UOSLocomotionComponent* GetLocomotionComponent() const { return LocomotionComponent.Get(); }
    UOSAnimationComponent* GetMovementAnimationComponent() const { return MovementAnimationComponent.Get(); }

protected:
    virtual void PostInitializeComponents() override;

private:
    UPROPERTY(Transient)
    TObjectPtr<UOSLocomotionComponent> LocomotionComponent;

    UPROPERTY(Transient)
    TObjectPtr<UOSAnimationComponent> MovementAnimationComponent;
};
