#include "FPS/Lee_FPS/Character/OSCharacterActionComponent.h"

#include "FPS/Lee_FPS/Character/OSSoldierCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    constexpr int32 CrouchIdle = 0;
    constexpr int32 CrouchForward = 1;
    constexpr int32 CrouchEnter = 6;
    constexpr int32 CrouchExit = 7;
    constexpr int32 TurnFromIdle = 8;
    constexpr int32 Turn135 = 10;
    constexpr int32 Turn180 = 14;
    constexpr int32 SlideToCrouch = 18;
}

void UOSCharacterActionComponent::EnterCrouchStance()
{
    const bool bFromSlide = IsSliding();
    if (!GetPostProcess() || (!bFromSlide && !Character->CanCrouch()))
    {
        if (bFromSlide) FinishSlide();
        return;
    }

    // A slide already saved the standing pose. Carry it across the stance change.
    if (bFromSlide)
    {
        ReleaseSlideControl();
        SetMeshYaw(0.0);
        SetCameraDrop(42.0);
    }
    else
    {
        SavePose();
    }

    auto* Movement = Character->GetCharacterMovement();
    SavedCrouchSpeed = Movement->MaxWalkSpeedCrouched;
    Movement->MaxWalkSpeedCrouched = static_cast<float>(CrouchSpeed);
    CrouchPose = INDEX_NONE;
    CrouchYaw = TurnTarget = TurnStart = TurnArc = 0.0;
    TurnAlpha = 1.0;
    bWasMoving = false;
    Stance = EOSCharacterStance::Crouched;
    SprintTime = 0.0;
    RefreshAfterAction();
    Character->Crouch();
    const bool bMoving = InputAxes.SizeSquared2D() > 0.01;
    PlayCrouchPose(bFromSlide ? SlideToCrouch + (bMoving ? 1 : 0) : CrouchEnter);
}

void UOSCharacterActionComponent::AdvanceCrouch(float DeltaSeconds)
{
    auto* Movement = Character->GetCharacterMovement();
    if (!Movement->IsMovingOnGround() || !GetPostProcess())
    {
        LeaveCrouchStance();
        return;
    }

    PoseAge += DeltaSeconds;
    if (bCrouchHeld) Character->Crouch();
    else Character->UnCrouch();

    const bool bMoving = InputAxes.SizeSquared2D() > 0.01;
    const bool bExiting = !bCrouchHeld && !Character->bIsCrouched;
    if (bExiting)
    {
        PlayCrouchPose(CrouchExit);
        CrouchYaw = FMath::FInterpTo(CrouchYaw, 0.0, DeltaSeconds, 12.0);
    }
    else
    {
        if (CrouchPose == CrouchExit) PlayCrouchPose(CrouchEnter);
        const bool bEntering = CrouchPose == CrouchEnter && PoseAge < (bMoving ? 0.16 : 0.34);
        const bool bRecovering = CrouchPose >= SlideToCrouch && PoseAge < 0.38;
        if (!bEntering && !bRecovering) SelectCrouchWalk();

        TurnAlpha = FMath::Min(1.0, TurnAlpha + DeltaSeconds / TurnDuration);
        const bool bIdleTurn = CrouchPose == TurnFromIdle || CrouchPose == TurnFromIdle + 1;
        const double Alpha = bIdleTurn ? TurnAlpha : FMath::SmoothStep(0.0, 1.0, TurnAlpha);
        CrouchYaw = TurnAlpha >= 1.0 ? TurnTarget : TurnStart + Alpha * TurnArc;
    }

    SetMeshYaw(CrouchYaw);
    Movement->MaxWalkSpeedCrouched = TurnAlpha < 0.72 ? 80.f : static_cast<float>(CrouchSpeed);
    SetCameraDrop(FMath::FInterpTo(CameraDrop, bExiting ? 0.0 : 40.0, DeltaSeconds, 12.0));
    if (bExiting && PoseAge >= (bMoving ? 0.16 : 0.30)) LeaveCrouchStance();
}

void UOSCharacterActionComponent::SelectCrouchWalk()
{
    const bool bMoving = InputAxes.SizeSquared2D() > 0.01;
    const bool bBack = InputAxes.X < -0.1;
    const bool bSide = FMath::Abs(InputAxes.Y) > 0.1;
    const bool bLeft = InputAxes.Y < 0.0;
    const double Target = bBack ? (bSide ? (bLeft ? -135.0 : 135.0) : 180.0) : 0.0;
    if (bMoving && FMath::Abs(FRotator::NormalizeAxis(Target - TurnTarget)) > 1.0)
    {
        TurnTarget = Target;
        StartCrouchTurn();
    }

    if (TurnAlpha >= 1.0)
    {
        int32 Index = bMoving ? CrouchForward : CrouchIdle;
        if (bSide && !bBack)
        {
            Index = (InputAxes.X > 0.1 ? 2 : 4) + (bLeft ? 0 : 1);
        }
        PlayCrouchPose(Index);
    }
    bWasMoving = bMoving;
}

void UOSCharacterActionComponent::StartCrouchTurn()
{
    TurnStart = CrouchYaw;
    TurnArc = FRotator::NormalizeAxis(TurnTarget - TurnStart);
    const double Angle = FMath::Abs(TurnArc);
    const bool bLeftFoot = IsLeftFootDown();
    if (Angle > 179.9) TurnArc = bLeftFoot ? -180.0 : 180.0;
    const bool bLeft = TurnArc < 0.0;
    const bool bPivot = !bWasMoving && Angle > 157.5;
    TurnAlpha = 0.0;
    TurnDuration = Angle <= 110.0 ? 0.2 : (bPivot ? 0.47 : 0.39);

    int32 Index = CrouchForward;
    if (bPivot) Index = TurnFromIdle + (bLeft ? 0 : 1);
    else if (Angle > 110.0)
    {
        Index = (Angle > 157.5 ? Turn180 : Turn135) + (bLeft ? 0 : 2) + (bLeftFoot ? 0 : 1);
    }
    CrouchPose = INDEX_NONE;
    PlayCrouchPose(Index);
}

void UOSCharacterActionComponent::PlayCrouchPose(int32 Index)
{
    if (CrouchPose == Index) return;
    const bool bLoop = Index < CrouchEnter;
    float Rate = 1.f;
    if (bLoop && Index != CrouchIdle) Rate = static_cast<float>(CrouchSpeed / (Index < 4 ? 232.0 : 207.0));
    else if (!bLoop) Rate = Index >= SlideToCrouch ? 2.f : (Index < TurnFromIdle ? 1.6f : 1.4f);

    // Keep the capsule and exit timer responsive even if a pose is missing.
    if (!CrouchClips.IsValidIndex(Index) || !PlayClip(CrouchClips[Index], 0.12f, 0.12f, Rate, bLoop ? 1000 : 1))
    {
        StopClip(0.12f);
    }
    CrouchPose = Index;
    PoseAge = 0.0;
}

void UOSCharacterActionComponent::LeaveCrouchStance()
{
    Character->UnCrouch();
    Character->GetCharacterMovement()->MaxWalkSpeedCrouched = SavedCrouchSpeed;
    RestorePose();
    StopClip(0.12f);
    Stance = EOSCharacterStance::Standing;
    CrouchPose = INDEX_NONE;
}
