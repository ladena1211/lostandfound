#include "AirportDoor.h"
#include "AirportDoorInternal.h"
#include "AirportGameConfig.h"
#include "AirportRunFlow.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Styling/SlateBrush.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"

using namespace AirportConfig;

namespace
{
const TCHAR* const HideDesks[] = {
    TEXT("B001_SM_00050_"), // Lost and found workbench
    TEXT("B012_SM_01592_"), // Departure hall information desk
    TEXT("B024_SM_02994_"), // Electrical room workbench
    TEXT("B026_SM_03173_"), // Office desk
    TEXT("B037_SM_04556_"), // Staff break room table
};

class SLockerDoorPanel : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SLockerDoorPanel) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&, UTexture2D* Steel, bool bLeft)
    {
        const FLinearColor SteelTint = bLeft ? FLinearColor(.11f, .14f, .16f) : FLinearColor(.063f, .083f, .097f);
        Surface.DrawAs = ESlateBrushDrawType::Image;
        Surface.SetResourceObject(Steel);
        Surface.SetUVRegion(bLeft ? FBox2f(FVector2f(.08f, .03f), FVector2f(.60f, .95f)) :
            FBox2f(FVector2f(.49f, .06f), FVector2f(.95f, .98f)));

        const EHorizontalAlignment InnerEdge = bLeft ? HAlign_Right : HAlign_Left;
        ChildSlot
        [
            SNew(SOverlay)
            + SOverlay::Slot()[SNew(SColorBlock).Color(FLinearColor(.007f, .009f, .01f))]
            + SOverlay::Slot()[SNew(SImage).Image(&Surface).ColorAndOpacity(SteelTint)
                .Visibility(Steel ? EVisibility::HitTestInvisible : EVisibility::Collapsed)]
            + SOverlay::Slot().HAlign(InnerEdge)
            [
                SNew(SBox).WidthOverride(19.f)
                [SNew(SImage).Image(&Surface).ColorAndOpacity(FLinearColor(.034f, .048f, .055f))]
            ]
            + SOverlay::Slot().HAlign(InnerEdge)
            [
                SNew(SBox).WidthOverride(2.f)
                [SNew(SColorBlock).Color(FLinearColor(.041f, .052f, .056f))]
            ]
        ];
    }

private:
    FSlateBrush Surface;
};

template <size_t N>
bool MatchesFurniture(const FString& Name, const TCHAR* const (&Prefixes)[N])
{
    for (const TCHAR* Prefix : Prefixes)
        if (Name.StartsWith(Prefix)) return true;
    return false;
}
}

void UAirportDoorInput::CacheHideFurniture()
{
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
        if (!Mesh || !Mesh->GetStaticMesh()) continue;
        const FString Name = Mesh->GetStaticMesh()->GetName();
        if (It->ActorHasTag(HideLockerTag) || MatchesFurniture(Name, HideDesks))
            HideFurniture.Add(Mesh);
    }
    bFurnitureCached = true;
}

TOptional<UAirportDoorInput::FHidePosition> UAirportDoorInput::FindHidePosition(ACharacter& Character, const FVector& Eye, const FVector& Aim)
{
    auto* Movement = Character.GetCharacterMovement();
    auto* Camera = Character.FindComponentByClass<UCameraComponent>();
    if (!Camera || !Movement || !Controller.IsValid() || !Movement->IsMovingOnGround() || Controller->IsMoveInputIgnored()) return {};
    if (!bFurnitureCached) CacheHideFurniture();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(HideFurniture), true, &Character);
    FHitResult Obstruction;
    const FVector End = Eye + Aim * 195.f;
    GetWorld()->LineTraceSingleByChannel(Obstruction, Eye, End, ECC_Visibility, Query);
    for (const auto& Candidate : HideFurniture)
    {
        auto* Mesh = Candidate.Get();
        if (!Mesh) continue;
        const FBox Box = Mesh->Bounds.GetBox();
        FVector Contact, Normal;
        float Time;
        if (!FMath::LineExtentBoxIntersection(Box, Eye, End, FVector(2), Contact, Normal, Time)) continue;
        if (Obstruction.bBlockingHit && Obstruction.GetComponent() != Mesh &&
            Obstruction.Distance + 4 < FVector::Dist(Eye, Contact)) continue;
        const bool bLocker = Mesh->GetOwner()->ActorHasTag(HideLockerTag);
        const FVector Origin = Character.GetActorLocation();
        const float Floor = Origin.Z - Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        FVector Outward = (Origin - Box.GetCenter()).GetSafeNormal2D();
        FVector Viewpoint = Box.GetCenter();
        if (bLocker)
        {
            if (FMath::Abs(Normal.Z) > .5 || Box.GetSize().Z < 95) continue;
            TArray<AActor*> Attached;
            Mesh->GetOwner()->GetAttachedActors(Attached);
            if (AActor** DoorActor = Attached.FindByPredicate([](const AActor* Actor)
                { return Actor && Actor->ActorHasTag(LockerDoorsTag); }))
            {
                AAirportDoor* Doors = Cast<AAirportDoor>(*DoorActor);
                if (!Doors || Doors->Leaves.Num() != 2) continue;
                const FVector Front = -Mesh->GetRightVector().GetSafeNormal2D();
                const FVector Opening = (Doors->Leaves[0].BoxCenter + Doors->Leaves[1].BoxCenter) * .5;
                if (FVector::DotProduct(Origin - Opening, Front) < 36 ||
                    Doors->AimDistance(Eye, Aim, 195.f) >= 195.f) continue;

                FVector Inside = Opening - Front * UAirportGameConfig::Get()->LockerPeekEyeDepth;
                Inside.Z = Floor + 127;
                FCollisionQueryParams PathQuery(SCENE_QUERY_STAT(LockerEntry), true, &Character);
                PathQuery.AddIgnoredActor(Mesh->GetOwner());
                PathQuery.AddIgnoredActor(Doors);
                const FVector Foot(Origin.X, Origin.Y, Floor + 45);
                const FVector Threshold(Inside.X, Inside.Y, Foot.Z);
                if (!GetWorld()->SweepTestByChannel(Foot, Threshold, FQuat::Identity, ECC_Pawn,
                    FCollisionShape::MakeSphere(27), PathQuery))
                {
                    return FHidePosition{Inside, Front, true, Doors};
                }
                continue;
            }
            Outward = Normal.GetSafeNormal2D();
            Viewpoint = Contact + Outward * 15;
            Viewpoint.Z = FMath::Clamp(Floor + 120., Box.Min.Z + 15, Box.Max.Z - 12);
        }
        else
        {
            Viewpoint.Z = Floor + 40;
            if (Box.Max.Z < Viewpoint.Z + 12 || Box.Max.Z > Floor + 150) continue;
            FVector LowStart(Origin.X, Origin.Y, Viewpoint.Z);
            FHitResult Block;
            if (GetWorld()->SweepSingleByChannel(Block, LowStart, Viewpoint, FQuat::Identity,
                ECC_Visibility, FCollisionShape::MakeSphere(13.f), Query)) continue;
        }
        return FHidePosition{Viewpoint, Outward, bLocker};
    }
    return {};
}

void UAirportDoorInput::EnterHiding(ACharacter& Character, const FHidePosition& Position)
{
    const FVector& Viewpoint = Position.Viewpoint;
    const FVector& Outward = Position.Outward;
    const bool bLocker = Position.bLocker;
    const FVector Origin = Character.GetActorLocation();
    auto* Movement = Character.GetCharacterMovement();
    auto* Camera = Character.FindComponentByClass<UCameraComponent>();
    if (!Movement || !Camera || !Controller.IsValid()) return;
    HideReturn = Origin;
    PreviousFacing = Controller->GetControlRotation();
    PreviousPawnRotation = Character.GetActorQuat();
    CameraSmoothZOffset = 0.f;
    bHasLastPawnZ = false;
    Camera->SetRelativeLocation(BaseCameraRelativeLocation);
    PreviousCameraOffset = BaseCameraRelativeLocation;
    Movement->StopMovementImmediately();
    Movement->DisableMovement();
    Character.SetActorEnableCollision(false);
    FVector Body = Viewpoint;
    Body.Z = Origin.Z;
    if (bLocker) Body -= Outward * 25;
    Character.SetActorLocation(Body, false, nullptr, ETeleportType::TeleportPhysics);
    const FVector TowardApproach = (Origin - Viewpoint).GetSafeNormal2D();
    const FVector ViewDirection = bLocker && FVector::DotProduct(TowardApproach, Outward) > .18f
        ? TowardApproach : Outward;
    const FRotator HideFacing = ViewDirection.Rotation();
    if (bLocker)
    {
        Character.SetActorRotation(HideFacing, ETeleportType::TeleportPhysics);
    }
    Controller->SetControlRotation(HideFacing);
    Camera->SetWorldLocation(Viewpoint);
    Character.Tags.AddUnique(bLocker ? FName(TEXT("HiddenInLocker")) : FName(TEXT("HiddenUnderDesk")));
    bHiding = true;
    UpdateFlashlightVisibility();
    CancelEntrance();
    if (bLocker && GEngine->GameViewport)
    {
        AddLockerViewFill(Character, *Camera);

        if (!LockerDoorTexture)
        {
            LockerDoorTexture = LoadObject<UTexture2D>(nullptr,
                TEXT("/Game/Airport/Current/TerminalEntry/T_TerminalSteel_BaseColor.T_TerminalSteel_BaseColor"));
        }
        TSharedRef<SHorizontalBox> Doorway = SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(.35f)[SNew(SLockerDoorPanel, LockerDoorTexture.Get(), true)]
            + SHorizontalBox::Slot().FillWidth(.28f)[SNew(SSpacer)]
            + SHorizontalBox::Slot().FillWidth(.37f)[SNew(SLockerDoorPanel, LockerDoorTexture.Get(), false)];
        Doorway->SetVisibility(EVisibility::HitTestInvisible);
        LockerMask = Doorway;
        GEngine->GameViewport->AddViewportWidgetContent(Doorway, 5);
    }
}

void UAirportDoorInput::AddLockerViewFill(ACharacter& Character, UCameraComponent& Camera)
{
    const bool bPhysicalDoors = ActiveLockerDoors.IsValid();
    USpotLightComponent* Fill = NewObject<USpotLightComponent>(&Character);
    Fill->SetMobility(EComponentMobility::Movable);
    if (bPhysicalDoors)
    {
        Fill->SetWorldLocationAndRotation(LockerInterior + LockerOutward * 48, LockerOutward.Rotation());
    }
    else
    {
        Fill->SetupAttachment(&Camera);
    }
    Fill->SetIntensityUnits(ELightUnits::Candelas);
    Fill->SetIntensity(bPhysicalDoors ? 10.f : 12.f);
    Fill->SetLightColor(FLinearColor(.76f, .83f, 1.f));
    Fill->SetInnerConeAngle(bPhysicalDoors ? 48.f : 30.f);
    Fill->SetOuterConeAngle(bPhysicalDoors ? 78.f : 55.f);
    Fill->SetAttenuationRadius(520.f);
    Fill->SetIndirectLightingIntensity(0.f);
    Fill->SetSpecularScale(0.f);
    Fill->RegisterComponent();
    LockerViewFill = Fill;
}

void UAirportDoorInput::BeginLockerEntry(ACharacter& Character, const FHidePosition& Position)
{
    UCameraComponent* Camera = PlayerCamera.Get();
    if (!Camera || !Controller.IsValid()) return;
    HideReturn = Character.GetActorLocation();
    PreviousPawnRotation = Character.GetActorQuat();
    PreviousFacing = Controller->GetControlRotation();
    PreviousCameraOffset = BaseCameraRelativeLocation;
    LockerExteriorEye = Camera->GetComponentLocation();
    LockerInterior = Position.Viewpoint;
    LockerOutward = Position.Outward;
    Character.GetCharacterMovement()->StopMovementImmediately();
    Character.GetCharacterMovement()->DisableMovement();
    Controller->SetIgnoreLookInput(true);
    ActiveLockerDoors = Position.Doors;
    LockerTransition = ELockerTransition::OpenForEntry;
    bHiding = true;
    UpdateFlashlightVisibility();
    CancelEntrance();
    Position.Doors->SetOpening(true);
}

void UAirportDoorInput::BeginLockerExit()
{
    ACharacter* Character = Cast<ACharacter>(LastPawn.Get());
    if (!Character || !Controller.IsValid()) return;
    const TOptional<FVector> Exit = FindHideExit(*Character);
    if (!Exit) return;
    LockerExit = *Exit;
    LockerTransition = ELockerTransition::OpenForExit;
    Controller->SetIgnoreLookInput(true);
    ActiveLockerDoors->SetOpening(true);
}

void UAirportDoorInput::TickLockerTransition(float DeltaSeconds)
{
    AAirportDoor* Doors = ActiveLockerDoors.Get();
    ACharacter* Character = Cast<ACharacter>(LastPawn.Get());
    UCameraComponent* Camera = PlayerCamera.Get();
    if (!Doors || !Character || !Camera || !Controller.IsValid())
    {
        LeaveHiding(true);
        return;
    }
    if (LockerTransition == ELockerTransition::OpenForEntry || LockerTransition == ELockerTransition::OpenForExit)
    {
        if (!Doors->IsFullyOpen()) return;
        if (LockerTransition == ELockerTransition::OpenForEntry)
        {
            Character->SetActorEnableCollision(false);
            LockerTransition = ELockerTransition::Enter;
        }
        else
        {
            const TOptional<FVector> Exit = FindHideExit(*Character);
            if (!Exit)
            {
                Doors->SetOpening(false, UAirportGameConfig::Get()->LockerPeekProgress);
                LockerTransition = ELockerTransition::None;
                Controller->SetIgnoreLookInput(false);
                return;
            }
            LockerExit = *Exit;
            LockerTransition = ELockerTransition::Exit;
            PreviousFacing = Controller->GetControlRotation();
        }
        LockerTravelTime = 0.f;
    }

    const bool bEntering = LockerTransition == ELockerTransition::Enter;
    LockerTravelTime += DeltaSeconds;
    const float Time = FMath::Clamp(LockerTravelTime / .55f, 0.f, 1.f);
    const float Alpha = FMath::SmoothStep(0.f, 1.f, Time);
    const FVector ExteriorBody = bEntering ? HideReturn : LockerExit;
    const FRotator Outward = LockerOutward.Rotation();
    const FVector EyeOffset = LockerExteriorEye - HideReturn;
    const FVector ExteriorEye = ExteriorBody + (bEntering ? EyeOffset :
        FRotator(0, Outward.Yaw - PreviousPawnRotation.Rotator().Yaw, 0).RotateVector(EyeOffset));
    const FVector InteriorBody(LockerInterior.X, LockerInterior.Y, HideReturn.Z);
    const float Inside = bEntering ? Alpha : 1.f - Alpha;
    const float Turn = FMath::SmoothStep(0.f, 1.f, bEntering ? FMath::Clamp((Time - .30f) / .70f, 0.f, 1.f) : Time);
    const FRotator Facing = FQuat::Slerp(PreviousFacing.Quaternion(), Outward.Quaternion(), Turn).Rotator();
    Character->SetActorLocationAndRotation(FMath::Lerp(ExteriorBody, InteriorBody, Inside),
        FRotator(0, Facing.Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
    Controller->SetControlRotation(Facing);
    Camera->SetWorldLocation(FMath::Lerp(ExteriorEye, LockerInterior, Inside));
    if (Time < 1.f) return;

    if (bEntering)
    {
        Character->Tags.AddUnique(TEXT("HiddenInLocker"));
        AddLockerViewFill(*Character, *Camera);
        Doors->SetOpening(false, UAirportGameConfig::Get()->LockerPeekProgress);
        LockerTransition = ELockerTransition::None;
        Controller->SetIgnoreLookInput(false);
    }
    else
    {
        HideReturn = LockerExit;
        PreviousFacing = Outward;
        PreviousPawnRotation = Outward.Quaternion();
        LeaveHiding(true);
    }
}

TOptional<FVector> UAirportDoorInput::FindHideExit(const ACharacter& Character) const
{
    const UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
    if (!Capsule) return HideReturn;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(HideExit), false, &Character);
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(
        Capsule->GetScaledCapsuleRadius(), FMath::Max(1.f, Capsule->GetScaledCapsuleHalfHeight() - 1.f));
    const FVector Direction = ActiveLockerDoors.IsValid() ? LockerOutward : PreviousFacing.Vector();
    for (const FVector& Offset : { FVector::ZeroVector, FVector(0, 0, 12), Direction * 25.f, -Direction * 25.f })
    {
        const FVector Candidate = HideReturn + Offset;
        if (!GetWorld()->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_Pawn, Shape, Query))
            return Candidate;
    }
    AirportNotice::Show(this, -1, 2.f, FColor(205, 197, 180), TEXT("밖에서 무언가가 막고 있다."));
    return {};
}

void UAirportDoorInput::LeaveHiding(bool bForce)
{
    if (!bHiding) return;
    if (auto* Character = Cast<ACharacter>(LastPawn.Get()))
    {
        FVector ExitLocation = HideReturn;
        if (!bForce)
        {
            const TOptional<FVector> Exit = FindHideExit(*Character);
            if (!Exit) return;
            ExitLocation = *Exit;
        }
        Character->SetActorLocationAndRotation(ExitLocation, PreviousPawnRotation, false, nullptr, ETeleportType::TeleportPhysics);
        CameraSmoothZOffset = 0.f;
        bHasLastPawnZ = false;
        if (auto* Camera = Character->FindComponentByClass<UCameraComponent>())
            Camera->SetRelativeLocation(PreviousCameraOffset);
        Character->SetActorEnableCollision(true);
        Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Character->Tags.Remove(TEXT("HiddenUnderDesk"));
        Character->Tags.Remove(TEXT("HiddenInLocker"));
        if (Controller.IsValid()) Controller->SetControlRotation(PreviousFacing);
    }
    if (LockerMask && GEngine->GameViewport)
        GEngine->GameViewport->RemoveViewportWidgetContent(LockerMask.ToSharedRef());
    LockerMask.Reset();
    if (USpotLightComponent* Fill = LockerViewFill.Get())
    {
        Fill->DestroyComponent();
    }
    LockerViewFill.Reset();
    if (AAirportDoor* Doors = ActiveLockerDoors.Get()) Doors->SetOpening(false);
    ActiveLockerDoors.Reset();
    if (LockerTransition != ELockerTransition::None && Controller.IsValid()) Controller->SetIgnoreLookInput(false);
    LockerTransition = ELockerTransition::None;
    bHiding = false;
    UpdateFlashlightVisibility();
}
