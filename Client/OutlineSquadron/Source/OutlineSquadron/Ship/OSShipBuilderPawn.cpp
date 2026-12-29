#include "Ship/OSShipBuilderPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Kismet/KismetMathLibrary.h"

AOSShipBuilderPawn::AOSShipBuilderPawn()
{
	PrimaryActorTick.bCanEverTick = false;

	bUseControllerRotationPitch = true;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	CameraRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CameraRoot"));
	SetRootComponent(CameraRoot);

	CameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("CameraComponent"));
	CameraComponent->SetupAttachment(CameraRoot);
	CameraComponent->bUsePawnControlRotation = true;
}

void AOSShipBuilderPawn::MoveCameraWorld(const FVector& WorldDelta)
{
	if (!WorldDelta.IsNearlyZero())
	{
		AddActorWorldOffset(WorldDelta);
	}
}

FRotator AOSShipBuilderPawn::PlaceAndLookAt(const FVector& StartLocation, const FVector& LookAtTarget)
{
	SetActorLocation(StartLocation);
	const FRotator LookRot = UKismetMathLibrary::FindLookAtRotation(StartLocation, LookAtTarget);
	SetActorRotation(LookRot);
	return LookRot;
}
