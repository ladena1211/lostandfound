#include "AirportDoor.h"
#include "AirportDoorInternal.h"
#include "AirportGameConfig.h"
#include "AirportGhostDirectorSubsystem.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "MainSystem/AirportPsychologySubsystem.h"
#include "MainSystem/LostAndFoundGhostHazard.h"

using namespace AirportConfig;

namespace HazmatFirstPerson
{
    const FName LegsTag(TEXT("HazmatFPLegs"));
    const FVector LegsOffset(-28.f, 0.f, 0.f);
    const FVector ArmsBaseLocation(-12.f, 0.f, -174.f);
    const FVector ArmsFlashlightOffset(18.f, 0.f, 3.f);
    const FVector FlashlightInHand(8.82f, -2.99f, 7.95f);
}

void UAirportDoorInput::SetupHazmatCharacterMeshes(ACharacter& Character, UCameraComponent& Camera)
{
    auto CacheAnim = [this](FName Key, const TCHAR* AssetPath)
    {
        if (CachedHazmatAnims.Contains(Key)) return;
        if (UAnimSequence* Anim = LoadObject<UAnimSequence>(nullptr, AssetPath))
        {
            CachedHazmatAnims.Add(Key, Anim);
        }
    };

    CacheAnim(TEXT("FB_Idle"), TEXT("/Game/PlayerHazmat/Animations/FullBody/AN_Player_Idle.AN_Player_Idle"));
    CacheAnim(TEXT("FB_Walk"), TEXT("/Game/PlayerHazmat/Animations/FullBody/AN_Player_Walk.AN_Player_Walk"));
    CacheAnim(TEXT("FB_Run"), TEXT("/Game/PlayerHazmat/Animations/FullBody/AN_Player_Run.AN_Player_Run"));
    CacheAnim(TEXT("FB_CrouchIdle"), TEXT("/Game/PlayerHazmat/Animations/FullBody/AN_Player_Crouch_Idle.AN_Player_Crouch_Idle"));
    CacheAnim(TEXT("FB_CrouchWalk"), TEXT("/Game/PlayerHazmat/Animations/FullBody/AN_Player_Crouch_Walk.AN_Player_Crouch_Walk"));
    CacheAnim(TEXT("FB_Jump"), TEXT("/Game/PlayerHazmat/Animations/FullBody/AN_Player_Jump.AN_Player_Jump"));

    CacheAnim(TEXT("FP_Idle"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Idle.AN_Player_FP_Idle"));
    CacheAnim(TEXT("FP_Walk"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Walk.AN_Player_FP_Walk"));
    CacheAnim(TEXT("FP_Run"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Run.AN_Player_FP_Run"));
    CacheAnim(TEXT("FP_Crouch"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Crouch.AN_Player_FP_Crouch"));
    CacheAnim(TEXT("FP_TwoHands"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Hold_TwoHands.AN_Player_FP_Hold_TwoHands"));
    CacheAnim(TEXT("FP_Flashlight_Hold"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Hazmat_Flashlight_Hold.AN_Player_FP_Hazmat_Flashlight_Hold"));
    CacheAnim(TEXT("FP_Flashlight_Walk"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Hazmat_Flashlight_Walk.AN_Player_FP_Hazmat_Flashlight_Walk"));
    CacheAnim(TEXT("FP_Flashlight_Run"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Hazmat_Flashlight_Run.AN_Player_FP_Hazmat_Flashlight_Run"));
    CacheAnim(TEXT("FP_Flashlight_Crouch"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Hazmat_Flashlight_Crouch.AN_Player_FP_Hazmat_Flashlight_Crouch"));
    CacheAnim(TEXT("FP_Flashlight_Equip"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Hazmat_Flashlight_Equip.AN_Player_FP_Hazmat_Flashlight_Equip"));
    CacheAnim(TEXT("FP_Flashlight_Unequip"), TEXT("/Game/PlayerHazmat/Animations/FirstPerson/AN_Player_FP_Hazmat_Flashlight_Unequip.AN_Player_FP_Hazmat_Flashlight_Unequip"));

    USkeletalMesh* FPLegsMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/PlayerHazmat/Mesh/SK_Player_FP_Legs.SK_Player_FP_Legs"));
    {
        TInlineComponentArray<USkeletalMeshComponent*> ExistingSkelMeshes;
        Character.GetComponents(ExistingSkelMeshes);
        for (USkeletalMeshComponent* Comp : ExistingSkelMeshes)
        {
            if (!Comp || Comp == Character.GetMesh() || Comp->ComponentHasTag(HazmatFirstPerson::LegsTag)) continue;
            if (!FPLegsMesh && Comp->GetName().Contains(TEXT("LocalRecoveryBody")))
            {
                Comp->SetHiddenInGame(false);
                Comp->SetVisibility(true);
                Comp->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
            }
            else
            {
                Comp->SetHiddenInGame(true);
                Comp->SetVisibility(false);
            }
        }
    }

    const UAirportGameConfig* Config = UAirportGameConfig::Get();
    if (USkeletalMesh* FullBodyMesh = Config ? Config->HazmatFullBodyMesh.LoadSynchronous() : nullptr)
    {
        if (USkeletalMeshComponent* BodyComp = Character.GetMesh())
        {
            const float HalfHeight = Character.GetCapsuleComponent() ? Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
            BodyComp->SetSkeletalMesh(FullBodyMesh);
            BodyComp->SetRelativeLocation(FVector(-12.f, 0.f, -HalfHeight));
            BodyComp->SetRelativeRotation(FRotator::ZeroRotator);
            BodyComp->SetOwnerNoSee(true);
            BodyComp->bCastHiddenShadow = true;
            BodyComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
            if (TObjectPtr<UAnimSequence>* IdleAnim = CachedHazmatAnims.Find(TEXT("FB_Idle")); IdleAnim && *IdleAnim)
            {
                BodyComp->PlayAnimation(*IdleAnim, true);
                LastFullBodyAnim = *IdleAnim;
            }

            if (FPLegsMesh && !Character.FindComponentByTag<USkeletalMeshComponent>(HazmatFirstPerson::LegsTag))
            {
                BodyComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
                USkeletalMeshComponent* LegsComp = NewObject<USkeletalMeshComponent>(&Character);
                LegsComp->ComponentTags.Add(HazmatFirstPerson::LegsTag);
                LegsComp->SetupAttachment(BodyComp);
                LegsComp->SetSkeletalMesh(FPLegsMesh);
                LegsComp->SetRelativeLocation(HazmatFirstPerson::LegsOffset);
                LegsComp->SetOnlyOwnerSee(true);
                LegsComp->SetCastShadow(false);
                LegsComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                LegsComp->SetGenerateOverlapEvents(false);
                LegsComp->RegisterComponent();
                LegsComp->SetLeaderPoseComponent(BodyComp);
            }
        }
    }

    Camera.bEnableFirstPersonScale = true;
    Camera.FirstPersonScale = 0.60f;
    if (USkeletalMesh* FPArmsMesh = Config ? Config->HazmatFirstPersonArmsMesh.LoadSynchronous() : nullptr)
    {
        USkeletalMeshComponent* ArmsComp = NewObject<USkeletalMeshComponent>(&Character, TEXT("HazmatFPArms"));
        ArmsComp->SetupAttachment(&Camera);
        ArmsComp->SetSkeletalMesh(FPArmsMesh);
        ArmsComp->SetRelativeLocation(HazmatFirstPerson::ArmsBaseLocation);
        ArmsComp->SetRelativeRotation(FRotator::ZeroRotator);
        ArmsComp->SetOnlyOwnerSee(true);
        ArmsComp->SetCastShadow(false);
        ArmsComp->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
        ArmsComp->SetLightingChannels(true, true, false);
        ArmsComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ArmsComp->SetBoundsScale(10.f);
        ArmsComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        ArmsComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        ArmsComp->RegisterComponent();
        if (TObjectPtr<UAnimSequence>* FPIdle = CachedHazmatAnims.Find(TEXT("FP_Idle")); FPIdle && *FPIdle)
        {
            ArmsComp->PlayAnimation(*FPIdle, true);
        }
        HazmatFPArms = ArmsComp;

        if (UStaticMeshComponent* View = FlashlightView.Get())
        {
            if (UStaticMesh* SovietFlashlight = Config ? Config->SovietFlashlightMesh.LoadSynchronous() : nullptr)
            {
                View->SetStaticMesh(SovietFlashlight);
                View->AttachToComponent(ArmsComp, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_r"));
                View->SetRelativeLocationAndRotation(HazmatFirstPerson::FlashlightInHand, FRotator::ZeroRotator);
                View->SetRelativeScale3D(FVector::OneVector);
                if (USpotLightComponent* Lamp = Flashlight.Get())
                {
                    Lamp->AttachToComponent(&Camera, FAttachmentTransformRules::KeepRelativeTransform);
                    Lamp->SetRelativeLocationAndRotation(FlashlightCameraEmitter, FRotator::ZeroRotator);
                }
            }
        }
    }
}

void UAirportDoorInput::UpdateHazmatAnimations(ACharacter& Character, float GroundSpeed, bool bRunning)
{
    const UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();
    const bool bWearingHazmat = Psych && Psych->IsWearingHazmatSuit();
    if (!bWearingHazmat)
    {
        return;
    }
    if (!HazmatFPArms.IsValid())
    {
        if (UCameraComponent* Camera = PlayerCamera.Get())
        {
            SetupHazmatCharacterMeshes(Character, *Camera);
            UpdateFlashlightVisibility();
        }
    }
    const bool bMoving = GroundSpeed > 18.f;
    const bool bFalling = Character.GetCharacterMovement() && Character.GetCharacterMovement()->IsFalling();

    FName FBKey = TEXT("FB_Idle");
    if (bFalling) FBKey = TEXT("FB_Jump");
    else if (GetAirportSessionState().bCrouchToggled) FBKey = bMoving ? TEXT("FB_CrouchWalk") : TEXT("FB_CrouchIdle");
    else if (bRunning) FBKey = TEXT("FB_Run");
    else if (bMoving) FBKey = TEXT("FB_Walk");

    if (USkeletalMeshComponent* BodyComp = Character.GetMesh())
    {
        if (TObjectPtr<UAnimSequence>* Desired = CachedHazmatAnims.Find(FBKey); Desired && *Desired && LastFullBodyAnim.Get() != Desired->Get())
        {
            BodyComp->PlayAnimation(*Desired, !bFalling);
            LastFullBodyAnim = *Desired;
        }
    }

    if (USkeletalMeshComponent* ArmsComp = HazmatFPArms.Get())
    {
        if (!ArmsComp->IsVisible())
        {
            ArmsComp->SetRelativeLocation(HazmatFirstPerson::ArmsBaseLocation);
            LastFPArmsAnim.Reset();
            return;
        }
        ArmsComp->SetRelativeLocation(FMath::VInterpTo(ArmsComp->GetRelativeLocation(),
            HazmatFirstPerson::ArmsBaseLocation + HazmatFirstPerson::ArmsFlashlightOffset, GetWorld()->GetDeltaSeconds(), 9.f));

        FName FPKey = TEXT("FP_Flashlight_Hold");
        if (GetAirportSessionState().bCrouchToggled && !bMoving) FPKey = TEXT("FP_Flashlight_Crouch");
        else if (bRunning) FPKey = TEXT("FP_Flashlight_Run");
        else if (bMoving) FPKey = TEXT("FP_Flashlight_Walk");

        const TObjectPtr<UAnimSequence>* EquipAnim = CachedHazmatAnims.Find(TEXT("FP_Flashlight_Equip"));
        const bool bEquipping = EquipAnim && *EquipAnim && LastFPArmsAnim.Get() == EquipAnim->Get() && ArmsComp->IsPlaying();
        const bool bRaise = !LastFPArmsAnim.IsValid() || bEquipping;
        if (bRaise) FPKey = TEXT("FP_Flashlight_Equip");

        if (TObjectPtr<UAnimSequence>* Desired = CachedHazmatAnims.Find(FPKey); Desired && *Desired && LastFPArmsAnim.Get() != Desired->Get())
        {
            ArmsComp->PlayAnimation(*Desired, !bRaise);
            LastFPArmsAnim = *Desired;
        }
    }
}

void UAirportDoorInput::SpawnClothGhostNearPlayer(float DurationSeconds)
{
    UWorld* World = GetWorld();
    APawn* Pawn = Controller.IsValid() ? static_cast<APawn*>(Controller->GetPawn()) : LastPawn.Get();
    if (!World || !IsValid(Pawn)) return;

    if (UAirportGhostDirectorSubsystem* Director = World->GetSubsystem<UAirportGhostDirectorSubsystem>())
    {
        Director->SpawnGhostNearPawn(Pawn, DurationSeconds);
    }
}

void UAirportDoorInput::ClearActiveClothGhosts()
{
    if (UWorld* World = GetWorld())
    {
        if (UAirportGhostDirectorSubsystem* Director = World->GetSubsystem<UAirportGhostDirectorSubsystem>())
        {
            Director->ClearAllGhosts();
            if (UAirportPsychologySubsystem* Psych = World->GetSubsystem<UAirportPsychologySubsystem>())
                Psych->Announce(TEXT("[디버그] 천 귀신을 모두 없앴습니다."), 2.4f, FLinearColor(.55f, .90f, .65f));
        }
    }
}

