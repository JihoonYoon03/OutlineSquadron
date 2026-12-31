#include "FPS/Lee_FPS/OSRifleAnimInstance.h"

#include "Animation/AnimationPoseData.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "BoneContainer.h"
#include "FPS/Lee_FPS/Character/OSSoldierCharacter.h"
#include "FPS/Lee_FPS/OSEquipmentComponent.h"
#include "FPS/Lee_FPS/OSWeaponBase.h"
#include "FPS/Lee_FPS/OSWeaponDataAsset.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ReferenceSkeleton.h"

namespace
{
    struct FOSCarrySample
    {
        UAnimSequence* Clip = nullptr;
        float Time = 0.f;
        float Weight = 0.f;
        float StartWeight = 0.f;
    };

    FTransform BoneToComponent(const FCompactPose& Pose, FCompactPoseBoneIndex Index)
    {
        FTransform Result = Pose[Index];
        for (auto Parent = Pose.GetParentBoneIndex(Index); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
        {
            Result *= Pose[Parent];
        }
        Result.NormalizeRotation();
        return Result;
    }

    // Solve two rigid segments in the left clavicle's space. Rotate the animated
    // elbow plane with the reach direction so it follows the torso during rolls.
    void SolveSupportArm(FCompactPose& Pose, FCompactPoseBoneIndex UpperArm,
        FCompactPoseBoneIndex Forearm, FCompactPoseBoneIndex Hand, const FTransform& Target, float Alpha)
    {
        const FTransform Shoulder = Pose[UpperArm];
        const FTransform Elbow = Pose[Forearm] * Shoulder;
        const FTransform Wrist = Pose[Hand] * Elbow;
        FTransform Goal;
        Goal.Blend(Wrist, Target, Alpha);

        const FVector Upper = Elbow.GetLocation() - Shoulder.GetLocation();
        const FVector Lower = Wrist.GetLocation() - Elbow.GetLocation();
        const FVector Reach = Goal.GetLocation() - Shoulder.GetLocation();
        const double UpperLength = Upper.Size();
        const double LowerLength = Lower.Size();
        const double Distance = Reach.Size();
        if (FMath::Min3(UpperLength, LowerLength, Distance) < UE_KINDA_SMALL_NUMBER) return;

        const FVector Axis = Reach / Distance;
        const FVector OldAxis = (Upper + Lower).GetSafeNormal();
        if (OldAxis.IsNearlyZero()) return;
        FVector Bend = FVector::VectorPlaneProject(Upper, OldAxis);
        if (!Bend.Normalize()) return;
        Bend = FQuat::FindBetweenNormals(OldAxis, Axis).RotateVector(Bend);

        // Clamp an unreachable socket to the arm's reach without scaling the bones.
        const double D = FMath::Clamp(Distance, FMath::Abs(UpperLength - LowerLength) + UE_SMALL_NUMBER,
            UpperLength + LowerLength);
        const double Along = (Upper.SizeSquared() - Lower.SizeSquared() + D * D) / (2.0 * D);
        const double Height = FMath::Sqrt(FMath::Max(0.0, Upper.SizeSquared() - Along * Along));
        const FVector NewUpper = Axis * Along + Bend * Height;
        const FVector NewLower = Axis * D - NewUpper;
        const FQuat UpperRotation = FQuat::FindBetweenVectors(Upper, NewUpper) * Shoulder.GetRotation();
        const FQuat LowerRotation = FQuat::FindBetweenVectors(Lower, NewLower) * Elbow.GetRotation();
        Pose[UpperArm].SetRotation(UpperRotation.GetNormalized());
        Pose[Forearm].SetRotation((UpperRotation.Inverse() * LowerRotation).GetNormalized());
        Pose[Hand].SetRotation((LowerRotation.Inverse() * Goal.GetRotation()).GetNormalized());
    }

    // All UObject queries happen on the game thread. The equipped definition keeps the clips alive.
    struct FOSWeaponCarryProxy final : FAnimInstanceProxy
    {
        explicit FOSWeaponCarryProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

        TArray<FOSCarrySample, TInlineAllocator<4>> Samples;
        TArray<FCompactPoseBoneIndex> Arms;
        FCompactPoseBoneIndex RightHand;
        FCompactPoseBoneIndex LeftHand;
        FCompactPoseBoneIndex LeftForearm;
        FCompactPoseBoneIndex LeftUpperArm;
        FTransform GripInRightHand = FTransform::Identity;
        float GripAlpha = 0.f;
        uint16 MaskSerial = 0;
        float Transition = 0.f;
        float Landing = 0.f;
        int32 LastSlot = INDEX_NONE;
        float Draw = 0.f;
        bool bInAir = false;
        UAnimSequence* DrawClip = nullptr;

        EOSWeaponPose SelectPose(UAnimInstance* Instance, const ACharacter* Owner,
            const UOSEquipmentComponent& Equipment, float Delta)
        {
            const FVector Velocity = Owner->GetVelocity();
            const double Speed = Velocity.Size2D();
            const bool bFalling = Owner->GetCharacterMovement()->IsFalling();
            Landing = bInAir && !bFalling ? 0.22f : FMath::Max(0.f, Landing - Delta);
            bInAir = bFalling;

            if (const UAnimMontage* Montage = Instance->GetCurrentActiveMontage())
            {
                if (const auto* Action = Equipment.ActionPoses.Find(Montage->GetFirstAnimReference()))
                {
                    return *Action;
                }
            }
            if (bFalling)
            {
                return Velocity.Z > 100.0 ? EOSWeaponPose::Jump : EOSWeaponPose::Fall;
            }
            if (Owner->bIsCrouched)
            {
                return Speed > 5.0 ? EOSWeaponPose::CrouchWalk : EOSWeaponPose::Crouch;
            }
            if (Landing > 0.f) return EOSWeaponPose::Land;
            if (Speed > 210.0) return EOSWeaponPose::Run;
            return Speed > 5.0 ? EOSWeaponPose::Walk : EOSWeaponPose::Idle;
        }

        virtual void PreUpdate(UAnimInstance* Instance, float Delta) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, Delta);
            const auto* Owner = Cast<AOSSoldierCharacter>(Instance->GetOwningActor());
            const auto* Equipment = Owner ? Owner->Equipment.Get() : nullptr;
            const auto* Weapon = Equipment ? Equipment->GetCurrentWeapon() : nullptr;
            const auto* Data = Weapon ? Weapon->WeaponData.Get() : nullptr;
            Draw = Data ? Equipment->DrawProgress : 0.f;
            if (!Data || Draw <= 0.f || LastSlot != Equipment->ActiveSlot)
            {
                Samples.Reset();
                DrawClip = nullptr;
                GripAlpha = 0.f;
                bInAir = false;
                Landing = 0.f;
                LastSlot = Data ? Equipment->ActiveSlot : INDEX_NONE;
            }
            if (!Data || Draw <= 0.f) return;

            // The draw clip brings the support hand to the fore-end at 70%.
            // The same ramp releases it when the player reverses or stows.
            GripAlpha = FMath::SmoothStep(0.50f, 0.70f, Draw);
            if (GripAlpha > 0.f && !Weapon->GetLeftHandGripInRightHandSpace(GripInRightHand))
            {
                GripAlpha = 0.f;
            }
            DrawClip = Data->CarryClips.FindRef(EOSWeaponPose::Draw);
            const EOSWeaponPose Pose = SelectPose(Instance, Owner, *Equipment, Delta);
            UAnimSequence* Target = Data->CarryClips.FindRef(Pose);
            if (!Target) Target = Data->CarryClips.FindRef(EOSWeaponPose::Idle);
            if (!Target)
            {
                Samples.Reset();
                return;
            }

            if (Samples.IsEmpty() || Samples.Last().Clip != Target)
            {
                Transition = Samples.IsEmpty() ? 1.f : 0.f;
                FOSCarrySample Next{Target};
                for (int32 Index = Samples.Num() - 1; Index >= 0; --Index)
                {
                    auto& Sample = Samples[Index];
                    Sample.StartWeight = Sample.Weight;
                    if (Sample.Clip == Target)
                    {
                        Next = Sample;
                        Samples.RemoveAt(Index);
                    }
                }
                Samples.Add(Next);
            }
            Transition = FMath::Min(1.f, Transition + Delta / 0.14f);
            const float Alpha = FMath::SmoothStep(0.f, 1.f, Transition);
            for (int32 Index = Samples.Num() - 1; Index >= 0; --Index)
            {
                auto& Sample = Samples[Index];
                const bool bTarget = Index == Samples.Num() - 1;
                Sample.Weight = FMath::Lerp(Sample.StartWeight, bTarget ? 1.f : 0.f, Alpha);
                if (!bTarget && Sample.Weight <= ZERO_ANIMWEIGHT_THRESH)
                {
                    Samples.RemoveAt(Index);
                    continue;
                }
                const float Duration = FMath::Max(UE_SMALL_NUMBER, Sample.Clip->GetPlayLength());
                Sample.Time = FMath::Fmod(Sample.Time + Delta, Duration);
            }
        }

        void CacheArms(const FCompactPose& Pose)
        {
            const FBoneContainer& Bones = Pose.GetBoneContainer();
            if (MaskSerial == Bones.GetSerialNumber() && !Arms.IsEmpty()) return;
            MaskSerial = Bones.GetSerialNumber();
            Arms.Reset();
            static const FName Left(TEXT("clavicle_l"));
            static const FName Right(TEXT("clavicle_r"));
            static const FName WristR(TEXT("hand_r"));
            static const FName WristL(TEXT("hand_l"));
            static const FName ForearmL(TEXT("lowerarm_l"));
            static const FName UpperArmL(TEXT("upperarm_l"));
            RightHand = LeftHand = LeftForearm = LeftUpperArm = FCompactPoseBoneIndex();
            TBitArray<> Selected(false, Pose.GetNumBones());
            for (FCompactPoseBoneIndex Bone : Pose.ForEachBoneIndex())
            {
                const int32 Parent = Pose.GetParentBoneIndex(Bone).GetInt();
                const FName Name = Bones.GetReferenceSkeleton().GetBoneName(Bones.GetBoneIndicesArray()[Bone.GetInt()]);
                if (Name == WristR) RightHand = Bone;
                else if (Name == WristL) LeftHand = Bone;
                else if (Name == ForearmL) LeftForearm = Bone;
                else if (Name == UpperArmL) LeftUpperArm = Bone;
                if (Name == Left || Name == Right || (Parent != INDEX_NONE && Selected[Parent]))
                {
                    Selected[Bone.GetInt()] = true;
                    Arms.Add(Bone);
                }
            }
        }

        void ApplySupportGrip(FCompactPose& Pose) const
        {
            if (GripAlpha <= 0.f || !RightHand.IsValid() || !LeftHand.IsValid()
                || !LeftForearm.IsValid() || !LeftUpperArm.IsValid()
                || Pose.GetParentBoneIndex(LeftHand) != LeftForearm
                || Pose.GetParentBoneIndex(LeftForearm) != LeftUpperArm) return;

            const auto Parent = Pose.GetParentBoneIndex(LeftUpperArm);
            if (!Parent.IsValid()) return;
            const FTransform Grip = GripInRightHand * BoneToComponent(Pose, RightHand);
            const FTransform Target = Grip.GetRelativeTransform(BoneToComponent(Pose, Parent));
            SolveSupportArm(Pose, LeftUpperArm, LeftForearm, LeftHand, Target, GripAlpha);
        }

        virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override
        {
            if (InRootNode != GetRootNode() || !InRootNode || Draw <= 0.f || Samples.IsEmpty()) return false;

            // Preserve the entire post-process graph, including its DefaultSlot montages.
            EvaluateAnimationNode_WithRoot(Output, InRootNode);
            CacheArms(Output.Pose);
            const float ArmWeight = FMath::SmoothStep(0.f, 0.40f, Draw);
            const float CarryWeight = DrawClip ? FMath::SmoothStep(0.62f, 1.f, Draw) : 1.f;
            float Total = 1.f - ArmWeight;
            auto Layer = [&](UAnimSequence* Clip, float Time, float Weight, bool bLoop)
            {
                if (!Clip || Weight <= ZERO_ANIMWEIGHT_THRESH) return;
                FPoseContext Incoming(Output);
                FAnimationPoseData Data(Incoming);
                Clip->GetAnimationPose(Data, FAnimExtractContext(Time, true, {}, bLoop));
                Total += Weight;
                for (FCompactPoseBoneIndex Bone : Arms)
                {
                    Output.Pose[Bone].BlendWith(Incoming.Pose[Bone], Weight / Total);
                }
            };
            if (DrawClip)
            {
                Layer(DrawClip, Draw * DrawClip->GetPlayLength(), ArmWeight * (1.f - CarryWeight), false);
            }
            for (const auto& Sample : Samples)
            {
                Layer(Sample.Clip, Sample.Time, Sample.Weight * ArmWeight * CarryWeight, true);
            }
            ApplySupportGrip(Output.Pose);
            return true;
        }
    };
}

FAnimInstanceProxy* UOSRifleAnimInstance::CreateAnimInstanceProxy()
{
    return new FOSWeaponCarryProxy(this);
}

void UOSRifleAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete Proxy;
}
