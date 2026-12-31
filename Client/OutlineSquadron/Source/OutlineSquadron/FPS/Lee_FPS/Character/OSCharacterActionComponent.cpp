#include "FPS/Lee_FPS/Character/OSCharacterActionComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "FPS/Lee_FPS/Character/OSSoldierCharacter.h"
#include "FPS/OSLocomotionComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"

namespace
{
    const FName ActionSlot(TEXT("DefaultSlot"));
}

UOSCharacterActionComponent::UOSCharacterActionComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

bool UOSCharacterActionComponent::IsStraightAhead(FVector MoveAxes) const
{
    return MoveAxes.X > 0.1 && FMath::Abs(MoveAxes.Y) < 0.01;
}

void UOSCharacterActionComponent::BeginPlay()
{
    Super::BeginPlay();
    Character = Cast<AOSSoldierCharacter>(GetOwner());
    if (Character)
    {
        CameraArm = Character->FindComponentByClass<USpringArmComponent>();
        Character->LandedDelegate.AddUniqueDynamic(this, &UOSCharacterActionComponent::OnActionLanded);
    }
}

void UOSCharacterActionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Character)
    {
        Character->LandedDelegate.RemoveDynamic(this, &UOSCharacterActionComponent::OnActionLanded);
    }
    ResetActionState();
    CameraArm = nullptr;
    Character = nullptr;
    Super::EndPlay(Reason);
}

bool UOSCharacterActionComponent::CanStartGroundAction() const
{
    const auto* Soldier = Cast<AOSSoldierCharacter>(GetOwner());
    return Soldier && ActiveAction == EOSCharacterAction::None && !IsInCrouchStance()
        && !Soldier->bIsCrouched && Soldier->GetCharacterMovement()->IsMovingOnGround();
}

bool UOSCharacterActionComponent::CanRequestJump() const
{
    // CharacterMovement still owns jump count and airborne eligibility.
    return !bCrouchHeld && PendingAction == EOSCharacterAction::None
        && ActiveAction == EOSCharacterAction::None && !IsInCrouchStance();
}

bool UOSCharacterActionComponent::ShouldUpdateCrouch() const
{
    // Finish the stand-up animation even after C is released.
    return IsInCrouchStance() || (bCrouchHeld && CanStartGroundAction());
}

bool UOSCharacterActionComponent::RequestDodge()
{
    if (bCrouchHeld || PendingAction != EOSCharacterAction::None || !CanStartGroundAction())
    {
        return false;
    }
    PendingAction = EOSCharacterAction::Dodge;
    return true;
}

void UOSCharacterActionComponent::SetCrouchInput(bool bHeld, bool bCanceled)
{
    if (bCanceled && PendingAction == EOSCharacterAction::Slide)
    {
        PendingAction = EOSCharacterAction::None;
    }
    else if (!bCanceled && bHeld && !bCrouchHeld && CanStartGroundAction() && PendingAction == EOSCharacterAction::None)
    {
        PendingAction = EOSCharacterAction::Slide;
    }
    // A completed tap still has one opportunity to slide. Holding C controls the exit stance.
    bCrouchHeld = bHeld && !bCanceled;
}

EOSCharacterMovementState UOSCharacterActionComponent::ResolveMovement(
    const AOSSoldierCharacter& Soldier, FVector MoveAxes, bool bRunHeld) const
{
    const auto* Movement = Soldier.GetCharacterMovement();
    if (Movement->IsFalling()) return EOSCharacterMovementState::Airborne;
    if (ActiveAction != EOSCharacterAction::None) return EOSCharacterMovementState::GroundAction;

    const FVector Velocity = Movement->Velocity;
    const double Speed = Velocity.Size2D();
    if (Speed <= 5.0) return EOSCharacterMovementState::Idle;
    const auto* Locomotion = Soldier.GetLocomotionComponent();
    if (IsInCrouchStance() || Soldier.bIsCrouched || !Locomotion || !Locomotion->IsRunSpeed(static_cast<float>(Speed)))
    {
        return EOSCharacterMovementState::Walk;
    }

    // Preserve the 22.5 degree forward cone and require sustained input, not residual velocity.
    const bool bForwardRun = bRunHeld && IsStraightAhead(MoveAxes) && Movement->IsMovingOnGround()
        && Movement->GetCurrentAcceleration().SizeSquared2D() > 1.0
        && FVector::DotProduct(Velocity, Soldier.GetActorForwardVector()) > 0.92388 * Speed;
    return bForwardRun ? EOSCharacterMovementState::Sprint : EOSCharacterMovementState::Run;
}

bool UOSCharacterActionComponent::UpdateActionState(float DeltaSeconds, FVector MoveAxes,
    bool bRunHeld)
{
    const auto* Soldier = Cast<AOSSoldierCharacter>(GetOwner());
    if (!Soldier)
    {
        ResetActionState();
        return false;
    }

    // Consume once, even when the requested action is no longer eligible.
    const EOSCharacterAction Request = PendingAction;
    PendingAction = EOSCharacterAction::None;
    MovementState = ResolveMovement(*Soldier, MoveAxes, bRunHeld);
    const bool bSprinting = MovementState == EOSCharacterMovementState::Sprint;
    SprintTime = bSprinting ? SprintTime + FMath::Max(DeltaSeconds, 0.f) : 0.0;

    if (Request == EOSCharacterAction::None || !CanStartGroundAction()) return false;
    if (Request == EOSCharacterAction::Dodge && MoveAxes.Size2D() <= 0.1) return false;
    if (Request == EOSCharacterAction::Slide && (!bSprinting || SprintTime < SlideRunSeconds || !Soldier->CanCrouch()))
    {
        return false;
    }

    ActiveAction = Request;
    MovementState = EOSCharacterMovementState::GroundAction;
    SprintTime = 0.0;
    return true;
}

void UOSCharacterActionComponent::ResetSprint()
{
    SprintTime = 0.0;
    if (MovementState == EOSCharacterMovementState::Sprint) MovementState = EOSCharacterMovementState::Run;
}

void UOSCharacterActionComponent::RefreshAfterAction()
{
    ActiveAction = EOSCharacterAction::None;
    const auto* Soldier = Cast<AOSSoldierCharacter>(GetOwner());
    MovementState = Soldier ? ResolveMovement(*Soldier, FVector::ZeroVector, false) : EOSCharacterMovementState::Idle;
}

bool UOSCharacterActionComponent::AdvanceActions(float DeltaSeconds, FVector MoveAxes, bool bRunHeld)
{
    if (!Character || !Character->GetMesh() || !Character->GetCharacterMovement()) return false;
    InputAxes = MoveAxes;
    if (bRecoveryIdle && (MoveAxes.SizeSquared2D() > 0.01 || !Character->GetCharacterMovement()->IsMovingOnGround()))
    {
        StopClip(0.08f);
        bRecoveryIdle = false;
    }

    const bool bStarted = UpdateActionState(DeltaSeconds, MoveAxes, bRunHeld);
    if (bStarted)
    {
        bRecoveryIdle = false;
        if (IsDodging()) BeginDodge();
        else BeginSlide();
    }
    else if (IsDodging())
    {
        AdvanceDodge(DeltaSeconds);
    }
    else if (IsSliding())
    {
        AdvanceSlide(DeltaSeconds, bRunHeld);
    }
    else if (ShouldUpdateCrouch())
    {
        if (!IsInCrouchStance()) EnterCrouchStance();
        else AdvanceCrouch(DeltaSeconds);
    }
    else
    {
        return false;
    }
    // Suppress the normal stop slot even on the frame of a failed or completed action.
    return true;
}

void UOSCharacterActionComponent::ResetActionState()
{
    InputAxes = FVector::ZeroVector;
    if (Character && Character->GetCharacterMovement() && Character->GetMesh())
    {
        if (IsDodging() || IsSliding() || bRecoveryIdle) StopClip(0.08f);
        if (IsDodging()) FinishDodge();
        if (IsSliding()) FinishSlide();
        if (IsInCrouchStance()) LeaveCrouchStance();
    }
    ActiveAction = PendingAction = EOSCharacterAction::None;
    MovementState = EOSCharacterMovementState::Idle;
    Stance = EOSCharacterStance::Standing;
    SprintTime = 0.0;
    bCrouchHeld = false;
    bRecoveryIdle = false;
}

UAnimInstance* UOSCharacterActionComponent::GetPostProcess() const
{
    return Character->GetMesh()->GetPostProcessInstance();
}

bool UOSCharacterActionComponent::PlayClip(UAnimSequence* Clip, float BlendIn, float BlendOut,
    float Rate, int32 Loops) const
{
    UAnimInstance* Post = GetPostProcess();
    return IsValid(Post) && IsValid(Clip)
        && Post->PlaySlotAnimationAsDynamicMontage(Clip, ActionSlot, BlendIn, BlendOut, Rate, Loops) != nullptr;
}

void UOSCharacterActionComponent::StopClip(float BlendOut) const
{
    if (UAnimInstance* Post = GetPostProcess(); IsValid(Post))
    {
        Post->StopSlotAnimation(BlendOut, ActionSlot);
    }
}

bool UOSCharacterActionComponent::IsLeftFootDown() const
{
    const auto* Mesh = Character->GetMesh();
    static const FName LeftFoot(TEXT("foot_l"));
    static const FName RightFoot(TEXT("foot_r"));
    return Mesh->GetSocketLocation(LeftFoot).Z <= Mesh->GetSocketLocation(RightFoot).Z;
}

void UOSCharacterActionComponent::SavePose()
{
    SavedMeshRotation = Character->GetMesh()->GetRelativeRotation();
    StandingHeight = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    CameraBase = CameraArm ? CameraArm->TargetOffset : FVector::ZeroVector;
}

void UOSCharacterActionComponent::SetMeshYaw(double Yaw)
{
    FRotator Rotation = SavedMeshRotation;
    Rotation.Yaw += Yaw;
    Character->GetMesh()->SetRelativeRotation(Rotation, false, nullptr, ETeleportType::TeleportPhysics);
}

void UOSCharacterActionComponent::SetCameraDrop(double Drop)
{
    CameraDrop = Drop;
    if (CameraArm)
    {
        const double HalfHeight = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
        CameraArm->TargetOffset = CameraBase + FVector::UpVector * (StandingHeight - HalfHeight - Drop);
    }
}

void UOSCharacterActionComponent::RestorePose()
{
    SetMeshYaw(0.0);
    CameraDrop = 0.0;
    if (CameraArm) CameraArm->TargetOffset = CameraBase;
}
