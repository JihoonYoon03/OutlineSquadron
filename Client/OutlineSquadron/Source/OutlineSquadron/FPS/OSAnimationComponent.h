#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OSAnimationComponent.generated.h"

class ACharacter;
class UAnimSequence;
class UOSLocomotionComponent;

UCLASS(ClassGroup=(OutlineSquadron), meta=(BlueprintSpawnableComponent))
class OUTLINESQUADRON_API UOSAnimationComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UOSAnimationComponent();
    UAnimSequence* GetIdleClip() const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UFUNCTION()
    void UpdatePose(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

    UPROPERTY(Transient)
    TObjectPtr<ACharacter> Character;

    UPROPERTY(Transient)
    TObjectPtr<UOSLocomotionComponent> Locomotion;

    /** Start blending into the airborne loop as upward speed drops below this value. */
    UPROPERTY(EditDefaultsOnly, Category="Jump", meta=(Units="cm/s", ClampMin="0", UIMax="300"))
    float AirborneBlendStartSpeed = 100.f;

    UPROPERTY(EditDefaultsOnly, Category="Clips")
    TObjectPtr<UAnimSequence> Idle;

    // Clockwise from forward: F, FR, RR, BR, B, BL, LL, FL.
    UPROPERTY(EditDefaultsOnly, EditFixedSize, Category="Clips")
    TArray<TObjectPtr<UAnimSequence>> Walking;

    UPROPERTY(EditDefaultsOnly, EditFixedSize, Category="Clips")
    TArray<TObjectPtr<UAnimSequence>> Running;

    UPROPERTY(EditDefaultsOnly, Category="Clips")
    TObjectPtr<UAnimSequence> Takeoff;

    UPROPERTY(EditDefaultsOnly, Category="Clips")
    TObjectPtr<UAnimSequence> Fall;

    UPROPERTY(EditDefaultsOnly, Category="Clips")
    TObjectPtr<UAnimSequence> Landing;

    bool bWasFalling = false;
    float LandingTime = 0.f;
};
