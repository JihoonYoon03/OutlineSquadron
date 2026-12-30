#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "OSRifleAnimInstance.generated.h"

/** Parent of the existing post-process AnimBP. Its graph still supplies locomotion and DefaultSlot. */
UCLASS(Transient, Blueprintable)
class OUTLINESQUADRON_API UOSRifleAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
