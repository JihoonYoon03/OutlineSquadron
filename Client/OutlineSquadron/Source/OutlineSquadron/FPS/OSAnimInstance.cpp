#include "FPS/OSAnimInstance.h"

#include "Animation/AnimationPoseData.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "FPS/OSAnimationComponent.h"
#include "GameFramework/Actor.h"

namespace
{
    bool IsGait(EOSMovementPose Pose)
    {
        return Pose == EOSMovementPose::Walk || Pose == EOSMovementPose::Run;
    }

    float TransitionSeconds(EOSMovementPose From, EOSMovementPose To)
    {
        if (To == EOSMovementPose::Takeoff) return .09f;
        if (To == EOSMovementPose::Fall) return .12f;
        if (From == EOSMovementPose::Fall || To == EOSMovementPose::Land) return .11f;
        if (From == EOSMovementPose::Land) return .16f;
        if (IsGait(From) && IsGait(To)) return From == To ? .15f : .22f;
        return .20f;
    }

    struct FOSClipSample
    {
        // All sequences remain referenced by the animation component's UPROPERTYs.
        UAnimSequence* Clip;
        EOSMovementPose Pose;
        float Time = 0.f;
        float Weight = 0.f;
        float StartWeight = 0.f;

        bool Loops() const
        {
            return Pose != EOSMovementPose::Takeoff && Pose != EOSMovementPose::Land;
        }

        void Extract(FAnimationPoseData& Output) const
        {
            // CharacterMovement owns capsule displacement. Strip the clip's root motion.
            Clip->GetAnimationPose(Output, FAnimExtractContext(Time, true, {}, Loops()));
        }
    };
}

// PreUpdate snapshots the clips on the game thread. Evaluate only reads that snapshot.
struct FOSMovementProxy final : FAnimInstanceProxy
{
    explicit FOSMovementProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

    TArray<FOSClipSample, TInlineAllocator<4>> Samples;
    float Elapsed = 0.f;
    float Duration = 0.f;

    virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
        const auto* Anim = CastChecked<UOSAnimInstance>(Instance);
        UAnimSequence* Target = Anim->Target;
        if (!Target) return;

        const EOSMovementPose Pose = Anim->TargetPose;
        if (Samples.IsEmpty() || Samples.Last().Clip != Target)
        {
            Elapsed = 0.f;
            Duration = Samples.IsEmpty() ? 0.f : TransitionSeconds(Samples.Last().Pose, Pose);
            FOSClipSample Next{Target, Pose};
            if (!Samples.IsEmpty() && IsGait(Pose) && IsGait(Samples.Last().Pose))
            {
                const auto& Previous = Samples.Last();
                const float Phase = Previous.Time / FMath::Max(Previous.Clip->GetPlayLength(), UE_SMALL_NUMBER);
                Next.Time = Phase * Target->GetPlayLength();
            }

            // Preserve all contributions on a rapid reversal, including a returning clip.
            for (int32 I = Samples.Num() - 1; I >= 0; --I)
            {
                auto& Sample = Samples[I];
                Sample.StartWeight = Sample.Weight;
                if (Sample.Clip == Target && Sample.Loops())
                {
                    Next = Sample;
                    Samples.RemoveAt(I);
                }
            }
            Samples.Add(Next);
        }

        Elapsed += DeltaSeconds;
        const float Alpha = Duration > 0.f ? FMath::SmoothStep(0.f, Duration, Elapsed) : 1.f;
        for (int32 I = Samples.Num() - 1; I >= 0; --I)
        {
            auto& Sample = Samples[I];
            const bool bTarget = I == Samples.Num() - 1;
            Sample.Weight = FMath::Lerp(Sample.StartWeight, bTarget ? 1.f : 0.f, Alpha);
            if (!bTarget && Sample.Weight < ZERO_ANIMWEIGHT_THRESH)
            {
                Samples.RemoveAt(I);
                continue;
            }
            const float Length = Sample.Clip->GetPlayLength();
            Sample.Time += DeltaSeconds;
            if (Sample.Time >= Length)
            {
                Sample.Time = Sample.Loops() && Length > 0.f ? FMath::Fmod(Sample.Time, Length) : Length;
            }
        }
    }

    virtual bool Evaluate(FPoseContext& Output) override
    {
        if (Samples.IsEmpty())
        {
            Output.ResetToRefPose();
            return true;
        }

        FAnimationPoseData Result(Output);
        Samples[0].Extract(Result);
        float Total = Samples[0].Weight;
        for (int32 I = 1; I < Samples.Num(); ++I)
        {
            FPoseContext Incoming(Output);
            FAnimationPoseData Data(Incoming);
            Samples[I].Extract(Data);
            const float Combined = Total + Samples[I].Weight;
            FAnimationRuntime::BlendTwoPosesTogetherInPlace(Result, Data, Total / Combined);
            Total = Combined;
        }
        return true;
    }
};

void UOSAnimInstance::NativeInitializeAnimation()
{
    Super::NativeInitializeAnimation();
    const AActor* Owner = GetOwningActor();
    if (const auto* Clips = Owner ? Owner->FindComponentByClass<UOSAnimationComponent>() : nullptr)
    {
        RequestPose(Clips->GetIdleClip(), EOSMovementPose::Idle);
    }
}

void UOSAnimInstance::RequestPose(UAnimSequence* Clip, EOSMovementPose Pose)
{
    if (!Clip) return;
    Target = Clip;
    TargetPose = Pose;
}

FAnimInstanceProxy* UOSAnimInstance::CreateAnimInstanceProxy()
{
    return new FOSMovementProxy(this);
}

void UOSAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete Proxy;
}

#if WITH_DEV_AUTOMATION_TESTS
const UAnimSequence* UOSAnimInstance::GetDominantClip() const
{
    const FOSClipSample* Best = nullptr;
    for (const auto& Sample : GetProxyOnGameThread<FOSMovementProxy>().Samples)
    {
        if (!Best || Sample.Weight > Best->Weight) Best = &Sample;
    }
    return Best ? Best->Clip : nullptr;
}

float UOSAnimInstance::GetClipWeight(const FString& Suffix) const
{
    float Weight = 0.f;
    for (const auto& Sample : GetProxyOnGameThread<FOSMovementProxy>().Samples)
    {
        if (Sample.Clip->GetName().EndsWith(Suffix)) Weight += Sample.Weight;
    }
    return Weight;
}
#endif

