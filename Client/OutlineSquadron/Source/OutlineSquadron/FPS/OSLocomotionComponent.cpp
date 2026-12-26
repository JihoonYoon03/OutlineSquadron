#include "FPS/OSLocomotionComponent.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UOSLocomotionComponent::UOSLocomotionComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UOSLocomotionComponent::BeginPlay()
{
    Super::BeginPlay();
    Character = Cast<ACharacter>(GetOwner());
    SetRunning(false);
}

void UOSLocomotionComponent::Move(FVector LocalDirection)
{
    if (Character)
    {
        Character->AddMovementInput(Character->GetActorQuat().RotateVector(LocalDirection));
    }
}

void UOSLocomotionComponent::SetRunning(bool bRunning)
{
    if (Character)
    {
        Character->GetCharacterMovement()->MaxWalkSpeed = bRunning ? FMath::Max(WalkSpeed, RunSpeed) : WalkSpeed;
    }
}

void UOSLocomotionComponent::SetJumpPressed(bool bPressed)
{
    if (!Character) return;
    if (bPressed) Character->Jump();
    else Character->StopJumping();
}

bool UOSLocomotionComponent::IsRunSpeed(float Speed) const
{
    const float Threshold = WalkSpeed + FMath::Min(30.f, (RunSpeed - WalkSpeed) * .5f);
    return RunSpeed > WalkSpeed && Speed > Threshold;
}
