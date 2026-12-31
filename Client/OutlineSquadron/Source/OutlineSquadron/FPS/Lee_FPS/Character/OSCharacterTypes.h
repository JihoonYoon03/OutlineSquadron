#pragma once

#include "CoreMinimal.h"
#include "OSCharacterTypes.generated.h"

UENUM(BlueprintType)
enum class EOSCharacterMovementState : uint8
{
    Idle,
    Walk,
    Run,
    Sprint,
    Airborne,
    GroundAction
};

UENUM(BlueprintType)
enum class EOSCharacterStance : uint8
{
    Standing,
    Crouched
};

UENUM(BlueprintType)
enum class EOSCharacterAction : uint8
{
    None,
    Dodge,
    Slide
};
