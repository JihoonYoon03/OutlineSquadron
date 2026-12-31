#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FPS/Lee_FPS/Character/OSCharacterTypes.h"
#include "OSCharacterActionComponent.generated.h"

class AOSSoldierCharacter;
class UAnimInstance;
class UAnimSequence;
class USpringArmComponent;

/** Resolves input and drives full-body actions on the existing movement update. */
UCLASS(BlueprintType, ClassGroup=(OutlineSquadron))
class OUTLINESQUADRON_API UOSCharacterActionComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UOSCharacterActionComponent();

    UFUNCTION(BlueprintPure, Category="Character Actions")
    bool IsDodging() const { return ActiveAction == EOSCharacterAction::Dodge; }

    UFUNCTION(BlueprintPure, Category="Character Actions")
    bool IsSliding() const { return ActiveAction == EOSCharacterAction::Slide; }

    UFUNCTION(BlueprintPure, Category="Character Actions")
    bool IsInCrouchStance() const { return Stance == EOSCharacterStance::Crouched; }

    UFUNCTION(BlueprintPure, Category="Character Actions")
    bool IsCrouchHeld() const { return bCrouchHeld; }

    UFUNCTION(BlueprintPure, Category="Character Actions")
    bool IsStraightAhead(FVector MoveAxes) const;

    UFUNCTION(BlueprintPure, Category="Character Actions")
    bool CanRequestJump() const;

    UFUNCTION(BlueprintCallable, Category="Character Actions")
    bool RequestDodge();

    UFUNCTION(BlueprintCallable, Category="Character Actions")
    void SetCrouchInput(bool bHeld, bool bCanceled);

    UFUNCTION(BlueprintCallable, Category="Character Actions")
    void ResetSprint();

    /** True while a special action owns the slot, including its first and last updates. */
    UFUNCTION(BlueprintCallable, Category="Character Actions")
    bool AdvanceActions(float DeltaSeconds, FVector MoveAxes, bool bRunHeld);

    UFUNCTION(BlueprintPure, Category="Character Actions")
    bool CanSteer() const;

    UFUNCTION(BlueprintPure, Category="Character Actions")
    double GetActionCameraDrop() const { return CameraDrop; }

    UFUNCTION(BlueprintCallable, Category="Character Actions")
    void ResetActionState();

    EOSCharacterMovementState GetMovementState() const { return MovementState; }
    EOSCharacterStance GetStance() const { return Stance; }
    EOSCharacterAction GetActiveAction() const { return ActiveAction; }

    // Left/right rolls, side hops, then back, back-left and back-right hops.
    UPROPERTY(EditDefaultsOnly, Category="Dodge")
    TArray<TObjectPtr<UAnimSequence>> DodgeClips;

    UPROPERTY(EditDefaultsOnly, Category="Dodge")
    TObjectPtr<UAnimSequence> HopRecoveryIdle;

    UPROPERTY(EditDefaultsOnly, Category="Dodge", meta=(ClampMin="0", Units="cm"))
    double RollDistance = 437.5;

    UPROPERTY(EditDefaultsOnly, Category="Dodge", meta=(ClampMin="0", Units="cm"))
    double SideHopDistance = 312.5;

    UPROPERTY(EditDefaultsOnly, Category="Dodge", meta=(ClampMin="0", Units="cm"))
    double BackHopDistance = 275.0;

    // Left/right starts, loop, idle/walk/run exits.
    UPROPERTY(EditDefaultsOnly, Category="Slide")
    TArray<TObjectPtr<UAnimSequence>> SlideClips;

    UPROPERTY(EditDefaultsOnly, Category="Slide", meta=(ClampMin="0", Units="s"))
    double SlideRunSeconds = 0.8;

    UPROPERTY(EditDefaultsOnly, Category="Slide", meta=(ClampMin="0"))
    double SlideSpeed = 720.0;

    UPROPERTY(EditDefaultsOnly, Category="Slide", meta=(ClampMin="0"))
    double SlideBraking = 540.0;

    // 0..5 loops, 6/7 enter/exit, 8..17 turns, 18/19 slide to crouch.
    UPROPERTY(EditDefaultsOnly, Category="Crouch")
    TArray<TObjectPtr<UAnimSequence>> CrouchClips;

    UPROPERTY(EditDefaultsOnly, Category="Crouch", meta=(ClampMin="0"))
    double CrouchSpeed = 160.0;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    bool CanStartGroundAction() const;
    bool ShouldUpdateCrouch() const;
    bool UpdateActionState(float DeltaSeconds, FVector MoveAxes, bool bRunHeld);
    void RefreshAfterAction();
    EOSCharacterMovementState ResolveMovement(const AOSSoldierCharacter& Soldier,
        FVector MoveAxes, bool bRunHeld) const;

    UAnimInstance* GetPostProcess() const;
    bool PlayClip(UAnimSequence* Clip, float BlendIn, float BlendOut, float Rate, int32 Loops = 1) const;
    void StopClip(float BlendOut) const;
    bool IsLeftFootDown() const;
    void SavePose();
    void SetMeshYaw(double Yaw);
    void SetCameraDrop(double Drop);
    void RestorePose();

    void BeginDodge();
    void AdvanceDodge(float DeltaSeconds);
    void CutHopMomentum();
    void FinishDodge();

    UFUNCTION()
    void OnActionLanded(const FHitResult& Hit);

    void BeginSlide();
    void AdvanceSlide(float DeltaSeconds, bool bRunHeld);
    void ReleaseSlideControl();
    void FinishSlide();

    void EnterCrouchStance();
    void AdvanceCrouch(float DeltaSeconds);
    void SelectCrouchWalk();
    void StartCrouchTurn();
    void PlayCrouchPose(int32 Index);
    void LeaveCrouchStance();

    UPROPERTY(Transient)
    TObjectPtr<AOSSoldierCharacter> Character;

    UPROPERTY(Transient)
    TObjectPtr<USpringArmComponent> CameraArm;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Character Actions", meta=(AllowPrivateAccess="true"))
    EOSCharacterMovementState MovementState = EOSCharacterMovementState::Idle;

    // Intentional posture, independent of a temporarily lowered capsule during a slide.
    UPROPERTY(Transient, BlueprintReadOnly, Category="Character Actions", meta=(AllowPrivateAccess="true"))
    EOSCharacterStance Stance = EOSCharacterStance::Standing;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Character Actions", meta=(AllowPrivateAccess="true"))
    EOSCharacterAction ActiveAction = EOSCharacterAction::None;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Character Actions", meta=(AllowPrivateAccess="true"))
    EOSCharacterAction PendingAction = EOSCharacterAction::None;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Character Actions", meta=(AllowPrivateAccess="true"))
    double SprintTime = 0.0;

    bool bCrouchHeld = false;

    FVector InputAxes = FVector::ZeroVector;
    FRotator SavedMeshRotation = FRotator::ZeroRotator;
    FVector CameraBase = FVector::ZeroVector;
    double StandingHeight = 0.0;
    double CameraDrop = 0.0;
    float SavedBraking = 0.f;

    int32 DodgeClipIndex = INDEX_NONE;
    double DodgeElapsed = 0.0;
    FVector DodgeDirection = FVector::ZeroVector;
    double RollYaw = 0.0;
    float SavedGravity = 0.f;
    bool bHopLaunched = false;
    bool bHopCut = false;
    bool bRecoveryIdle = false;

    double SlideTime = 0.0;
    double SlideYaw = 0.0;
    bool bSlideRising = false;
    bool bSlideFree = false;

    float SavedCrouchSpeed = 0.f;
    int32 CrouchPose = INDEX_NONE;
    double PoseAge = 0.0;
    double CrouchYaw = 0.0;
    double TurnTarget = 0.0;
    double TurnStart = 0.0;
    double TurnArc = 0.0;
    double TurnAlpha = 1.0;
    double TurnDuration = 0.4;
    bool bWasMoving = false;
};
