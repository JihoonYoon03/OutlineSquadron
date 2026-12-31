#include "FPS/Lee_FPS/Character/OSCharacterActionComponent.h"

#include "FPS/Lee_FPS/Character/OSSoldierCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"

void UOSCharacterActionComponent::BeginSlide()
{
    const int32 Entry = IsLeftFootDown() ? 0 : 1;
    if (!SlideClips.IsValidIndex(Entry) || !PlayClip(SlideClips[Entry], 0.09f, 0.1f, 1.f))
    {
        RefreshAfterAction();
        return;
    }

    SavePose();
    SlideTime = 0.0;
    bSlideRising = false;
    bSlideFree = false;
    auto* Movement = Character->GetCharacterMovement();
    SavedBraking = Movement->BrakingDecelerationWalking;
    Movement->BrakingDecelerationWalking = static_cast<float>(SlideBraking);
    const FVector Forward = Character->GetActorForwardVector().GetSafeNormal2D();
    SlideYaw = Forward.Rotation().Yaw;
    Movement->Velocity = Forward * SlideSpeed;
}

void UOSCharacterActionComponent::AdvanceSlide(float DeltaSeconds, bool bRunHeld)
{
    auto* Movement = Character->GetCharacterMovement();
    if (!Movement->IsMovingOnGround() || !GetPostProcess())
    {
        StopClip(0.1f);
        FinishSlide();
        return;
    }

    SlideTime += DeltaSeconds;
    const double Weight = bSlideRising ? FMath::Clamp((1.15 - SlideTime) / 0.36, 0.0, 1.0) : 1.0;
    const double Yaw = FRotator::NormalizeAxis(SlideYaw - Character->GetActorRotation().Yaw);
    SetMeshYaw(Yaw * FMath::Clamp(SlideTime / 0.18, 0.0, 1.0) * Weight);
    SetCameraDrop(42.0 * FMath::Clamp(SlideTime / 0.34, 0.0, 1.0) * Weight);

    if (bSlideRising)
    {
        if (SlideTime >= 1.2) FinishSlide();
        else if (SlideTime >= 0.81) ReleaseSlideControl();
        return;
    }

    if (SlideTime < 0.7 && Movement->Velocity.Size2D() >= 65.0)
    {
        if (SlideTime >= 0.18 && !Character->bIsCrouched) Character->Crouch();
        return;
    }

    // UnCrouch is deferred. Wait for the capsule to clear, or stay low under a ceiling.
    SlideTime = FMath::Max(SlideTime, 0.7);
    if (bCrouchHeld || (Character->bIsCrouched && SlideTime >= 0.78))
    {
        EnterCrouchStance();
        return;
    }

    Character->UnCrouch();
    if (Character->bIsCrouched) return;
    bSlideRising = true;
    SlideTime = 0.7;
    const int32 Exit = InputAxes.SizeSquared2D() <= 0.01 ? 3 : (bRunHeld ? 5 : 4);
    if (!SlideClips.IsValidIndex(Exit) || !PlayClip(SlideClips[Exit], 0.085f, 0.12f, 2.f))
    {
        StopClip(0.1f);
        FinishSlide();
    }
}

void UOSCharacterActionComponent::ReleaseSlideControl()
{
    if (bSlideFree) return;
    Character->GetCharacterMovement()->BrakingDecelerationWalking = SavedBraking;
    bSlideFree = true;
}

void UOSCharacterActionComponent::FinishSlide()
{
    Character->UnCrouch();
    ReleaseSlideControl();
    RestorePose();
    RefreshAfterAction();
}
