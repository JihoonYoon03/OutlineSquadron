#include "FPS/Lee_FPS/Character/OSSoldierCharacter.h"

#include "FPS/Lee_FPS/Character/OSCharacterActionComponent.h"
#include "FPS/Lee_FPS/OSEquipmentComponent.h"
#include "FPS/OSAnimationComponent.h"
#include "FPS/OSLocomotionComponent.h"

AOSSoldierCharacter::AOSSoldierCharacter(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    bReplicates = false;
    SetReplicatingMovement(false);
    CharacterActions = CreateDefaultSubobject<UOSCharacterActionComponent>(TEXT("CharacterActions"));
    Equipment = CreateDefaultSubobject<UOSEquipmentComponent>(TEXT("Equipment"));
}

void AOSSoldierCharacter::PostInitializeComponents()
{
    Super::PostInitializeComponents();

    // Blueprint components only exist after construction. Keep their authored settings.
    LocomotionComponent = FindComponentByClass<UOSLocomotionComponent>();
    MovementAnimationComponent = FindComponentByClass<UOSAnimationComponent>();
}
