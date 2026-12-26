#include "GameFramework/Character.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FPS/OSAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOSMovementInputTest, "OutlineSquadron.FPS.TestLevelInput",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FOSMovementInputTest::RunTest(const FString& Parameters)
{
    UWorld* World = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType == EWorldType::Game && Context.World()
            && Context.World()->GetPackage()->GetName() == TEXT("/Game/Lee_FPS/Test"))
        {
            World = Context.World();
            break;
        }
    }
    APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    auto* Pawn = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Test player possesses Manny"), Pawn)) return false;
    TestEqual(TEXT("Player Blueprint"), Pawn->GetClass()->GetPathName(),
        FString(TEXT("/Game/Lee_FPS/Blueprints/BP_OSPlayerCharacter.BP_OSPlayerCharacter_C")));
    const auto* Movement = Pawn->GetCharacterMovement();
    const float ApexTime = Movement->JumpZVelocity / FMath::Max(1.f, -Movement->GetGravityZ());
    TestNotNull(TEXT("Player mesh"), Pawn->GetMesh()->GetSkeletalMeshAsset());

    auto Key = [PC](FKey K, bool bDown)
    {
        PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
            K, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
    };
    auto Pose = [this, Pawn](const TCHAR* Name)
    {
        auto* Instance = Cast<UOSAnimInstance>(Pawn->GetMesh()->GetAnimInstance());
        const FString Actual = Instance ? GetNameSafe(Instance->GetDominantClip()) : TEXT("No animation instance");
        TestTrue(FString::Printf(TEXT("Expected %s, playing %s at %.2fs"), Name, *Actual,
            Pawn->GetWorld()->GetTimeSeconds()), Instance && Actual.EndsWith(Name));
    };
    auto After = [](float Delay, TFunction<void()> Step)
    {
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand(Step, Delay));
    };
    Pose(TEXT("Stand_Idle_Loop"));
    auto* Anim = Cast<UOSAnimInstance>(Pawn->GetMesh()->GetAnimInstance());
    if (!TestNotNull(TEXT("Native movement animation instance"), Anim)) return false;
    auto CheckBlend = [this, Anim](const TCHAR* From, const TCHAR* To)
    {
        const float A = Anim->GetClipWeight(From);
        const float B = Anim->GetClipWeight(To);
        TestTrue(FString::Printf(TEXT("%s (%.3f) and %s (%.3f) overlap"), From, A, To, B),
            A > 0.f && B > 0.f && FMath::IsNearlyEqual(A + B, 1.f, .001f));
    };
    Key(EKeys::W, true);
    After(.09f, [=] { CheckBlend(TEXT("Stand_Idle_Loop"), TEXT("Walk_Loop_F")); });
    After(.21f, [=,this] {
        TestTrue(TEXT("W moves forward"), Pawn->GetVelocity().X > 100);
        Pose(TEXT("Walk_Loop_F"));
        Key(EKeys::LeftShift, true);
    });
    After(.13f, [=] { CheckBlend(TEXT("Walk_Loop_F"), TEXT("Run_Loop_F")); });
    After(.72f, [=,this] {
        TestTrue(TEXT("Shift accelerates"), Pawn->GetVelocity().X > 300);
        TestTrue(TEXT("Runway supports player beyond tiles"), Pawn->GetActorLocation().X > 320 && Pawn->GetActorLocation().Z > 90);
        Pose(TEXT("Run_Loop_F"));
        Key(EKeys::LeftShift, false);
    });
    After(.10f, [=] { CheckBlend(TEXT("Run_Loop_F"), TEXT("Walk_Loop_F")); });
    After(.20f, [=,this] {
        TestTrue(TEXT("Release returns to walk"), Pawn->GetVelocity().X < 210);
        Pose(TEXT("Walk_Loop_F"));
        Key(EKeys::W, false);
        Key(EKeys::A, true);
    });
    After(.25f, [=,this] {
        TestTrue(TEXT("A strafes left"), Pawn->GetVelocity().Y < -100);
        Pose(TEXT("Walk_Loop_LL"));
        Key(EKeys::A, false);
        Key(EKeys::S, true);
    });
    After(.25f, [=,this] {
        TestTrue(TEXT("S moves backward"), Pawn->GetVelocity().X < -100);
        Pose(TEXT("Walk_Loop_B"));
        Key(EKeys::S, false);
        Key(EKeys::D, true);
    });
    After(.25f, [=,this] {
        TestTrue(TEXT("D strafes right"), Pawn->GetVelocity().Y > 100);
        Pose(TEXT("Walk_Loop_RR"));
        Key(EKeys::D, false);
        Key(EKeys::SpaceBar, true);
    });
    After(.15f, [=,this] {
        TestTrue(TEXT("Jump leaves floor"), Pawn->GetVelocity().Z > 0);
        Pose(TEXT("Jump_F_Start_Stand_Lfoot"));
        Key(EKeys::SpaceBar, false);
    });
    After(ApexTime, [=] { Pose(TEXT("Jump_Loop_Fall")); });
    After(ApexTime, [=,this] {
        TestTrue(TEXT("Back on floor"), Pawn->GetActorLocation().Z < 105 && Pawn->GetVelocity().IsNearlyZero());
        Pose(TEXT("Jump_F_Land_Stand_Light_Lfoot"));
    });
    // Allow the full 83-frame standing landing to complete before checking idle.
    After(3.f, [=] { Pose(TEXT("Stand_Idle_Loop")); });
    After(.1f, [=] {
        Key(EKeys::W, true);
        Key(EKeys::D, true);
        Key(EKeys::RightShift, true);
    });
    After(.35f, [=,this] {
        Pose(TEXT("Run_Loop_FR"));
        TestTrue(TEXT("Diagonal speed capped"), Pawn->GetVelocity().Size2D() <= 451);
        Key(EKeys::RightShift, false);
        Key(EKeys::W, false);
        Key(EKeys::D, false);
    });
    // Reverse the transition before the walk has fully faded in.
    After(.45f, [=] {
        Pose(TEXT("Stand_Idle_Loop"));
        Key(EKeys::W, true);
    });
    After(.09f, [=] {
        CheckBlend(TEXT("Stand_Idle_Loop"), TEXT("Walk_Loop_F"));
        Key(EKeys::W, false);
    });
    After(.1f, [=] { CheckBlend(TEXT("Walk_Loop_F"), TEXT("Stand_Idle_Loop")); });
    After(.3f, [=,this] {
        Pose(TEXT("Stand_Idle_Loop"));
        TestEqual(TEXT("Interrupted walk fully faded out"), Anim->GetClipWeight(TEXT("Walk_Loop_F")), 0.f);
    });
    return true;
}

#endif

