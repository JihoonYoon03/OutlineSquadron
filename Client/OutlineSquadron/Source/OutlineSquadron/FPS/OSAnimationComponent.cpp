#include "FPS/OSAnimationComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "FPS/OSAnimInstance.h"
#include "FPS/OSLocomotionComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UOSAnimationComponent::UOSAnimationComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    // The character Blueprint owns the clip selection and asset dependencies.
    Walking.SetNum(8);
    Running.SetNum(8);
}

UAnimSequence* UOSAnimationComponent::GetIdleClip() const
{
    return Idle;
}

void UOSAnimationComponent::BeginPlay()
{
    Super::BeginPlay();
    Character = Cast<ACharacter>(GetOwner());
    if (!Character || !Character->GetMesh()) return;
    Locomotion = Character->FindComponentByClass<UOSLocomotionComponent>();
    Character->OnCharacterMovementUpdated.AddUniqueDynamic(this, &UOSAnimationComponent::UpdatePose);
    UpdatePose(0.f, Character->GetActorLocation(), Character->GetVelocity());
}

void UOSAnimationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Character)
    {
        Character->OnCharacterMovementUpdated.RemoveDynamic(this, &UOSAnimationComponent::UpdatePose);
    }
    Super::EndPlay(Reason);
}

void UOSAnimationComponent::UpdatePose(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
    auto* Player = Cast<UOSAnimInstance>(Character->GetMesh()->GetAnimInstance());
    if (!Player) return;

    const FVector VelocityLocal = Character->GetActorQuat().UnrotateVector(Character->GetVelocity());
    const float Speed = VelocityLocal.Size2D();
    const bool bFalling = Character->GetCharacterMovement()->IsFalling();
    UAnimSequence* Clip = Idle;
    EOSMovementPose Pose = EOSMovementPose::Idle;
    if (bFalling)
    {
        LandingTime = 0.f;
        Pose = VelocityLocal.Z <= AirborneBlendStartSpeed ? EOSMovementPose::Fall : EOSMovementPose::Takeoff;
        Clip = Pose == EOSMovementPose::Fall ? Fall : Takeoff;
    }
    // Braking can leave horizontal velocity for a few frames after touching down.
    // Let fresh movement interrupt a standing landing immediately.
    else if (Speed > 5.f && ((!bWasFalling && LandingTime <= 0.f)
        || !Character->GetCharacterMovement()->GetCurrentAcceleration().IsNearlyZero()))
    {
        LandingTime = 0.f;
        const float Angle = FMath::Atan2(VelocityLocal.Y, VelocityLocal.X);
        const int32 Index = (FMath::RoundToInt(Angle * 4.f / PI) + 8) % 8;
        Pose = Locomotion && Locomotion->IsRunSpeed(Speed) ? EOSMovementPose::Run : EOSMovementPose::Walk;
        const auto& Clips = Pose == EOSMovementPose::Run ? Running : Walking;
        if (Clips.IsValidIndex(Index)) Clip = Clips[Index];
    }
    else
    {
        LandingTime = bWasFalling && Landing ? Landing->GetPlayLength() : FMath::Max(0.f, LandingTime - DeltaSeconds);
        if (LandingTime > 0.f)
        {
            Clip = Landing;
            Pose = EOSMovementPose::Land;
        }
    }
    bWasFalling = bFalling;
    Player->RequestPose(Clip, Pose);
}
