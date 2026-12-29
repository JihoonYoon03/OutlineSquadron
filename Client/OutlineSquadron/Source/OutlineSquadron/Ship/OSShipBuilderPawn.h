#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "OSShipBuilderPawn.generated.h"

class UCameraComponent;
class USceneComponent;

/**
 * Free-fly 3D builder camera pawn (Space Engineers / Creative style).
 * Moved and oriented directly by AOSShipBuilderPlayerController (WASD + Mouse Look).
 */
UCLASS(Blueprintable)
class OUTLINESQUADRON_API AOSShipBuilderPawn : public APawn
{
	GENERATED_BODY()

public:
	AOSShipBuilderPawn();

	/** Moves the camera pawn in world space by WorldDelta. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Camera")
	void MoveCameraWorld(const FVector& WorldDelta);

	/** Places the camera at StartLocation looking toward LookAtTarget and returns the initial aim rotation. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Camera")
	FRotator PlaceAndLookAt(const FVector& StartLocation, const FVector& LookAtTarget);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> CameraRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> CameraComponent;
};
