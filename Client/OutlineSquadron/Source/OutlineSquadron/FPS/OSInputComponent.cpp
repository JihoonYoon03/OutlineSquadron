#include "FPS/OSInputComponent.h"

#include "Core/OSLog.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "FPS/OSLocomotionComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"

UOSInputComponent::UOSInputComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UOSInputComponent::BeginPlay()
{
    Super::BeginPlay();
    APawn* Pawn = Cast<APawn>(GetOwner());
    if (!Pawn) return;
    Locomotion = Pawn->FindComponentByClass<UOSLocomotionComponent>();
    if (!Locomotion)
    {
        UE_LOG(LogOSFPS, Error, TEXT("%s needs OSLocomotionComponent"), *Pawn->GetName());
        return;
    }
    Pawn->ReceiveControllerChangedDelegate.AddDynamic(this, &UOSInputComponent::ControllerChanged);
    Pawn->ReceiveRestartedDelegate.AddDynamic(this, &UOSInputComponent::BindControls);
    // Possession can precede BeginPlay for a pawn already placed in the level.
    if (Pawn->InputComponent) BindControls(Pawn);
}

void UOSInputComponent::ControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
    if (OldController) RemoveControls();
    // ReceiveRestarted runs after PawnClientRestart creates the new input component.
}

void UOSInputComponent::BindControls(APawn* Pawn)
{
    RemoveControls();
    auto* PC = Cast<APlayerController>(Pawn->GetController());
    if (!PC || !PC->IsLocalController() || !PC->GetLocalPlayer()) return;
    auto* Enhanced = Cast<UEnhancedInputComponent>(Pawn->InputComponent);
    InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
    if (!Enhanced || !InputSubsystem.IsValid())
    {
        UE_LOG(LogOSFPS, Error, TEXT("Missing local Enhanced Input for %s"), *Pawn->GetName());
        return;
    }

    BoundInput = Enhanced;
    Controls = NewObject<UInputMappingContext>(this);
    auto Map = [this](FKey Key)
    {
        auto* Action = NewObject<UInputAction>(Controls);
        Controls->MapKey(Action, Key);
        return Action;
    };
    auto BindMove = [&](FKey Key, FVector Direction)
    {
        Enhanced->BindAction(Map(Key), ETriggerEvent::Triggered, this, &UOSInputComponent::Move, Direction);
    };
    BindMove(EKeys::W, FVector::ForwardVector);
    BindMove(EKeys::S, -FVector::ForwardVector);
    BindMove(EKeys::A, -FVector::RightVector);
    BindMove(EKeys::D, FVector::RightVector);

    UInputAction* Sprint = Map(EKeys::LeftShift);
    Controls->MapKey(Sprint, EKeys::RightShift);
    Enhanced->BindAction(Sprint, ETriggerEvent::Started, this, &UOSInputComponent::Run, true);
    Enhanced->BindAction(Sprint, ETriggerEvent::Completed, this, &UOSInputComponent::Run, false);
    UInputAction* JumpAction = Map(EKeys::SpaceBar);
    Enhanced->BindAction(JumpAction, ETriggerEvent::Started, this, &UOSInputComponent::Jump, true);
    Enhanced->BindAction(JumpAction, ETriggerEvent::Completed, this, &UOSInputComponent::Jump, false);
    Pawn->InputComponent->BindAxisKey(EKeys::MouseX, this, &UOSInputComponent::Turn);
    Pawn->InputComponent->BindAxisKey(EKeys::MouseY, this, &UOSInputComponent::Look);
    InputSubsystem->AddMappingContext(Controls, 0);
}

void UOSInputComponent::RemoveControls()
{
    if (InputSubsystem.IsValid() && Controls)
    {
        InputSubsystem->RemoveMappingContext(Controls);
    }
    if (auto* Input = BoundInput.Get())
    {
        Input->ClearBindingsForObject(this);
        Input->AxisKeyBindings.RemoveAll([this](const FInputAxisKeyBinding& Binding)
        {
            return Binding.AxisDelegate.IsBoundToObject(this);
        });
    }
    if (Controls && IsValid(Locomotion))
    {
        Run(false);
        Jump(false);
    }
    BoundInput.Reset();
    InputSubsystem.Reset();
    Controls = nullptr;
}

void UOSInputComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (APawn* Pawn = Cast<APawn>(GetOwner()))
    {
        Pawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &UOSInputComponent::ControllerChanged);
        Pawn->ReceiveRestartedDelegate.RemoveDynamic(this, &UOSInputComponent::BindControls);
    }
    RemoveControls();
    Super::EndPlay(Reason);
}

void UOSInputComponent::Move(FVector Direction) { Locomotion->Move(Direction); }
void UOSInputComponent::Run(bool bPressed) { Locomotion->SetRunning(bPressed); }
void UOSInputComponent::Jump(bool bPressed) { Locomotion->SetJumpPressed(bPressed); }
void UOSInputComponent::Turn(float Value) { CastChecked<APawn>(GetOwner())->AddControllerYawInput(YawSensitivity * Value); }
void UOSInputComponent::Look(float Value) { CastChecked<APawn>(GetOwner())->AddControllerPitchInput(PitchSensitivity * Value); }

