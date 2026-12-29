#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "OSShipBuilderHUD.generated.h"

class AOSShipBuilderPlayerController;

/**
 * Lightweight Canvas HUD for W02 ship builder prototype testing.
 * Displays real-time ship stats, aiming crosshair, hotkeys, and the Warframe-style
 * 2-level Q-hold radial quick-slot palette.
 */
UCLASS()
class OUTLINESQUADRON_API AOSShipBuilderHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawRadialPalette(const AOSShipBuilderPlayerController* PC, UFont* Font);
	void DrawClearConfirmDialog(const AOSShipBuilderPlayerController* PC, UFont* Font);
	void DrawCircleOutline(const FVector2D& Center, float Radius, int32 Segments, const FLinearColor& Color, float Thickness);
};
