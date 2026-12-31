#include "FPS/Lee_FPS/Character/OSCharacterActionComponent.h"

#include "FPS/Lee_FPS/Character/OSSoldierCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    constexpr double RollSeconds = 0.875;
    constexpr double HopSeconds = 0.625;
    constexpr double HopFlightSeconds = 0.30625;
    constexpr int32 FirstHop = 2;
    constexpr int32 FirstBackHop = 4;
}

bool UOSCharacterActionComponent::CanSteer() const
{
    if (IsSliding()) return bSlideFree;
    if (!IsDodging()) return true;
    if (DodgeClipIndex < FirstHop) return DodgeElapsed >= RollSeconds - 0.1;
    return !bHopLaunched || bHopCut;
}

void UOSCharacterActionComponent::BeginDodge()
{
    // Quantize local input once. Turning the camera never rotates the launch vector.
    const double Degrees = FMath::RadiansToDegrees(FMath::Atan2(InputAxes.Y, InputAxes.X));
    const int32 Sector = FMath::RoundToInt(Degrees / 45.0);
    const int32 Magnitude = FMath::Abs(Sector);
    if (Magnitude <= 1)
    {
        DodgeClipIndex = (Sector < 0 || (Sector == 0 && IsLeftFootDown())) ? 0 : 1;
    }
    else if (Magnitude == 2)
    {
        DodgeClipIndex = Sector < 0 ? 2 : 3;
    }
    else
    {
        DodgeClipIndex = Magnitude == 4 ? 4 : (Sector < 0 ? 5 : 6);
    }

    const bool bRoll = DodgeClipIndex < FirstHop;
    if (!DodgeClips.IsValidIndex(DodgeClipIndex)
        || !PlayClip(DodgeClips[DodgeClipIndex], 0.06875f, 0.10625f, bRoll ? 1.257143f : 1.6f))
    {
        RefreshAfterAction();
        return;
    }

    SavePose();
    DodgeElapsed = 0.0;
    bHopLaunched = false;
    bHopCut = false;
    RollYaw = bRoll ? Sector * 45.0 : 0.0;
    DodgeDirection = Character->GetActorForwardVector().RotateAngleAxis(Sector * 45.0, FVector::UpVector);
    if (bRoll)
    {
        auto* Movement = Character->GetCharacterMovement();
        SavedBraking = Movement->BrakingDecelerationWalking;
        Movement->BrakingDecelerationWalking = 320.f;
        Movement->Velocity = DodgeDirection * (RollDistance / RollSeconds + 144.0);
    }
}

void UOSCharacterActionComponent::AdvanceDodge(float DeltaSeconds)
{
    DodgeElapsed += DeltaSeconds;
    auto* Movement = Character->GetCharacterMovement();
    const bool bGrounded = Movement->IsMovingOnGround();
    if ((!bGrounded && !bHopLaunched) || !GetPostProcess())
    {
        StopClip(0.08f);
        FinishDodge();
        return;
    }

    if (DodgeClipIndex < FirstHop)
    {
        // Keep the head forward outside the tucked portion of a diagonal roll.
        const double In = FMath::Clamp(DodgeElapsed / 0.1, 0.0, 1.0);
        const double Out = FMath::Clamp((0.48 - DodgeElapsed) / 0.14, 0.0, 1.0);
        SetMeshYaw(RollYaw * In * Out);
        if (DodgeElapsed >= RollSeconds) FinishDodge();
        return;
    }

    if (!bHopLaunched)
    {
        if (DodgeElapsed < 0.125) return;
        SavedGravity = Movement->GravityScale;
        Movement->GravityScale *= 0.64f;
        bHopLaunched = true;
        const double Distance = DodgeClipIndex >= FirstBackHop ? BackHopDistance : SideHopDistance;
        Character->LaunchCharacter(DodgeDirection * (Distance / HopFlightSeconds) + FVector::UpVector * 134.4, true, true);
        return;
    }

    if (!bHopCut && (bGrounded || DodgeElapsed >= 0.45)) CutHopMomentum();
    if (bGrounded && InputAxes.SizeSquared2D() <= 0.01 && DodgeElapsed >= 0.4875 && !bRecoveryIdle)
    {
        bRecoveryIdle = PlayClip(HopRecoveryIdle, 0.1375f, 0.125f, 1.f);
    }
    if (DodgeElapsed >= HopSeconds) FinishDodge();
}

void UOSCharacterActionComponent::OnActionLanded(const FHitResult& Hit)
{
    if (IsDodging() && bHopLaunched && !bHopCut) CutHopMomentum();
}

void UOSCharacterActionComponent::CutHopMomentum()
{
    auto* Movement = Character->GetCharacterMovement();
    const FVector Axes = InputAxes.GetClampedToMaxSize(1.0);
    const FVector Direction = Character->GetActorForwardVector() * Axes.X + Character->GetActorRightVector() * Axes.Y;
    Movement->Velocity = Direction * Movement->MaxWalkSpeed + FVector::UpVector * Movement->Velocity.Z;
    Movement->GravityScale = SavedGravity;
    bHopCut = true;
}

void UOSCharacterActionComponent::FinishDodge()
{
    auto* Movement = Character->GetCharacterMovement();
    if (DodgeClipIndex < FirstHop) Movement->BrakingDecelerationWalking = SavedBraking;
    if (bHopLaunched && !bHopCut) CutHopMomentum();
    if (InputAxes.SizeSquared2D() < 0.01)
    {
        Movement->Velocity.X = 0.0;
        Movement->Velocity.Y = 0.0;
    }
    SetMeshYaw(0.0);
    RefreshAfterAction();
}
