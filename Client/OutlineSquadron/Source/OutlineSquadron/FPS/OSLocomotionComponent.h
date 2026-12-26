#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OSLocomotionComponent.generated.h"

class ACharacter;
class UCharacterMovementComponent;

UCLASS(ClassGroup=(OutlineSquadron), meta=(BlueprintSpawnableComponent))
class OUTLINESQUADRON_API UOSLocomotionComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UOSLocomotionComponent();

    UPROPERTY(EditAnywhere, Category="Locomotion", meta=(ClampMin="0.0", Units="cm/s"))
    float WalkSpeed = 180.f;

    UPROPERTY(EditAnywhere, Category="Locomotion", meta=(ClampMin="0.0", Units="cm/s"))
    float RunSpeed = 450.f;

    void Move(FVector LocalDirection);
    void SetRunning(bool bRunning);
    void SetJumpPressed(bool bPressed);
    bool IsRunSpeed(float Speed) const;

protected:
    virtual void BeginPlay() override;

private:
    UPROPERTY(Transient)
    TObjectPtr<ACharacter> Character;
};
