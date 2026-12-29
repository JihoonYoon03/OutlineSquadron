#include "Ship/OSShipBuilderGameMode.h"

#include "Ship/OSShipBuilderHUD.h"
#include "Ship/OSShipBuilderPawn.h"
#include "Ship/OSShipBuilderPlayerController.h"

AOSShipBuilderGameMode::AOSShipBuilderGameMode()
{
	DefaultPawnClass = AOSShipBuilderPawn::StaticClass();
	PlayerControllerClass = AOSShipBuilderPlayerController::StaticClass();
	HUDClass = AOSShipBuilderHUD::StaticClass();
}
