#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "OSShipBuilderGameMode.generated.h"

/**
 * Local-only GameMode for hangar / L_Dev_Yoon ship builder testing.
 * Wires AOSShipBuilderPawn, AOSShipBuilderPlayerController, and AOSShipBuilderHUD.
 */
UCLASS()
class OUTLINESQUADRON_API AOSShipBuilderGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AOSShipBuilderGameMode();
};
