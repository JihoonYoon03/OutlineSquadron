#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OSInputComponent.generated.h"

class APawn;
class AController;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;
class UOSLocomotionComponent;

UCLASS(ClassGroup=(OutlineSquadron), meta=(BlueprintSpawnableComponent))
class OUTLINESQUADRON_API UOSInputComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UOSInputComponent();

    UPROPERTY(EditAnywhere, Category="Mouse")
    float YawSensitivity = 1.f;

    UPROPERTY(EditAnywhere, Category="Mouse")
    float PitchSensitivity = -2.f;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UFUNCTION()
    void BindControls(APawn* Pawn);

    UFUNCTION()
    void ControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

    void RemoveControls();
    void Move(FVector Direction);
    void Run(bool bPressed);
    void Jump(bool bPressed);
    void Turn(float Value);
    void Look(float Value);

    UPROPERTY(Transient)
    TObjectPtr<UInputMappingContext> Controls;

    UPROPERTY(Transient)
    TObjectPtr<UOSLocomotionComponent> Locomotion;

    TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> InputSubsystem;
    TWeakObjectPtr<UEnhancedInputComponent> BoundInput;
};
