#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OSRifleCarryComponent.generated.h"

class ACharacter;
class AController;
class APawn;
class AOSWeaponBase;
class UAnimSequence;
class UAnimSequenceBase;

UENUM(BlueprintType)
enum class EOSRiflePose : uint8
{
    Draw, Idle, Walk, Run, Stop, Jump, Fall, Land, Crouch, CrouchWalk, Slide, Roll, Hop
};

/** Maintains one local rifle across reversible draw and stow transitions. */
UCLASS(ClassGroup=(OutlineSquadron), meta=(BlueprintSpawnableComponent))
class OUTLINESQUADRON_API UOSRifleCarryComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UOSRifleCarryComponent();

    UFUNCTION(BlueprintCallable, Category="Rifle")
    void ToggleRifle();

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Rifle")
    TSubclassOf<AOSWeaponBase> RifleClass;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Rifle", meta=(ClampMin="0.1", Units="s"))
    float DrawSeconds = 0.55f;

    UPROPERTY(EditDefaultsOnly, Category="Rifle")
    TMap<EOSRiflePose, TObjectPtr<UAnimSequence>> CarryClips;

    /** Map the character's existing full-body montages to their arm poses. */
    UPROPERTY(EditDefaultsOnly, Category="Rifle")
    TMap<TObjectPtr<UAnimSequenceBase>, EOSRiflePose> ActionPoses;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Rifle")
    TObjectPtr<AOSWeaponBase> Rifle;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Rifle")
    bool bRifleRequested = false;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Rifle")
    float DrawProgress = 0.f;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UPROPERTY(Transient)
    TObjectPtr<ACharacter> Character;

    UFUNCTION()
    void AdvanceDraw(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

    UFUNCTION()
    void ControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

    void StowImmediately();
};
