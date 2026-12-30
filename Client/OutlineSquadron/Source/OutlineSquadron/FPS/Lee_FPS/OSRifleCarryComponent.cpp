#include "FPS/Lee_FPS/OSRifleCarryComponent.h"

#include "Core/OSLog.h"
#include "Engine/World.h"
#include "FPS/Lee_FPS/OSWeaponBase.h"
#include "GameFramework/Character.h"

UOSRifleCarryComponent::UOSRifleCarryComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UOSRifleCarryComponent::BeginPlay()
{
    Super::BeginPlay();
    Character = Cast<ACharacter>(GetOwner());
    if (Character)
    {
        Character->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &UOSRifleCarryComponent::ControllerChanged);
    }
}

void UOSRifleCarryComponent::ToggleRifle()
{
    if (!IsValid(Character) || !Character->IsLocallyControlled() || !RifleClass)
    {
        return;
    }

    if (!bRifleRequested)
    {
        if (!IsValid(Rifle))
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Rifle = GetWorld()->SpawnActor<AOSWeaponBase>(RifleClass.Get(), Character->GetActorLocation(),
                Character->GetActorRotation(), Params);
        }
        if (!IsValid(Rifle) || !Rifle->Equip(Character))
        {
            UE_LOG(LogOSFPS, Warning, TEXT("Rifle setup failed on %s"), *Character->GetName());
            StowImmediately();
            return;
        }
        Rifle->SetActorHiddenInGame(DrawProgress < 0.32f);
    }

    bRifleRequested = !bRifleRequested;
    Character->OnCharacterMovementUpdated.AddUniqueDynamic(this, &UOSRifleCarryComponent::AdvanceDraw);
}

void UOSRifleCarryComponent::AdvanceDraw(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
    if (!IsValid(Rifle) || Rifle->Wielder != Character)
    {
        StowImmediately();
        return;
    }
    const float Step = DeltaSeconds / FMath::Max(0.1f, DrawSeconds);
    DrawProgress = FMath::Clamp(DrawProgress + (bRifleRequested ? Step : -Step), 0.f, 1.f);
    Rifle->SetActorHiddenInGame(DrawProgress < 0.32f);
    if (!bRifleRequested && DrawProgress <= 0.f)
    {
        StowImmediately();
    }
    else if (bRifleRequested && DrawProgress >= 1.f)
    {
        Character->OnCharacterMovementUpdated.RemoveDynamic(this, &UOSRifleCarryComponent::AdvanceDraw);
    }
}

void UOSRifleCarryComponent::StowImmediately()
{
    bRifleRequested = false;
    DrawProgress = 0.f;
    if (IsValid(Character))
    {
        Character->OnCharacterMovementUpdated.RemoveDynamic(this, &UOSRifleCarryComponent::AdvanceDraw);
    }
    if (IsValid(Rifle) && Rifle->Wielder == Character)
    {
        Rifle->Unequip();
    }
}

void UOSRifleCarryComponent::ControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
    StowImmediately();
}

void UOSRifleCarryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (IsValid(Character))
    {
        Character->ReceiveControllerChangedDelegate.RemoveDynamic(this, &UOSRifleCarryComponent::ControllerChanged);
    }
    StowImmediately();
    if (IsValid(Rifle))
    {
        Rifle->Destroy();
    }
    Rifle = nullptr;
    Character = nullptr;
    Super::EndPlay(EndPlayReason);
}
