#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "OSAnimInstance.generated.h"

class UAnimSequence;

enum class EOSMovementPose : uint8
{
    Idle, Walk, Run, Takeoff, Fall, Land
};

UCLASS(Transient)
class OUTLINESQUADRON_API UOSAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    virtual void NativeInitializeAnimation() override;
    void RequestPose(UAnimSequence* Clip, EOSMovementPose Pose);

#if WITH_DEV_AUTOMATION_TESTS
    const UAnimSequence* GetDominantClip() const;
    float GetClipWeight(const FString& Suffix) const;
#endif

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;

private:
    friend struct FOSMovementProxy;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> Target;

    EOSMovementPose TargetPose = EOSMovementPose::Idle;
};
