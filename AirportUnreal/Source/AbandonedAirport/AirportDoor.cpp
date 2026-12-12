#include "AirportDoor.h"
#include "AirportDoorInternal.h"
#include "AirportAtmosphere.h"
#include "AirportGameConfig.h"
#include "AirportGhostDirectorSubsystem.h"
#include "AirportRunFlow.h"
#include "AirportMainMenu.h"
#include "DrawDebugHelpers.h"
#include "AirportHotbar.h"
#include "MainSystem/AirportDebugSwitches.h"
#include "MainSystem/AirportPsychologySubsystem.h"
#include "MainSystem/HazardContainmentBox.h"
#include "MainSystem/PowerBreakerActor.h"
#include "MainSystem/LostAndFoundGameState.h"
#include "MainSystem/LostAndFoundGhostHazard.h"
#include "MainSystem/LostAndFoundHUDWidget.h"
#include "MainSystem/LostAndFoundInteractable.h"
#include "MainSystem/LostAndFoundInventoryComponent.h"
#include "MainSystem/LostAndFoundItemDefinition.h"
#include "MainSystem/LostAndFoundPlayerCharacter.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Input/SButton.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Styling/SlateBrush.h"

#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Modules/ModuleManager.h"
#include "Sound/SoundBase.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, AbandonedAirport, "AbandonedAirport");

void ResetFieldUIState();

using namespace AirportConfig;

namespace
{
int32 GBinderPage = 0;
const FVector FlashlightGrip(30.f, 12.5f, -10.8f);
const FRotator FlashlightAim(1.55f, -1.65f, 0.f);
const FVector FlashlightEmitter(13.02f, 0.f, 0.f);
constexpr float DetectorRange = 900.f;
constexpr float DetectorStableRange = 220.f;
constexpr float DetectorNeedleStop = 56.f;
constexpr float HeadlampInnerCone = 8.f;
constexpr float HeadlampOuterCone = 20.f;
constexpr float FlashlightEvenLightDist = 190.f;
constexpr float FlashlightClosestLightDist = 14.f;
constexpr float FlashlightPullNear = 60.f;
constexpr float FlashlightPullFar = 170.f;
const FVector FlashlightEyeEmitter(21.f, -8.f, 6.f);
constexpr float EntranceHoldDuration = .62f;
constexpr float EntranceFadeOut = .22f;
constexpr float EntranceFadeIn = .29f;
float GDetectorHoldAlpha = 0.f;
float GFlashlightPull = 0.f;
float GFlashlightPullTarget = 0.f;
float GHeadlampBlend = 1.f;
float GDetectorBeepTimer = 0.f;
float GDetectorInspectHold = 0.f;

constexpr bool bEnableHiddenBonusRelic = false;
constexpr bool bAllowChokeOnDetectorProv = false;

bool GChokeQTEActive = false;
float GChokeElapsed = 0.f;
constexpr float GChokeMaxDuration = 5.5f;
float GChokeStruggle = 0.f;
float GChokeLiftZ = 0.f;
FVector GChokeOriginLoc = FVector::ZeroVector;
TSharedPtr<SWidget> GChokeOverlay;

struct FDecoyTrap
{
    FString Name;
    bool bWrongMesh = false;
    bool bIsHiddenBonus = false;
    bool bRevealed = false;
    bool bTriggered = false;
    TWeakObjectPtr<AStaticMeshActor> Actor;
    TWeakObjectPtr<AAirportDoor> Container;
};
TArray<FDecoyTrap> GDecoyTraps;
float GDetectorProvocation = 0.f;
float GDetectorProvRollTimer = 0.f;
float GDetectorWarnThreshold = 0.42f;
bool GDetectorProvWarned = false;
bool GDebugXRayESP = false;
bool GHiddenBonusCollected = false;
bool GHiddenDoublePulseToggle = false;

void ClearDecoyTraps()
{
    for (FDecoyTrap& Trap : GDecoyTraps)
    {
        if (AStaticMeshActor* Actor = Trap.Actor.Get())
        {
            Actor->Destroy();
        }
    }
    GDecoyTraps.Reset();
    GDetectorProvocation = 0.f;
    GDetectorProvWarned = false;
    GHiddenBonusCollected = false;
}

int32 FindAimedDecoyTrap(APlayerController* Controller, UWorld* World)
{
    if (!Controller || !World) return INDEX_NONE;
    FVector Eye;
    FRotator View;
    Controller->GetPlayerViewPoint(Eye, View);
    for (int32 I = 0; I < GDecoyTraps.Num(); ++I)
    {
        const FDecoyTrap& Trap = GDecoyTraps[I];
        if (Trap.bTriggered || !Trap.Actor.IsValid() || !Trap.Container.IsValid() || !Trap.Container->IsOpening()) continue;
        const FVector Target = Trap.Actor->GetComponentsBoundingBox(true).GetCenter();
        const FVector Delta = Target - Eye;
        if (Delta.SizeSquared() > FMath::Square(195.f) || FVector::DotProduct(Delta.GetSafeNormal(), View.Vector()) < 0.985f) continue;
        FHitResult Hit;
        if (World->LineTraceSingleByChannel(Hit, Eye, Target, ECC_Visibility,
            FCollisionQueryParams(NAME_None, true, Controller->GetPawn())) && Hit.Distance + 4.f < Delta.Size()) continue;
        return I;
    }
    return INDEX_NONE;
}

void RemoveChokeOverlay()
{
    if (GChokeOverlay && GEngine->GameViewport)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(GChokeOverlay.ToSharedRef());
    }
    GChokeOverlay.Reset();
}

TWeakObjectPtr<AStaticMeshActor> GChokeApparition;
float GChokeApparitionAlpha = 0.f;
constexpr float ChokeApparitionDelay = 1.f;
double GChokeApparitionPreviewUntil = 0.0;
constexpr float ChokeApparitionMeshCenterZ = 215.f;

void RemoveChokeApparition()
{
    if (AStaticMeshActor* Ghost = GChokeApparition.Get()) Ghost->Destroy();
    GChokeApparition.Reset();
    GChokeApparitionAlpha = 0.f;
}

void SpawnChokeApparition(UWorld& World, const APlayerController& Controller)
{
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/ClothGhost/ClothGhost.ClothGhost"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PlayerHazmat/Materials/M_ChokeApparition.M_ChokeApparition"));
    if (!Mesh || !Material) return;

    FVector Eye;
    FRotator View;
    Controller.GetPlayerViewPoint(Eye, View);
    const APawn* Pawn = Controller.GetPawn();
    if (!Pawn) return;
    FCollisionQueryParams Query(NAME_None, false, Pawn);
    const FVector Chest = Pawn->GetActorLocation();

    FVector Best = FVector::ZeroVector;
    float BestDistance = 0.f;
    for (const float YawOffset : { 22.f, -22.f, 30.f, -30.f })
    {
        const FVector Direction = FRotator(0.f, View.Yaw + YawOffset, 0.f).Vector();
        FHitResult Hit;
        const bool bHit = World.SweepSingleByChannel(Hit, Chest, Chest + Direction * 480.f, FQuat::Identity,
            ECC_Visibility, FCollisionShape::MakeSphere(40.f), Query);
        const float Distance = bHit ? Hit.Distance : 480.f;
        if (Distance > BestDistance + 20.f)
        {
            BestDistance = Distance;
            Best = Chest + Direction * Distance;
        }
    }
    if (BestDistance < 160.f) return;

    constexpr float HeadRoom = 100.f;
    float CenterZ = Eye.Z + 70.f;
    FHitResult Ceiling;
    if (World.LineTraceSingleByChannel(Ceiling, Best, FVector(Best.X, Best.Y, CenterZ + HeadRoom), ECC_Visibility, Query))
        CenterZ = Ceiling.ImpactPoint.Z - HeadRoom;
    Best.Z = CenterZ;

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FRotator Facing(0.f, (Eye - Best).Rotation().Yaw, 0.f);
    AStaticMeshActor* Ghost = World.SpawnActor<AStaticMeshActor>(Best - FVector(0.f, 0.f, ChokeApparitionMeshCenterZ), Facing, Params);
    if (!Ghost) return;
    UStaticMeshComponent* Visual = Ghost->GetStaticMeshComponent();
    Visual->SetMobility(EComponentMobility::Movable);
    Visual->SetStaticMesh(Mesh);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetCastShadow(false);
    for (int32 Slot = 0; Slot < Visual->GetNumMaterials(); ++Slot)
    {
        Visual->SetMaterial(Slot, Material);
        if (UMaterialInstanceDynamic* Dynamic = Visual->CreateDynamicMaterialInstance(Slot))
            Dynamic->SetScalarParameterValue(TEXT("Presence"), 0.f);
    }
    GChokeApparition = Ghost;
}

void TickChokeApparition(UWorld* World, const APlayerController* Controller, float DeltaSeconds)
{
    const bool bPreview = World && World->GetTimeSeconds() < GChokeApparitionPreviewUntil;
    const bool bWanted = bPreview || (GChokeQTEActive && GChokeElapsed >= ChokeApparitionDelay);
    if (bWanted && !GChokeApparition.IsValid() && World && Controller) SpawnChokeApparition(*World, *Controller);
    AStaticMeshActor* Ghost = GChokeApparition.Get();
    if (!Ghost) return;

    float Target = bPreview ? 1.f : 0.f;
    if (bWanted && !bPreview)
    {
        const float Danger = FMath::Clamp((GChokeElapsed - ChokeApparitionDelay) / (GChokeMaxDuration - ChokeApparitionDelay), 0.f, 1.f);
        Target = FMath::Lerp(0.35f, 1.f, Danger) * (1.f - 0.75f * FMath::Clamp(GChokeStruggle, 0.f, 1.f));
    }
    GChokeApparitionAlpha = FMath::FInterpTo(GChokeApparitionAlpha, Target, DeltaSeconds, GChokeQTEActive || bPreview ? 1.8f : 7.f);
    if (!GChokeQTEActive && !bPreview && GChokeApparitionAlpha < 0.02f)
    {
        RemoveChokeApparition();
        return;
    }
    UStaticMeshComponent* Visual = Ghost->GetStaticMeshComponent();
    for (int32 Slot = 0; Slot < Visual->GetNumMaterials(); ++Slot)
    {
        if (UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Visual->GetMaterial(Slot)))
            Dynamic->SetScalarParameterValue(TEXT("Presence"), GChokeApparitionAlpha);
    }
}

void ShowChokeOverlay(const TSharedRef<const FCompositeFont>& Font)
{
    if (GChokeOverlay || !GEngine->GameViewport) return;
    const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");

    GChokeOverlay = SNew(SOverlay)
        + SOverlay::Slot()
        [
            SNew(SColorBlock)
            .Color_Lambda([]{
                const float Danger = FMath::Clamp(GChokeElapsed / GChokeMaxDuration, 0.f, 1.f);
                const float Pulse = 0.14f + 0.24f * Danger + 0.08f * FMath::Abs(FMath::Sin(GChokeElapsed * 8.f));
                return FLinearColor(0.18f, 0.01f, 0.04f, Pulse);
            })
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 155)
        [
            SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(0.85f, 0.18f, 0.20f, 0.95f)).Padding(2)
            [
                SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(0.05f, 0.02f, 0.03f, 0.94f)).Padding(FMargin(24, 14))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 6)
                    [
                        SNew(STextBlock)
                        .Text(FText::FromString(TEXT("숨이 쉬어지지 않는다")))
                        .Font(FSlateFontInfo(Font, 15)).ColorAndOpacity(FLinearColor(0.98f, 0.35f, 0.30f))
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 10)
                    [
                        SNew(STextBlock)
                        .Text(FText::FromString(TEXT("[ SPACE ]  연타")))
                        .Font(FSlateFontInfo(Font, 18)).ColorAndOpacity(FLinearColor(0.98f, 0.92f, 0.72f))
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
                    [
                        SNew(SBox).WidthOverride(360.f).HeightOverride(16.f)
                        [
                            SNew(SProgressBar)
                            .Percent_Lambda([]{ return FMath::Clamp(GChokeStruggle, 0.f, 1.f); })
                            .FillColorAndOpacity(FLinearColor(0.30f, 0.92f, 0.68f))
                        ]
                    ]
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SBox).WidthOverride(360.f).HeightOverride(6.f)
                        [
                            SNew(SProgressBar)
                            .Percent_Lambda([]{ return FMath::Clamp(1.f - (GChokeElapsed / GChokeMaxDuration), 0.f, 1.f); })
                            .FillColorAndOpacity(FLinearColor(0.92f, 0.24f, 0.20f))
                        ]
                    ]
                ]
            ]
        ];

    GChokeOverlay->SetVisibility(EVisibility::HitTestInvisible);
    GEngine->GameViewport->AddViewportWidgetContent(GChokeOverlay.ToSharedRef(), 42);
}

}

FAirportSessionState& GetAirportSessionState()
{
    static FAirportSessionState State;
    return State;
}

const TSharedRef<const FCompositeFont>& GetSharedAirportMenuFont()
{
    static const TSharedRef<const FCompositeFont> Font = MakeShared<FCompositeFont>(NAME_None,
        FPaths::ProjectContentDir() / TEXT("AirportMenuUI/MenuSans.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    return Font;
}


bool UAirportDoorInput::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UAirportDoorInput::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UAirportDoorInput, STATGROUP_Tickables);
}

void UAirportDoorInput::Tick(float DeltaSeconds)
{
    UWorld* World = GetWorld();
    if (!World || World->GetAuthGameMode<AAirportMenuMode>())
    {
        if (Input)
        {
            UnbindInput();
        }
        return;
    }
    APlayerController* LocalController = World->GetFirstPlayerController();
    if (!LocalController || !LocalController->IsLocalController())
    {
        if (Input)
        {
            UnbindInput();
        }
        return;
    }
    if (!bPreloadStarted)
    {
        BeginPreloadAssets();
    }
    if (Controller.Get() != LocalController)
    {
        UnbindInput();
        Controller = LocalController;
        Input = NewObject<UInputComponent>(LocalController);
        Input->RegisterComponent();
        Input->BindKey(EKeys::F, IE_Pressed, this, &UAirportDoorInput::Interact);
        Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &UAirportDoorInput::UseEquippedTool).bConsumeInput = false;
        Input->BindKey(EKeys::One, IE_Pressed, this, &UAirportDoorInput::SelectHotbarSlot0).bConsumeInput = false;
        Input->BindKey(EKeys::Two, IE_Pressed, this, &UAirportDoorInput::SelectHotbarSlot1).bConsumeInput = false;
        Input->BindKey(EKeys::Three, IE_Pressed, this, &UAirportDoorInput::SelectHotbarSlot2).bConsumeInput = false;
        Input->BindKey(EKeys::Four, IE_Pressed, this, &UAirportDoorInput::SelectHotbarSlot3).bConsumeInput = false;
        Input->BindKey(EKeys::Tab, IE_Pressed, this, &UAirportDoorInput::ToggleInventory).bConsumeInput = false;
        Input->BindKey(EKeys::I, IE_Pressed, this, &UAirportDoorInput::ToggleDevMenu).bConsumeInput = false;
        Input->BindKey(EKeys::G, IE_Pressed, this, &UAirportDoorInput::DropHeldOrCarried).bConsumeInput = false;
        Input->BindKey(EKeys::T, IE_Pressed, this, &UAirportDoorInput::ToggleHeadlamp);
        Input->BindKey(EKeys::V, IE_Pressed, this, &UAirportDoorInput::ToggleWristwatch).bConsumeInput = false;
        Input->BindKey(EKeys::F5, IE_Pressed, this, &UAirportDoorInput::DebugTriggerDarkWhisper).bConsumeInput = false;
        Input->BindKey(EKeys::F6, IE_Pressed, this, &UAirportDoorInput::DebugTriggerDarkDoorSlam).bConsumeInput = false;
        Input->BindKey(EKeys::F7, IE_Pressed, this, &UAirportDoorInput::DebugTriggerLightFlicker).bConsumeInput = false;
        Input->BindKey(EKeys::F8, IE_Pressed, this, &UAirportDoorInput::DebugTriggerLightBroadcast).bConsumeInput = false;
        Input->BindKey(EKeys::F9, IE_Pressed, this, &UAirportDoorInput::DebugApplyStress).bConsumeInput = false;
        Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &UAirportDoorInput::StartJump);
        Input->BindKey(EKeys::SpaceBar, IE_Released, this, &UAirportDoorInput::StopJump);
        LocalController->PushInputComponent(Input);
    }

    if (!bBoundMainSystemGameState)
    {
        if (ALostAndFoundGameState* LOFGameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
        {
            LOFGameState->OnGameEnded.AddDynamic(this, &UAirportDoorInput::HandleMainSystemGameEnded);
            bBoundMainSystemGameState = true;
        }
    }

    APawn* Pawn = LocalController->GetPawn();
    if (LastPawn.Get() != Pawn || LastPawn.IsStale())
    {
        ReleasePawn();
        LastPawn = Pawn;
        bUsingMainSystemCharacter = Cast<ALostAndFoundPlayerCharacter>(Pawn) != nullptr;
        if (ACharacter* Character = Cast<ACharacter>(Pawn))
        {
            if (UCameraComponent* Camera = Character->FindComponentByClass<UCameraComponent>())
            {
                UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
                PlayerMovement = Movement;
                PlayerCamera = Camera;
                BaseCameraRelativeLocation = Camera->GetRelativeLocation();
                LastPawnZ = Character->GetActorLocation().Z;
                bHasLastPawnZ = true;
                CameraSmoothZOffset = 0.f;
                OriginalWalkSpeed = Movement->MaxWalkSpeed;
                OriginalJumpZVelocity = Movement->JumpZVelocity;
                OriginalAirControl = Movement->AirControl;
                Movement->GetNavAgentPropertiesRef().bCanCrouch = true;
                Movement->SetCrouchedHalfHeight(52.f);
                Movement->MaxWalkSpeedCrouched = OriginalWalkSpeed * 0.48f;
                Movement->JumpZVelocity = UAirportGameConfig::Get()->JumpZVelocity;
                Movement->AirControl = UAirportGameConfig::Get()->AirControl;
                CreateHeldFlashlight(*Character, *Camera);
                if (!bUsingMainSystemCharacter)
                {
                    EnsureRuntimeItemDefinitions();
                    EnsurePlayerInventory(*Character);
                    CreateFieldTools(*Character, *Camera);
                    AddControlHints();
                    RefreshEquippedVisuals();
                    SyncUMGHUD();
                }
            }
        }
    }

    if (!bUsingMainSystemCharacter && !bTruckGearSpawned && OrderSheet.IsValid())
    {
        SpawnTruckGearAndHazardBox();
    }

    if (UAirportPsychologySubsystem* Psych = World->GetSubsystem<UAirportPsychologySubsystem>())
    {
        const bool bAnyLightOn = (!bHiding && bHeadlampOn) || (!bHiding && !CarriedHazardBox.IsValid() && IsFlashlightEquipped() && bFlashlightOn);
        bool bNearCursed = false;
        if (Pawn && RecoveryItems.IsValidIndex(0) && RecoveryItems[0].State == ERecoveryState::Missing && !bPurified)
        {
            if (const AStaticMeshActor* CursedActor = RecoveryItems[0].Actor.Get())
            {
                bNearCursed = FVector::DistSquared(Pawn->GetActorLocation(), CursedActor->GetActorLocation()) < FMath::Square(420.f);
            }
        }
        Psych->SetPlayerContext(bHiding, bAnyLightOn, bNearCursed, bOrderTaken);
        if (Psych->IsEndingActive())
        {
            CloseInventory();
            CloseDevMenu();
            CancelSkillCheckTask(false);
            if (GChokeQTEActive)
            {
                GChokeQTEActive = false;
                RemoveChokeOverlay();
            }
            RemoveChokeApparition();
            SetInteractionPrompt();
            return;
        }
        if (LocalController->WasInputKeyJustPressed(EKeys::NumPadOne))
        {
            Psych->TriggerAnomaly(EAirportAnomalyType::DarkWhisper, true);
        }
        else if (LocalController->WasInputKeyJustPressed(EKeys::NumPadTwo))
        {
            Psych->TriggerAnomaly(EAirportAnomalyType::DarkDoorSlam, true);
        }
        else if (LocalController->WasInputKeyJustPressed(EKeys::NumPadThree))
        {
            Psych->TriggerAnomaly(EAirportAnomalyType::LightFlicker, true);
        }
        else if (LocalController->WasInputKeyJustPressed(EKeys::NumPadFour))
        {
            Psych->TriggerAnomaly(EAirportAnomalyType::LightBroadcast, true);
        }
        else if (LocalController->WasInputKeyJustPressed(EKeys::NumPadFive))
        {
            Psych->SetPowerGridOn(!Psych->IsPowerGridOn());
        }
        else if (LocalController->WasInputKeyJustPressed(EKeys::NumPadSix))
        {
            Psych->ApplyDebugStress();
        }
        else if (LocalController->WasInputKeyJustPressed(EKeys::NumPadSeven))
        {
            Psych->TriggerEnding(EPsychologicalEndingType::MadnessBleeding);
            return;
        }
        else if (LocalController->WasInputKeyJustPressed(EKeys::NumPadEight) || LocalController->WasInputKeyJustPressed(EKeys::F10))
        {
            Psych->TriggerEnding(EPsychologicalEndingType::SpiritualAssimilation);
            return;
        }
        else if (LocalController->WasInputKeyJustPressed(EKeys::NumPadNine) || LocalController->WasInputKeyJustPressed(EKeys::F11))
        {
            Psych->TriggerEnding(EPsychologicalEndingType::RadiationBlindness);
            return;
        }
    }

    if (bDeparted)
    {
        SetInteractionPrompt();
        return;
    }
    const bool bEscape = LocalController->WasInputKeyJustPressed(EKeys::Escape);
    if (InventoryPanel && bEscape)
    {
        ToggleInventory();
        return;
    }
    if ((bEscape || LocalController->WasInputKeyJustPressed(EKeys::P)) && Cast<ACharacter>(Pawn) && !bMainSystemGameEnded && !IsBusy())
    {
        if (UAirportRunFlow* Flow = World->GetSubsystem<UAirportRunFlow>()) Flow->OpenPause();
        return;
    }

    if (DevMenuPanel && !bMainSystemGameEnded)
    {
        if (LocalController->WasInputKeyJustPressed(EKeys::Escape))
        {
            CloseDevMenu();
            return;
        }
        const bool bNext = LocalController->WasInputKeyJustPressed(EKeys::Right) || LocalController->WasInputKeyJustPressed(EKeys::Down);
        const bool bPrevious = LocalController->WasInputKeyJustPressed(EKeys::Left) || LocalController->WasInputKeyJustPressed(EKeys::Up);
        if (bNext || bPrevious)
        {
            DevMenuPage += bNext ? 1 : -1;
            RebuildDevMenu();
        }
        return;
    }

    if (GDebugXRayESP && GetWorld() && Pawn)
    {
        const FVector PlayerLoc = Pawn->GetActorLocation();
        for (int32 idx = 0; idx < RecoveryItems.Num(); ++idx)
        {
            const FRecoveryItem& Item = RecoveryItems[idx];
            if (Item.State != ERecoveryState::Missing || !Item.Actor.IsValid()) continue;
            const FBox Bounds = Item.Actor->GetComponentsBoundingBox(true);
            const FVector Center = Bounds.GetCenter();
            const FVector Extent = Bounds.GetExtent().ComponentMax(FVector(12.f, 12.f, 12.f));
            const FColor Col = (idx == 0) ? FColor(40, 255, 90) : FColor(70, 235, 220);
            DrawDebugBox(GetWorld(), Center, Extent, Col, false, -1.f, SDPG_Foreground, idx == 0 ? 3.0f : 2.0f);
            const float DistM = FVector::Dist(PlayerLoc, Center) / 100.f;
            DrawDebugString(GetWorld(), Center + FVector(0.f, 0.f, Extent.Z + 14.f),
                FString::Printf(TEXT("[%s] %s (%.1fm)"), idx == 0 ? TEXT("목표") : TEXT("보조"), *Item.Name, DistM),
                nullptr, Col, 0.f, true, 1.05f);
        }
        for (const FWorldGearPickup& Pickup : WorldGearPickups)
        {
            if (!Pickup.Actor.IsValid()) continue;
            const FBox Bounds = Pickup.Actor->GetComponentsBoundingBox(true);
            const FColor Col(245, 190, 70);
            DrawDebugBox(GetWorld(), Bounds.GetCenter(), Bounds.GetExtent().ComponentMax(FVector(10.f)), Col, false, -1.f, SDPG_Foreground, 2.f);
            DrawDebugString(GetWorld(), Bounds.GetCenter() + FVector(0.f, 0.f, 22.f), FString::Printf(TEXT("[장비] %s (%.1fm)"), *Pickup.DisplayName,
                FVector::Dist(PlayerLoc, Bounds.GetCenter()) / 100.f), nullptr, Col, 0.f, true, 1.05f);
        }
        for (const FDecoyTrap& Trap : GDecoyTraps)
        {
            if (Trap.bTriggered || !Trap.Actor.IsValid()) continue;
            const FBox Bounds = Trap.Actor->GetComponentsBoundingBox(true);
            const FVector Center = Bounds.GetCenter();
            const FVector Extent = Bounds.GetExtent().ComponentMax(FVector(12.f, 12.f, 12.f));
            const FColor Col = Trap.bIsHiddenBonus ? FColor(255, 215, 40) : FColor(255, 45, 45);
            DrawDebugBox(GetWorld(), Center, Extent, Col, false, -1.f, SDPG_Foreground, 2.8f);
            const float DistM = FVector::Dist(PlayerLoc, Center) / 100.f;
            DrawDebugString(GetWorld(), Center + FVector(0.f, 0.f, Extent.Z + 14.f),
                FString::Printf(TEXT("[%s] %s (%.1fm)"), Trap.bIsHiddenBonus ? TEXT("히든 보너스") : TEXT("미끼"), *Trap.Name, DistM),
                nullptr, Col, 0.f, true, 1.05f);
        }
    }

    TickChokeApparition(GetWorld(), LocalController, DeltaSeconds);

    if (LocalController->WasInputKeyJustPressed(EKeys::C) && !InventoryPanel && !DevMenuPanel && !bHiding && !bEntranceFading && !GChokeQTEActive && !bMainSystemGameEnded)
    {
        GetAirportSessionState().bCrouchToggled = !GetAirportSessionState().bCrouchToggled;
    }

    if (GChokeQTEActive)
    {
        SetInteractionPrompt();
        GChokeElapsed += DeltaSeconds;

        if (GChokeStruggle >= 1.f)
        {
            GChokeQTEActive = false;
            RemoveChokeOverlay();
            if (ACharacter* ChokeChar = Cast<ACharacter>(Pawn))
            {
                if (UCharacterMovementComponent* Move = ChokeChar->GetCharacterMovement())
                {
                    Move->SetMovementMode(MOVE_Falling);
                }
            }
            if (UCameraComponent* Cam = PlayerCamera.Get()) Cam->SetRelativeRotation(FRotator::ZeroRotator);
            LocalController->SetIgnoreMoveInput(false);
            if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
            {
                Psych->GrantAnomalyGrace(8.0f);
                Psych->NotifySkillCheckFeedback(true, true, TEXT("영적 목조르기 탈출"));
            }
            return;
        }

        GChokeStruggle = FMath::Max(0.f, GChokeStruggle - 0.10f * DeltaSeconds);

        if (ACharacter* ChokeChar = Cast<ACharacter>(Pawn))
        {
            if (UCharacterMovementComponent* Move = ChokeChar->GetCharacterMovement())
            {
                Move->StopMovementImmediately();
                Move->SetMovementMode(MOVE_Flying);
            }
            const float TargetLift = FMath::Lerp(0.f, 95.f, FMath::Clamp(GChokeElapsed / 2.2f, 0.f, 1.f));
            const float StepZ = FMath::Max(0.f, TargetLift - GChokeLiftZ);
            if (StepZ > 0.01f)
            {
                FHitResult LiftHit;
                ChokeChar->AddActorWorldOffset(FVector(0.f, 0.f, StepZ), true, &LiftHit);
                GChokeLiftZ += StepZ;
            }
            FRotator CtrlRot = LocalController->GetControlRotation();
            const float TargetPitch = FMath::FInterpTo(CtrlRot.Pitch, 18.f + FMath::Sin(GChokeElapsed * 14.f) * 3.5f, DeltaSeconds, 3.f);
            CtrlRot.Pitch = FMath::Clamp(TargetPitch, -60.f, 55.f);
            LocalController->SetControlRotation(CtrlRot);
            if (UCameraComponent* Cam = PlayerCamera.Get())
            {
                Cam->SetRelativeRotation(FRotator(0.f, 0.f, FMath::Sin(GChokeElapsed * 19.f) * 5.5f));
            }
        }

        if (GChokeElapsed >= GChokeMaxDuration)
        {
            GChokeQTEActive = false;
            RemoveChokeOverlay();
            if (ACharacter* ChokeChar = Cast<ACharacter>(Pawn))
            {
                if (UCharacterMovementComponent* Move = ChokeChar->GetCharacterMovement())
                {
                    Move->SetMovementMode(MOVE_Falling);
                }
            }
            if (UCameraComponent* Cam = PlayerCamera.Get()) Cam->SetRelativeRotation(FRotator::ZeroRotator);
            LocalController->SetIgnoreMoveInput(false);
            if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
            {
                Psych->GrantAnomalyGrace(8.0f);
                if (Psych->GetSanity() <= 36.f)
                {
                    Psych->TriggerEnding(EPsychologicalEndingType::SpiritualAssimilation);
                }
                else
                {
                    Psych->SufferShock(35.f, 0.f, TEXT("간신히 숨이 돌아왔다..."));
                }
            }
        }
        return;
    }

    if (ActiveSkillTask != ESkillCheckTaskType::None)
    {
        if (LocalController->WasInputKeyJustPressed(EKeys::Escape))
        {
            CancelSkillCheckTask(true);
        }
        else
        {
            TickSkillCheckTask(DeltaSeconds);
        }
    }

    if (InventoryPanel || bMainSystemGameEnded)
    {
        if (InventoryPanel && !bMainSystemGameEnded)
        {
            if (LocalController->WasInputKeyJustPressed(EKeys::Right))
            {
                GBinderPage = (GBinderPage + 1) % 3;
                AirportAudio::Play(this, TEXT("Page"), .7f);
                CloseInventory();
                ToggleInventory();
                return;
            }
            if (LocalController->WasInputKeyJustPressed(EKeys::Left))
            {
                GBinderPage = (GBinderPage + 2) % 3;
                AirportAudio::Play(this, TEXT("Page"), .7f, .93f);
                CloseInventory();
                ToggleInventory();
                return;
            }
        }
        if (InventoryPanel && DraggingSlotIndex != INDEX_NONE && !FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
        {
            const int32 FromSlot = DraggingSlotIndex;
            const int32 ToSlot = HoveredSlotIndex;
            DraggingSlotIndex = INDEX_NONE;
            if (PlayerInventory && ToSlot != FromSlot)
            {
                AirportHotbar::Move(*PlayerInventory, FromSlot, ToSlot);
                PendingSwapSlotIndex = INDEX_NONE;
                RefreshEquippedVisuals();
                SyncUMGHUD();
            }
        }
        SetInteractionPrompt();
        return;
    }
    if (LockerTransition != ELockerTransition::None) TickLockerTransition(DeltaSeconds);
    const FString Recovery = bHiding ? FString() : RecoveryPrompt();
    if (!Recovery.IsEmpty()) SetInteractionPrompt(*Recovery);
    else if (!bHiding && CanReadOrder()) SetInteractionPrompt(TEXT("[F]  회수 의뢰서 확인"));
    else if (bHiding) SetInteractionPrompt(LockerTransition == ELockerTransition::None ? TEXT("[F]  나오기") : nullptr);
    else if (!bUsingMainSystemCharacter && !CarriedHazardBox.IsValid())
    {
        const int32 GearIndex = FindAimedGearPickup();
        if (GearIndex != INDEX_NONE && WorldGearPickups.IsValidIndex(GearIndex))
        {
            const bool bIsHazmat = WorldGearPickups[GearIndex].ItemId == TEXT("HazmatSuit");
            const FString GearPrompt = bIsHazmat
                ? TEXT("[F]  방호복 입기")
                : FString::Printf(TEXT("[F]  %s 챙기기"), *WorldGearPickups[GearIndex].DisplayName);
            SetInteractionPrompt(*GearPrompt);
        }
        else if (AHazardContainmentBox* AimedBox = FindAimedHazardBox())
        {
            const FString BoxPrompt = ILostAndFoundInteractable::Execute_GetInteractionPrompt(AimedBox, Pawn).ToString();
            SetInteractionPrompt(*BoxPrompt);
        }
        else
        {
            TickEntrance(*LocalController, Pawn, DeltaSeconds);
        }
    }
    else TickEntrance(*LocalController, Pawn, DeltaSeconds);

    if (UCharacterMovementComponent* Movement = PlayerMovement.Get())
    {
        const bool bShiftHeld = !GetAirportSessionState().bCrouchToggled && (LocalController->IsInputKeyDown(EKeys::LeftShift)
            || LocalController->IsInputKeyDown(EKeys::RightShift));
        const float SpeedScale = GetAirportSessionState().bCrouchToggled ? (UAirportGameConfig::Get()->WalkSpeedScale * 0.55f) : (bShiftHeld ? UAirportGameConfig::Get()->RunSpeedScale : UAirportGameConfig::Get()->WalkSpeedScale);
        const float DesiredSpeed = OriginalWalkSpeed * SpeedScale;
        if (!FMath::IsNearlyEqual(Movement->MaxWalkSpeed, DesiredSpeed))
        {
            Movement->MaxWalkSpeed = DesiredSpeed;
        }
    }

    if (PlayerMovement.IsValid())
    {
        ACharacter* Character = CastChecked<ACharacter>(Pawn);
        UpdateCameraStairSmoothing(*Character, DeltaSeconds);
        UpdateFlashlightAndAmbient(*Character, DeltaSeconds);
        const float GroundSpeed = Character->GetCharacterMovement()->IsMovingOnGround()
            ? static_cast<float>(Character->GetVelocity().Size2D()) : 0.f;
        const bool bRunningAnim = !GetAirportSessionState().bCrouchToggled && (LocalController->IsInputKeyDown(EKeys::LeftShift)
            || LocalController->IsInputKeyDown(EKeys::RightShift)) && GroundSpeed > 250.f;
        UpdateHazmatAnimations(*Character, GroundSpeed, bRunningAnim);
        const float Pace = FMath::Clamp(GroundSpeed / 430.f, 0.f, 1.f);
        FlashlightStride = FMath::FInterpTo(FlashlightStride, Pace, DeltaSeconds, 6.5f);
        if (GroundSpeed > 12.f)
        {
            constexpr float GaitCycleDistance = 325.f;
            FlashlightStepPhase = FMath::Fmod(
                FlashlightStepPhase + (2.f * PI / GaitCycleDistance) * GroundSpeed * DeltaSeconds, 2.f * PI);
        }
        const float Side = FMath::Sin(FlashlightStepPhase) * FlashlightStride;
        const float Drop = FMath::Sin(2.f * FlashlightStepPhase) * FlashlightStride;
        const float Lag = FMath::Sin(2.f * FlashlightStepPhase - .55f) * FlashlightStride;
        const FVector Offset(.58f * Lag, .93f * Side, .97f * Drop);
        const FRotator WristMotion(1.28f * Lag, .98f * Side, -1.85f * Side);
        if (UStaticMeshComponent* View = FlashlightView.Get(); View && View->GetAttachParent() == PlayerCamera.Get())
            View->SetRelativeLocationAndRotation(FlashlightGrip + Offset, FlashlightAim + WristMotion);
        if (AHazardContainmentBox* Box = CarriedHazardBox.Get())
        {
            Box->SetActorRelativeLocation(HazardCrateCarryOffset + Offset * 0.65f);
            Box->SetActorRelativeRotation(HazardBoxCarryTilt + FRotator(WristMotion.Pitch * 0.4f, WristMotion.Yaw * 0.4f, WristMotion.Roll * 0.4f));
        }
        if (UStaticMeshComponent* Tool = FieldView.Get(); Tool && ToolSlot && !CarriedHazardBox.IsValid())
        {
            const bool bDetectorHeld = (ToolSlot == 1)
                && LocalController->IsInputKeyDown(EKeys::LeftMouseButton)
                && !InventoryPanel && !DevMenuPanel && !bHiding && !bEntranceFading
                && ActiveSkillTask == ESkillCheckTaskType::None;
            GDetectorHoldAlpha = FMath::FInterpTo(GDetectorHoldAlpha, bDetectorHeld ? 1.f : 0.f, DeltaSeconds, 9.f);

            FieldPulse = FMath::Max(0.f, FieldPulse - DeltaSeconds / (ToolSlot == 1 ? .46f : .85f));
            FieldDraw = FMath::Max(0.f, FieldDraw - DeltaSeconds / .22f);
            const float Lift = FMath::Max(FMath::Sin(FieldPulse * PI), GDetectorHoldAlpha * 0.95f);
            const FVector Position(30.f + Lift * 2.5f, -14.f + Lift * 3.2f, -11.f + Lift * 3.4f - FieldDraw * 10.f);
            const FRotator Facing(0.f, -85.f, ToolSlot == 1 ? -35.f : -9.f);
            Tool->SetRelativeLocationAndRotation(Position + Offset * .75f, Facing + WristMotion + FRotator(0, 0, Lift * 11.f));
            const float Signal = ToolSlot == 1 ? UpdateDetectorNeedle(DeltaSeconds) : 0.f;
            if (auto* Light = FieldLamp.Get())
            {
                if (FieldPulse > KINDA_SMALL_NUMBER)
                {
                    Light->SetIntensity(FieldPulse * .65f);
                }
                else
                {
                    Light->SetLightColor(FLinearColor(.80f, .57f, .27f));
                    Light->SetIntensity(Signal > 0.f ? .04f + .16f * Signal : 0.f);
                }
            }
        }
        else
        {
            GDetectorHoldAlpha = 0.f;
            GDetectorInspectHold = 0.f;
        }
    }
}

void UAirportDoorInput::ToggleHeadlamp()
{
    if (InventoryPanel || DevMenuPanel || bMainSystemGameEnded) return;
    USpotLightComponent* Lamp = Headlamp.Get();
    if (bHiding || !Lamp || !Controller.IsValid() || Lamp->GetOwner() != Controller->GetPawn())
    {
        return;
    }
    bHeadlampOn = !bHeadlampOn;
    UpdateFlashlightVisibility();
    SyncUMGHUD();
}

void UAirportDoorInput::ToggleFlashlight()
{
    if (InventoryPanel || bMainSystemGameEnded || CarriedHazardBox.IsValid() || !IsFlashlightEquipped()) return;
    USpotLightComponent* Lamp = Flashlight.Get();
    if (bHiding || !Lamp || !Controller.IsValid() || Lamp->GetOwner() != Controller->GetPawn())
    {
        return;
    }
    bFlashlightOn = !bFlashlightOn;
    UpdateFlashlightVisibility();
    SyncUMGHUD();
}

void UAirportDoorInput::UpdateFlashlightVisibility()
{
    const bool bCarrying = CarriedHazardBox.IsValid();
    const bool bFlashlightActive = !bHiding && !bCarrying && IsFlashlightEquipped();
    const bool bShowFieldTool = !bHiding && !bCarrying && ToolSlot != 0;

    if (auto* Tool = FieldView.Get()) Tool->SetVisibility(bShowFieldTool);
    if (auto* Needle = DetectorNeedle.Get()) Needle->SetVisibility(bShowFieldTool && ToolSlot == 1);
    if (auto* Light = FieldLamp.Get()) Light->SetVisibility(bShowFieldTool);
    if (UStaticMeshComponent* View = FlashlightView.Get())
    {
        View->SetVisibility(bFlashlightActive);
    }
    if (UPointLightComponent* Fill = FlashlightFill.Get())
    {
        Fill->SetVisibility(bFlashlightActive);
    }
    if (USpotLightComponent* Lamp = Flashlight.Get())
    {
        Lamp->SetVisibility(bFlashlightActive && bFlashlightOn);
    }
    if (UMaterialInstanceDynamic* Lens = FlashlightLens.Get())
    {
        Lens->SetVectorParameterValue(TEXT("Emissive"), (bFlashlightActive && bFlashlightOn) ? FLinearColor(.85f, .96f, 1.15f) : FLinearColor::Black);
    }
    if (UMaterialInstanceDynamic* Status = FlashlightStatus.Get())
    {
        Status->SetVectorParameterValue(TEXT("Emissive"), (bFlashlightActive && bFlashlightOn) ? FLinearColor(.15f, .54f, .18f) : FLinearColor::Black);
    }
    if (USpotLightComponent* Head = Headlamp.Get())
    {
        Head->SetVisibility(!bHiding && bHeadlampOn);
    }
    if (UPointLightComponent* Ambient = NightAmbientFill.Get())
    {
        Ambient->SetVisibility(!bHiding);
    }
    if (USkeletalMeshComponent* FPArms = HazmatFPArms.Get())
    {
        const bool bShowHazmatArms = !bHiding && !bShowFieldTool && !CarriedHazardBox.IsValid() && IsFlashlightEquipped();
        FPArms->SetVisibility(bShowHazmatArms);
    }
}

void UAirportDoorInput::StartJump()
{
    if (GChokeQTEActive)
    {
        GChokeStruggle = FMath::Min(1.05f, GChokeStruggle + 0.16f);
        if (FieldSounds.IsValidIndex(0) && FieldSounds[0])
        {
            UGameplayStatics::PlaySound2D(this, FieldSounds[0], 0.45f, 0.90f + FMath::Clamp(GChokeStruggle, 0.f, 1.f) * 0.55f);
        }
        else if (CachedLatchSound)
        {
            UGameplayStatics::PlaySound2D(this, CachedLatchSound, 0.40f, 1.15f + FMath::Clamp(GChokeStruggle, 0.f, 1.f) * 0.4f);
        }
        return;
    }
    if (ActiveSkillTask != ESkillCheckTaskType::None)
    {
        HandleSkillCheckInput();
        return;
    }
    if (InventoryPanel || DevMenuPanel || bHiding || bEntranceFading || !Controller.IsValid() || Controller->IsMoveInputIgnored())
    {
        return;
    }
    if (ACharacter* Character = Cast<ACharacter>(Controller->GetPawn()))
    {
        Character->Jump();
    }
}

void UAirportDoorInput::StopJump()
{
    if (!Controller.IsValid())
    {
        return;
    }
    if (ACharacter* Character = Cast<ACharacter>(Controller->GetPawn()))
    {
        Character->StopJumping();
    }
}

void UAirportDoorInput::UpdateCameraStairSmoothing(ACharacter& Character, float DeltaSeconds)
{
    UCameraComponent* Camera = PlayerCamera.Get();
    if (!Camera)
    {
        return;
    }
    if (bHiding || bEntranceFading)
    {
        bHasLastPawnZ = false;
        CameraSmoothZOffset = 0.f;
        return;
    }

    const float CurrentZ = Character.GetActorLocation().Z;
    if (!bHasLastPawnZ)
    {
        LastPawnZ = CurrentZ;
        bHasLastPawnZ = true;
        CameraSmoothZOffset = 0.f;
        return;
    }

    const float DeltaZ = CurrentZ - LastPawnZ;
    LastPawnZ = CurrentZ;

    if (FMath::Abs(DeltaZ) > 55.f)
    {
        CameraSmoothZOffset = 0.f;
    }
    else if (Character.GetCharacterMovement()->IsMovingOnGround() && FMath::Abs(DeltaZ) > 1.2f)
    {
        CameraSmoothZOffset = FMath::Clamp(CameraSmoothZOffset - DeltaZ, -38.f, 38.f);
    }

    CameraSmoothZOffset = FMath::FInterpTo(CameraSmoothZOffset, 0.f, DeltaSeconds, 13.f);
    if (FMath::Abs(CameraSmoothZOffset) < 0.05f)
    {
        CameraSmoothZOffset = 0.f;
    }
    const float TargetCrouchZ = (GetAirportSessionState().bCrouchToggled && !bHiding) ? -48.f : 0.f;
    GetAirportSessionState().CrouchZOffset = FMath::FInterpTo(GetAirportSessionState().CrouchZOffset, TargetCrouchZ, DeltaSeconds, 11.f);
    const float TotalWorldZOffset = CameraSmoothZOffset + GetAirportSessionState().CrouchZOffset;
    FVector LocalOffset(0.f, 0.f, TotalWorldZOffset);
    if (const USceneComponent* ParentComp = Camera->GetAttachParent())
    {
        const FTransform ParentXf = ParentComp->GetSocketTransform(Camera->GetAttachSocketName(), RTS_World);
        LocalOffset = ParentXf.InverseTransformVectorNoScale(FVector(0.f, 0.f, TotalWorldZOffset));
    }
    Camera->SetRelativeLocation(BaseCameraRelativeLocation + LocalOffset);
}

void UAirportDoorInput::UpdateFlashlightAndAmbient(ACharacter& Character, float DeltaSeconds)
{
    const bool bStrongBeamActive = !bHiding && !CarriedHazardBox.IsValid() && IsFlashlightEquipped() && bFlashlightOn;
    if (USpotLightComponent* Lamp = Flashlight.Get(); Lamp && bStrongBeamActive)
    {
        const UCameraComponent* Camera = PlayerCamera.Get();
        const USceneComponent* Parent = Lamp->GetAttachParent();
        if (Camera && Parent)
        {
            GFlashlightPull = FMath::FInterpTo(GFlashlightPull, GFlashlightPullTarget, DeltaSeconds, 12.f);
            const FVector LensLocation = Parent->GetComponentTransform().TransformPosition(
                Parent == Camera ? FlashlightCameraEmitter : FlashlightEmitter);
            const FVector EyeLocation = Camera->GetComponentTransform().TransformPosition(FlashlightEyeEmitter);
            Lamp->SetWorldLocation(FMath::Lerp(LensLocation, EyeLocation, GFlashlightPull));
        }
        FlashlightSweepCooldown -= DeltaSeconds;
        if (FlashlightSweepCooldown <= 0.f)
        {
            FlashlightSweepCooldown = 0.05f;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(FlashlightProximity), false, &Character);
            const auto Reach = [&](const FVector& Start, const FVector& Direction, float Range)
            {
                FHitResult Hit;
                float Distance = GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Direction * Range, ECC_Visibility, Params)
                    ? static_cast<float>(Hit.Distance) : Range;
                for (const TWeakObjectPtr<AAirportDoor>& Door : InteractionDoors)
                {
                    if (Door.IsValid()) Distance = FMath::Min(Distance, Door->AimDistance(Start, Direction, Range, true));
                }
                return Distance;
            };
            const FVector Forward = Lamp->GetForwardVector();
            if (Camera)
            {
                const float EyeReach = Reach(Camera->GetComponentLocation(), Forward, FlashlightPullFar);
                GFlashlightPullTarget = 1.f - FMath::SmoothStep(FlashlightPullNear, FlashlightPullFar, EyeReach);
            }
            const FVector Start = Lamp->GetComponentLocation();
            float Nearest = Reach(Start, Forward, FlashlightEvenLightDist);
            constexpr float SideSlope = .42f;
            constexpr float SideWeight = 1.35f;
            for (const FVector& Side : { Lamp->GetRightVector(), -Lamp->GetRightVector(), Lamp->GetUpVector(), -Lamp->GetUpVector() })
            {
                Nearest = FMath::Min(Nearest, SideWeight * Reach(Start, (Forward + Side * SideSlope).GetSafeNormal(), FlashlightEvenLightDist));
            }
            FlashlightTargetScale = FMath::Square(
                FMath::Clamp(Nearest, FlashlightClosestLightDist, FlashlightEvenLightDist) / FlashlightEvenLightDist);
        }
        FlashlightIntensityScale = FMath::FInterpTo(FlashlightIntensityScale, FlashlightTargetScale, DeltaSeconds,
            FlashlightTargetScale < FlashlightIntensityScale ? 18.f : 7.f);
        const UAirportAtmosphere* Atmosphere = GetWorld()->GetSubsystem<UAirportAtmosphere>();
        const float Stutter = Atmosphere ? Atmosphere->GetFlashlightStutter() : 1.f;
        Lamp->SetIntensity(UAirportGameConfig::Get()->FlashlightBaseIntensity * FlashlightIntensityScale * Stutter);
    }

    GHeadlampBlend = FMath::FInterpTo(GHeadlampBlend, bStrongBeamActive ? 0.f : 1.f, DeltaSeconds, 14.f);
    if (USpotLightComponent* Head = Headlamp.Get())
    {
        Head->SetIntensity(UAirportGameConfig::Get()->HeadlampBaseIntensity * GHeadlampBlend);
    }

    if (UPointLightComponent* Ambient = NightAmbientFill.Get())
    {
        const bool bAnyLightOn = bStrongBeamActive || (!bHiding && bHeadlampOn);
        const float TargetAmbient = bHiding ? 0.f : (bStrongBeamActive ? 0.35f : (bAnyLightOn ? 0.65f : 1.f));
        NightAmbientAlpha = FMath::FInterpTo(NightAmbientAlpha, TargetAmbient, DeltaSeconds, bAnyLightOn ? 4.f : 1.4f);
        Ambient->SetIntensity(UAirportGameConfig::Get()->NightAmbientBaseIntensity * NightAmbientAlpha);
    }
}

void UAirportDoorInput::CreateHeldFlashlight(ACharacter& Character, UCameraComponent& Camera)
{
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/Airport/Current/Flashlight/SM_AirportFlashlight.SM_AirportFlashlight"));
    USceneComponent* EmitterParent = &Camera;
    if (Mesh)
    {
        UStaticMeshComponent* View = NewObject<UStaticMeshComponent>(&Character, TEXT("HeldFlashlight"));
        View->SetupAttachment(&Camera);
        View->SetMobility(EComponentMobility::Movable);
        View->SetRelativeLocationAndRotation(FlashlightGrip, FlashlightAim);
        View->SetStaticMesh(Mesh);
        View->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        View->SetGenerateOverlapEvents(false);
        View->SetCanEverAffectNavigation(false);
        View->SetOnlyOwnerSee(true);
        View->SetCastShadow(false);
        View->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
        View->SetLightingChannels(true, true, false);
        View->RegisterComponent();
        FlashlightView = View;
        EmitterParent = View;

        const int32 LensSlot = View->GetMaterialIndex(TEXT("Lens"));
        const int32 StatusSlot = View->GetMaterialIndex(TEXT("Status"));
        if (LensSlot != INDEX_NONE)
        {
            FlashlightLens = View->CreateDynamicMaterialInstance(LensSlot);
        }
        if (StatusSlot != INDEX_NONE)
        {
            FlashlightStatus = View->CreateDynamicMaterialInstance(StatusSlot);
        }

        TInlineComponentArray<USkeletalMeshComponent*> SkeletalMeshes;
        Character.GetComponents(SkeletalMeshes);
        for (USkeletalMeshComponent* Component : SkeletalMeshes)
        {
            if (Component->FirstPersonPrimitiveType == EFirstPersonPrimitiveType::FirstPerson &&
                !Component->bHiddenInGame)
            {
                Component->SetHiddenInGame(true);
                ReplacedFirstPersonMesh = Component;
                break;
            }
        }

        UPointLightComponent* Fill = NewObject<UPointLightComponent>(&Character, TEXT("FlashlightViewFill"));
        Fill->SetupAttachment(&Camera);
        Fill->SetRelativeLocation(FVector(3.f, 0.f, 7.f));
        Fill->SetMobility(EComponentMobility::Movable);
        Fill->SetIntensityUnits(ELightUnits::Candelas);
        Fill->SetIntensity(.85f);
        Fill->SetLightColor(FLinearColor(.74f, .84f, 1.f));
        Fill->SetAttenuationRadius(85.f);
        Fill->SetLightingChannels(false, true, false);
        Fill->SetCastShadows(false);
        Fill->SetIndirectLightingIntensity(0.f);
        Fill->RegisterComponent();
        FlashlightFill = Fill;
    }

    USpotLightComponent* Lamp = NewObject<USpotLightComponent>(&Character, TEXT("FlashlightBeam"));
    Lamp->SetupAttachment(EmitterParent);
    Lamp->SetRelativeLocation(Mesh ? FlashlightEmitter : FVector::ZeroVector);
    Lamp->SetMobility(EComponentMobility::Movable);
    Lamp->SetIntensityUnits(ELightUnits::Candelas);
    Lamp->SetIntensity(UAirportGameConfig::Get()->FlashlightBaseIntensity);
    Lamp->SetLightColor(FLinearColor(.94f, .96f, 1.f));
    Lamp->SetAttenuationRadius(1550.f);
    Lamp->SetInnerConeAngle(18.f);
    Lamp->SetOuterConeAngle(40.f);
    Lamp->SetSourceRadius(12.f);
    Lamp->SetSoftSourceRadius(16.f);
    Lamp->SetSpecularScale(0.35f);
    Lamp->SetCastShadows(true);
    Lamp->SetIndirectLightingIntensity(0.35f);
    Lamp->SetVisibility(false);
    Lamp->RegisterComponent();
    Flashlight = Lamp;
    FlashlightIntensityScale = 1.f;

    USpotLightComponent* Head = NewObject<USpotLightComponent>(&Character, TEXT("WeakHeadlampBeam"));
    Head->SetupAttachment(&Camera);
    Head->SetRelativeLocation(FVector(8.f, 0.f, 6.f));
    Head->SetMobility(EComponentMobility::Movable);
    Head->SetIntensityUnits(ELightUnits::Candelas);
    Head->SetIntensity(UAirportGameConfig::Get()->HeadlampBaseIntensity);
    Head->SetLightColor(FLinearColor(0.86f, 0.80f, 0.66f));
    Head->SetAttenuationRadius(UAirportGameConfig::Get()->HeadlampAttenuationRadius);
    Head->SetInnerConeAngle(HeadlampInnerCone);
    Head->SetOuterConeAngle(HeadlampOuterCone);
    Head->SetSourceRadius(3.f);
    Head->SetSoftSourceRadius(5.f);
    Head->SetSpecularScale(0.15f);
    Head->SetCastShadows(true);
    Head->SetIndirectLightingIntensity(0.08f);
    Head->SetVisibility(false);
    Head->RegisterComponent();
    Headlamp = Head;

    UPointLightComponent* Ambient = NewObject<UPointLightComponent>(&Character, TEXT("NightAmbientFill"));
    Ambient->SetupAttachment(&Camera);
    Ambient->SetRelativeLocation(FVector(12.f, 0.f, 0.f));
    Ambient->SetMobility(EComponentMobility::Movable);
    Ambient->bUseInverseSquaredFalloff = false;
    Ambient->SetLightFalloffExponent(1.6f);
    Ambient->SetIntensityUnits(ELightUnits::Unitless);
    Ambient->SetIntensity(UAirportGameConfig::Get()->NightAmbientBaseIntensity);
    Ambient->SetLightColor(FLinearColor(.55f, .66f, .85f));
    Ambient->SetAttenuationRadius(620.f);
    Ambient->SetSpecularScale(0.04f);
    Ambient->SetCastShadows(false);
    Ambient->SetIndirectLightingIntensity(0.f);
    Ambient->RegisterComponent();
    NightAmbientFill = Ambient;
    NightAmbientAlpha = 1.f;
}

void UAirportDoorInput::Deinitialize()
{
    if (bBoundMainSystemGameState && GetWorld())
    {
        if (ALostAndFoundGameState* LOFGameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
        {
            LOFGameState->OnGameEnded.RemoveDynamic(this, &UAirportDoorInput::HandleMainSystemGameEnded);
        }
    }
    bBoundMainSystemGameState = false;
    bMainSystemGameEnded = false;
    if (PreloadHandle.IsValid())
    {
        PreloadHandle->ReleaseHandle();
        PreloadHandle.Reset();
    }
    bPreloadStarted = false;
    CachedLedgerBrushes.Reset();
    CachedLedgerTextures.Reset();
    CachedOrderMeshes.Reset();
    CachedLatchSound = nullptr;
    ClearWorldGearAndBox();
    RuntimeItemDefinitions.Reset();
    PlayerInventory = nullptr;
    ActiveUMGHUD.Reset();
    CloseDevMenu();
    RemoveSkillCheckOverlay();
    GChokeQTEActive = false;
    RemoveChokeOverlay();
    RemoveChokeApparition();
    ClearDecoyTraps();
    GChokeApparitionPreviewUntil = 0.0;
    ResetFieldUIState();
    AirportDebug::ResetSwitches();
    GDebugXRayESP = false;
    GetAirportSessionState().bCrouchToggled = false;
    GetAirportSessionState().CrouchZOffset = 0.f;
    GBinderPage = 0;
    GDetectorHoldAlpha = 0.f;
    GDetectorBeepTimer = 0.f;
    GDetectorInspectHold = 0.f;
    UnbindInput();
    Super::Deinitialize();
}

void UAirportDoorInput::BeginPreloadAssets()
{
    bPreloadStarted = true;
    TArray<FSoftObjectPath> AssetsToLoad;
    static const TCHAR* const LedgerKeys[] = {
        TEXT("BookCover"), TEXT("BookTab"),
        TEXT("Icon_Flashlight"), TEXT("Icon_Detector"), TEXT("Icon_Purifier"), TEXT("Icon_Medicine"),
        TEXT("Icon_RadDeconKit"), TEXT("Icon_HazmatSuit"),
        TEXT("Icon_OrderBook"), TEXT("Icon_OrderFigure"), TEXT("Icon_OrderBadge"), TEXT("Icon_OrderTag")
    };
    for (const TCHAR* Key : LedgerKeys)
    {
        AssetsToLoad.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/AirportMenuUI/Ledger/%s.%s"), Key, Key)));
    }
    static const TCHAR* const OrderAssets[] = { TEXT("Book"), TEXT("Figure"), TEXT("Badge"), TEXT("Tag") };
    for (const TCHAR* Asset : OrderAssets)
    {
        AssetsToLoad.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Airport/Current/SearchFurniture/Orders/SM_Order%s.SM_Order%s"), Asset, Asset)));
    }
    AssetsToLoad.Add(FSoftObjectPath(TEXT("/Game/Airport/Current/TerminalEntry/S_TerminalLatch.S_TerminalLatch")));
    AssetsToLoad.Add(FSoftObjectPath(TEXT("/Game/Airport/Current/TerminalEntry/T_TerminalSteel_BaseColor.T_TerminalSteel_BaseColor")));

    TWeakObjectPtr<UAirportDoorInput> WeakSelf(this);
    PreloadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
        AssetsToLoad,
        FStreamableDelegate::CreateLambda([WeakSelf]()
        {
            UAirportDoorInput* Self = WeakSelf.Get();
            if (!Self) return;
            for (const TCHAR* Key : LedgerKeys)
            {
                const FString Path = FString::Printf(TEXT("/Game/AirportMenuUI/Ledger/%s.%s"), Key, Key);
                if (UTexture2D* Tex = Cast<UTexture2D>(FSoftObjectPath(Path).ResolveObject()))
                {
                    Self->CachedLedgerTextures.Add(Key, Tex);
                }
            }
            for (const TCHAR* Asset : OrderAssets)
            {
                const FString Path = FString::Printf(TEXT("/Game/Airport/Current/SearchFurniture/Orders/SM_Order%s.SM_Order%s"), Asset, Asset);
                if (UStaticMesh* Mesh = Cast<UStaticMesh>(FSoftObjectPath(Path).ResolveObject()))
                {
                    Self->CachedOrderMeshes.Add(Asset, Mesh);
                }
            }
            Self->CachedLatchSound = Cast<USoundBase>(
                FSoftObjectPath(TEXT("/Game/Airport/Current/TerminalEntry/S_TerminalLatch.S_TerminalLatch")).ResolveObject());
            if (!Self->LockerDoorTexture)
            {
                Self->LockerDoorTexture = Cast<UTexture2D>(
                    FSoftObjectPath(TEXT("/Game/Airport/Current/TerminalEntry/T_TerminalSteel_BaseColor.T_TerminalSteel_BaseColor")).ResolveObject());
            }
        }));
}

const FSlateBrush* UAirportDoorInput::GetLedgerBrush(const FString& Key)
{
    if (Key.IsEmpty())
    {
        return FCoreStyle::Get().GetBrush("NoBrush");
    }
    if (const TSharedPtr<FSlateBrush>* Existing = CachedLedgerBrushes.Find(Key))
    {
        return Existing->Get();
    }
    UTexture2D* Texture = nullptr;
    if (const TObjectPtr<UTexture2D>* Cached = CachedLedgerTextures.Find(Key))
    {
        Texture = Cached->Get();
    }
    if (!Texture)
    {
        const FString AssetPath = FString::Printf(TEXT("/Game/AirportMenuUI/Ledger/%s.%s"), *Key, *Key);
        Texture = LoadObject<UTexture2D>(nullptr, *AssetPath);
        if (Texture)
        {
            CachedLedgerTextures.Add(Key, Texture);
        }
    }
    if (!Texture)
    {
        return FCoreStyle::Get().GetBrush("NoBrush");
    }
    TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
    Brush->SetResourceObject(Texture);
    Brush->ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
    Brush->DrawAs = ESlateBrushDrawType::Image;
    CachedLedgerBrushes.Add(Key, Brush);
    return Brush.Get();
}

void UAirportDoorInput::ReleasePawn()
{
    if (ControlHints && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(ControlHints.ToSharedRef());
    ControlHints.Reset();
    CloseInventory();
    LeaveHiding(true);
    CancelEntrance();
    if (CarriedHazardBox.IsValid())
    {
        DropCarriedBox();
    }
    if (USpotLightComponent* Head = Headlamp.Get())
    {
        Head->DestroyComponent();
    }
    Headlamp.Reset();
    bHeadlampOn = false;
    if (auto* Needle = DetectorNeedle.Get()) Needle->DestroyComponent();
    if (auto* Light = FieldLamp.Get()) Light->DestroyComponent();
    if (auto* Tool = FieldView.Get()) Tool->DestroyComponent();
    DetectorNeedle.Reset();
    FieldMeshes.Reset();
    FieldSounds.Reset();
    if (UCharacterMovementComponent* Movement = PlayerMovement.Get())
    {
        Movement->MaxWalkSpeed = OriginalWalkSpeed;
        if (OriginalJumpZVelocity > 0.f)
        {
            Movement->JumpZVelocity = OriginalJumpZVelocity;
            Movement->AirControl = OriginalAirControl;
        }
    }
    if (UCameraComponent* Camera = PlayerCamera.Get())
    {
        Camera->SetRelativeLocation(BaseCameraRelativeLocation);
    }
    if (USpotLightComponent* Lamp = Flashlight.Get())
    {
        Lamp->DestroyComponent();
    }
    if (UPointLightComponent* Fill = FlashlightFill.Get())
    {
        Fill->DestroyComponent();
    }
    if (UPointLightComponent* Ambient = NightAmbientFill.Get())
    {
        Ambient->DestroyComponent();
    }
    if (UStaticMeshComponent* View = FlashlightView.Get())
    {
        View->DestroyComponent();
    }
    if (USkeletalMeshComponent* CharacterMesh = ReplacedFirstPersonMesh.Get())
    {
        CharacterMesh->SetHiddenInGame(false);
    }
    if (USkeletalMeshComponent* FPArms = HazmatFPArms.Get())
    {
        if (const AActor* ArmsOwner = FPArms->GetOwner())
        {
            if (USkeletalMeshComponent* FPLegs = ArmsOwner->FindComponentByTag<USkeletalMeshComponent>(TEXT("HazmatFPLegs")))
            {
                FPLegs->DestroyComponent();
            }
        }
        FPArms->DestroyComponent();
    }
    HazmatFPArms.Reset();
    LastFullBodyAnim.Reset();
    LastFPArmsAnim.Reset();
    Flashlight.Reset();
    FlashlightFill.Reset();
    NightAmbientFill.Reset();
    FlashlightView.Reset();
    FlashlightLens.Reset();
    FlashlightStatus.Reset();
    bFlashlightOn = true;
    PlayerInventory = nullptr;
    ActiveUMGHUD.Reset();
    PendingSwapSlotIndex = INDEX_NONE;
    HoveredSlotIndex = INDEX_NONE;
    DraggingSlotIndex = INDEX_NONE;
    GBinderPage = 0;
    bUsingMainSystemCharacter = false;
    FlashlightIntensityScale = 1.f;
    NightAmbientAlpha = 0.f;
    ReplacedFirstPersonMesh.Reset();
    PlayerMovement.Reset();
    PlayerCamera.Reset();
    BaseCameraRelativeLocation = FVector::ZeroVector;
    bHasLastPawnZ = false;
    CameraSmoothZOffset = 0.f;
    OriginalWalkSpeed = 0.f;
    OriginalJumpZVelocity = 0.f;
    OriginalAirControl = 0.f;
    LastPawn.Reset();
    FlashlightStepPhase = 0.f;
    FlashlightStride = 0.f;
}

void UAirportDoorInput::UnbindInput()
{
    ReleasePawn();
    if (EntrancePrompt && GEngine->GameViewport)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(EntrancePrompt.ToSharedRef());
    }
    EntrancePrompt.Reset();
    EntrancePromptText.Reset();
    PromptKeyText.Reset();
    PromptKeyCap.Reset();
    EntranceProgress.Reset();
    if (Controller.IsValid() && Input)
    {
        Controller->PopInputComponent(Input);
        Input->DestroyComponent();
    }
    Input = nullptr;
    Controller.Reset();
}

void UAirportDoorInput::RegisterDoor(AAirportDoor* Door)
{
    if (!Door->ActorHasTag(LockerDoorsTag)) InteractionDoors.AddUnique(Door);
}

void UAirportDoorInput::UnregisterDoor(AAirportDoor* Door)
{
    InteractionDoors.RemoveSwap(Door);
}

AAirportDoor* UAirportDoorInput::FindAimedDoor(const FVector& Start, const FVector& Direction, const APawn* Pawn) const
{
    float Nearest = UAirportGameConfig::Get()->DoorInteractionRange;
    AAirportDoor* Target = nullptr;
    for (const auto& WeakDoor : InteractionDoors)
    {
        AAirportDoor* Door = WeakDoor.Get();
        if (!Door) continue;
        const float Distance = Door->AimDistance(Start, Direction, UAirportGameConfig::Get()->DoorInteractionRange);
        if (Distance < Nearest)
        {
            Nearest = Distance;
            Target = Door;
        }
    }
    if (Target)
    {
        const FCollisionQueryParams Params(SCENE_QUERY_STAT(AirportDoorSight), true, Pawn);
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Direction * UAirportGameConfig::Get()->DoorInteractionRange,
            ECC_Visibility, Params) && Nearest >= Hit.Distance + 10.f)
        {
            return nullptr;
        }
    }
    return Target;
}

void UAirportDoorInput::Interact()
{
    if (DevMenuPanel || bMainSystemGameEnded || LockerTransition != ELockerTransition::None) return;
    if (ActiveSkillTask != ESkillCheckTaskType::None)
    {
        CancelSkillCheckTask(true);
        return;
    }
    if (InventoryPanel || bMainSystemGameEnded) return;
    if (!bHiding && CanReadOrder())
    {
        StartRecovery();
        if (RecoveryItems.Num() < 1) return;
        bOrderTaken = true;
        if (OrderSheet.IsValid()) OrderSheet->SetVisibility(false);
        ToggleInventory();
        return;
    }
    if (!bUsingMainSystemCharacter && !bHiding && !bEntranceFading && !bDeparted)
    {
        if (bOrderTaken && AtTrunk())
        {
            if (CarriedHazardBox.IsValid() && CarriedHazardBox->IsSealed())
            {
                const int32 SealedIdx = CarriedHazardBox->SealedRecoveryIndex;
                AActor* SheetOwner = OrderSheet.IsValid() ? OrderSheet->GetOwner() : nullptr;
                const FVector RestLoc = SheetOwner
                    ? SheetOwner->GetActorTransform().TransformPosition(FVector(-370.f, 0.f, 65.f))
                    : ComputeGroundDropLocation(70.f);
                const FRotator RestRot = SheetOwner ? SheetOwner->GetActorRotation() : FRotator::ZeroRotator;
                CarriedHazardBox->MarkDelivered(RestLoc, RestRot);
                CarriedHazardBox.Reset();
                if (RecoveryItems.IsValidIndex(SealedIdx))
                {
                    RecoveryItems[SealedIdx].State = ERecoveryState::Delivered;
                }
                for (auto& Item : RecoveryItems)
                {
                    if (Item.State == ERecoveryState::Held) Item.State = ERecoveryState::Delivered;
                }
                if (ALostAndFoundGameState* LOFGameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
                {
                    LOFGameState->RecordCursedItemRecovered();
                }
                UpdateFlashlightVisibility();
                SyncUMGHUD();
                bDeparted = RecoveryItems.IsValidIndex(0) && RecoveryItems[0].State == ERecoveryState::Delivered;
                if (bDeparted) FinishRun();
                return;
            }
            bool bDeliveredOptional = false;
            for (int32 Idx = 1; Idx < RecoveryItems.Num(); ++Idx)
            {
                if (RecoveryItems[Idx].State == ERecoveryState::Held)
                {
                    RecoveryItems[Idx].State = ERecoveryState::Delivered;
                    bDeliveredOptional = true;
                }
            }
            if (bDeliveredOptional)
            {
                return;
            }
            if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
            {
                if (Psych->GetTruckPurifierCharges() > 0 && (Psych->GetRadiation() > 5.f || Psych->GetSanity() < 95.f))
                {
                    Psych->UseTruckPlayerPurifier();
                    return;
                }
            }
        }
        if (bOrderTaken)
        {
            const int32 Item = AimedRecovery();
            if (Item != INDEX_NONE) { UseRecovery(Item); return; }

            const int32 TrapIdx = FindAimedDecoyTrap(Controller.Get(), GetWorld());
            if (TrapIdx != INDEX_NONE && GDecoyTraps.IsValidIndex(TrapIdx))
            {
                FDecoyTrap& Trap = GDecoyTraps[TrapIdx];
                Trap.bTriggered = true;
                if (AStaticMeshActor* TrapActor = Trap.Actor.Get())
                {
                    TrapActor->Destroy();
                }
                if (Trap.bIsHiddenBonus)
                {
                    GHiddenBonusCollected = true;
                    PlayFieldAction(2, FLinearColor(0.98f, 0.85f, 0.25f));
                    if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
                    {
                        Psych->GrantAnomalyGrace(5.0f);
                        Psych->NotifySkillCheckFeedback(true, true, FString());
                        AirportNotice::Show(this, 431, 3.5f, FColor(205, 197, 180), TEXT("의뢰서에 없는 물건을 챙겼다. 값은 따로 쳐 줄 것이다."));
                    }
                    return;
                }
                if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
                {
                    Psych->SufferShock(20.f, 12.f, FString());
                    AirportNotice::Show(this, 431, 3.5f, FColor(205, 197, 180), TEXT("손끝이 얼어붙는다. 의뢰품이 아니다."));
                    if (FMath::FRand() < UAirportGameConfig::Get()->DecoyTrapChokeChance)
                    {
                        CancelSkillCheckTask(false);
                        GChokeQTEActive = true;
                        GChokeElapsed = 0.f;
                        GChokeStruggle = 0.08f;
                        GChokeLiftZ = 0.f;
                        if (Controller.IsValid())
                        {
                            Controller->SetIgnoreMoveInput(true);
                            if (const APawn* P = Controller->GetPawn()) GChokeOriginLoc = P->GetActorLocation();
                        }
                        ShowChokeOverlay(GetSharedAirportMenuFont());
                    }
                    else
                    {
                        Psych->TriggerAnomaly(Psych->IsPowerGridOn() ? EAirportAnomalyType::LightFlicker : EAirportAnomalyType::DarkWhisper, false);
                    }
                }
                return;
            }
        }
        if (!CarriedHazardBox.IsValid())
        {
            const int32 GearIndex = FindAimedGearPickup();
            if (GearIndex != INDEX_NONE)
            {
                PickUpGear(GearIndex);
                return;
            }
            if (AHazardContainmentBox* AimedBox = FindAimedHazardBox())
            {
                PickUpHazardBox(AimedBox);
                return;
            }
        }
    }
    PromptCooldown = 0.f;
    APlayerController* Player = Controller.Get();
    if (!Player || !Player->GetPawn() || bEntranceFading)
    {
        return;
    }
    if (bHiding)
    {
        if (ActiveLockerDoors.IsValid()) BeginLockerExit();
        else LeaveHiding(false);
        return;
    }
    FVector Start;
    FRotator View;
    Player->GetPlayerViewPoint(Start, View);
    if (!bUsingMainSystemCharacter)
    {
        if (AActor* MainInteractable = FindAimedMainSystemInteractable(Start, View.Vector(), Player->GetPawn()))
        {
            if (Cast<APowerBreakerActor>(MainInteractable))
            {
                if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
                {
                    Psych->GrantAnomalyGrace(8.5f);
                }
            }
            ILostAndFoundInteractable::Execute_Interact(MainInteractable, Player->GetPawn());
            return;
        }
    }
    AAirportDoor* Target = FindAimedDoor(Start, View.Vector(), Player->GetPawn());
    const bool bStorage = Target && (Target->ActorHasTag(TEXT("SearchDrawer")) || Target->ActorHasTag(TEXT("SearchCabinet")));
    if (ACharacter* Character = Cast<ACharacter>(Player->GetPawn()))
    {
        if (Player->IsMoveInputIgnored()) return;
        if (!bStorage)
        if (auto Position = FindHidePosition(*Character, Start, View.Vector()))
        {
            if (CarriedHazardBox.IsValid())
            {
                DropCarriedBox();
            }
            if (Position->Doors) BeginLockerEntry(*Character, *Position);
            else EnterHiding(*Character, *Position);
            return;
        }
    }
    if (Target)
    {
        if (Target->bTransitionsBetweenSpaces)
        {
            if (Cast<ACharacter>(Player->GetPawn()) && HeldEntrance.Get() != Target)
            {
                HeldEntrance = Target;
                EntranceHold = 0.f;
            }
            return;
        }
        Target->Toggle(Start, View.Vector());
    }
}

void UAirportDoorInput::TickEntrance(APlayerController& Player, APawn* Pawn, float DeltaSeconds)
{
    ACharacter* Character = Cast<ACharacter>(Pawn);
    if (!Character)
    {
        return;
    }

    if (bEntranceFading)
    {
        EntranceFadeElapsed += DeltaSeconds;
        if (!bEntranceArrived && EntranceFadeElapsed >= EntranceFadeOut)
        {
            bEntranceArrived = true;
            Character->GetCharacterMovement()->StopMovementImmediately();
            Character->ConsumeMovementInputVector();
            if (Character->TeleportTo(EntranceDestination, EntranceFacing, false, false))
            {
                Player.SetControlRotation(EntranceFacing);
                if (bEntranceEnteringInterior && !bBuildingFlashlightSpawned)
                {
                    SpawnBuildingFlashlight(EntranceDestination, EntranceFacing);
                }
                if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
                {
                    Psych->SetPlayerInsideBuilding(bEntranceEnteringInterior, EntranceDestination, EntranceFacing);
                }
                UE_LOG(LogTemp, Display, TEXT("Airport terminal transition arrived at %s"),
                    *Character->GetActorLocation().ToCompactString());
            }
            if (Player.PlayerCameraManager)
            {
                Player.PlayerCameraManager->StartCameraFade(1.f, 0.f, EntranceFadeIn, FLinearColor::Black, false);
            }
            EntranceFadeElapsed = EntranceFadeOut;
        }
        if (bEntranceArrived && EntranceFadeElapsed >= EntranceFadeOut + EntranceFadeIn)
        {
            CancelEntrance();
        }
        return;
    }

    if (Player.IsMoveInputIgnored())
    {
        CancelEntrance();
        return;
    }
    PromptCooldown -= DeltaSeconds;
    if (PromptCooldown > 0.f && !HeldEntrance.IsValid()) return;
    PromptCooldown = .075f;
    FVector Start;
    FRotator View;
    Player.GetPlayerViewPoint(Start, View);
    if (!bUsingMainSystemCharacter)
    {
        if (AActor* MainInteractable = FindAimedMainSystemInteractable(Start, View.Vector(), Pawn))
        {
            HeldEntrance.Reset();
            EntranceHold = 0.f;
            FString PromptStr = ILostAndFoundInteractable::Execute_GetInteractionPrompt(MainInteractable, Pawn).ToString();
            if (PromptStr.StartsWith(TEXT("E:")))
            {
                PromptStr = PromptStr.RightChop(2).TrimStart();
            }
            const FString Formatted = FString::Printf(TEXT("[F]  %s"), *PromptStr);
            SetInteractionPrompt(*Formatted);
            return;
        }
    }
    AAirportDoor* Portal = FindAimedDoor(Start, View.Vector(), Pawn);
    const bool bDrawer = Portal && Portal->ActorHasTag(TEXT("SearchDrawer"));
    const bool bCabinet = Portal && Portal->ActorHasTag(TEXT("SearchCabinet"));
    const auto Position = bDrawer || bCabinet ? TOptional<FHidePosition>() : FindHidePosition(*Character, Start, View.Vector());
    if (Position) Portal = nullptr;
    if (!Portal || !Portal->bTransitionsBetweenSpaces)
    {
        HeldEntrance.Reset();
        EntranceHold = 0.f;
        if (Position) SetInteractionPrompt(Position->bLocker ? TEXT("[F]  안에 숨기") : TEXT("[F]  아래에 숨기"));
        else if (bDrawer) SetInteractionPrompt(Portal->IsOpening() ? TEXT("[F]  서랍 닫기") : TEXT("[F]  서랍 열기"));
        else if (bCabinet) SetInteractionPrompt(Portal->IsOpening() ? TEXT("[F]  캐비닛 닫기") : TEXT("[F]  캐비닛 열기"));
        else if (Portal) SetInteractionPrompt(Portal->IsOpening() ? TEXT("[F]  문 닫기") : TEXT("[F]  문 열기"));
        else SetInteractionPrompt();
        return;
    }

    const bool bEntering = Portal->IsExteriorSide(Character->GetActorLocation());
    if (HeldEntrance.Get() == Portal && Player.IsInputKeyDown(EKeys::F))
    {
        EntranceHold += DeltaSeconds;
    }
    else
    {
        HeldEntrance.Reset();
        EntranceHold = 0.f;
    }
    SetInteractionPrompt(bEntering ? TEXT("[F 길게]  들어가기") : TEXT("[F 길게]  나가기"));
    if (EntranceHold < EntranceHoldDuration)
    {
        return;
    }

    EntranceDestination = bEntering ? Portal->InteriorArrival : Portal->ExteriorArrival;
    bEntranceEnteringInterior = bEntering;
    const FVector AlongPortal = Portal->InteriorArrival - Portal->ExteriorArrival;
    EntranceFacing = (bEntering ? AlongPortal : -AlongPortal).Rotation();
    EntranceFacing.Pitch = 0.f;
    bEntranceFading = true;
    bEntranceArrived = false;
    EntranceFadeElapsed = 0.f;
    Player.SetIgnoreMoveInput(true);
    Player.SetIgnoreLookInput(true);
    Character->GetCharacterMovement()->StopMovementImmediately();
    SetInteractionPrompt();
    if (Player.PlayerCameraManager)
    {
        Player.PlayerCameraManager->StartCameraFade(0.f, 1.f, EntranceFadeOut, FLinearColor::Black, false, true);
    }
    USoundBase* Latch = CachedLatchSound.Get();
    if (!Latch)
    {
        Latch = LoadObject<USoundBase>(nullptr,
            TEXT("/Game/Airport/Current/TerminalEntry/S_TerminalLatch.S_TerminalLatch"));
        CachedLatchSound = Latch;
    }
    if (Latch)
    {
        UGameplayStatics::PlaySound2D(this, Latch, .48f);
    }
}

void UAirportDoorInput::SetInteractionPrompt(const TCHAR* Label)
{
    if (!EntrancePrompt && Label && GEngine->GameViewport)
    {
        const TSharedRef<const FCompositeFont>& Font = GetSharedAirportMenuFont();
        TWeakObjectPtr<UAirportDoorInput> WeakSelf(this);
        LastPromptLabel.Reset();
        EntrancePrompt = SNew(SOverlay)
            + SOverlay::Slot().HAlign(HAlign_Center)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().FillHeight(TAttribute<float>::CreateLambda([WeakSelf] { return WeakSelf.IsValid() && WeakSelf->bHiding ? .93f : .57f; }))[SNew(SSpacer)]
                + SVerticalBox::Slot().AutoHeight()
                [
                SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                    .Padding(FMargin(12, 8)).BorderBackgroundColor(FLinearColor(.012f, .018f, .019f, 1.f))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                        [
                            SAssignNew(PromptKeyCap, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                            .BorderBackgroundColor(FLinearColor(.91f,.64f,.27f)).Padding(FMargin(8,2))
                            [SAssignNew(PromptKeyText, STextBlock).Font(FSlateFontInfo(Font,16))
                                .ColorAndOpacity(FLinearColor(.016f,.019f,.018f))]
                        ]
                        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(9,0,2,0)
                        [
                            SAssignNew(EntrancePromptText, STextBlock).Font(FSlateFontInfo(Font,17))
                            .ColorAndOpacity(FLinearColor(.97f,.96f,.90f))
                        ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
                    [
                        SNew(SBox).HeightOverride(3.f)[SAssignNew(EntranceProgress, SProgressBar).Percent(0.f)
                        .FillColorAndOpacity(FLinearColor(.92f, .64f, .27f))]
                    ]
                ]
                ]
                + SVerticalBox::Slot().FillHeight(TAttribute<float>::CreateLambda([WeakSelf] { return WeakSelf.IsValid() && WeakSelf->bHiding ? .07f : .43f; }))[SNew(SSpacer)]
            ];
        GEngine->GameViewport->AddViewportWidgetContent(EntrancePrompt.ToSharedRef(), 11);
    }
    if (EntrancePrompt)
    {
        EntrancePrompt->SetVisibility(Label ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
        if (Label)
        {
            if (LastPromptLabel != Label)
            {
                LastPromptLabel = Label;
                int32 EndKey = INDEX_NONE;
                const bool bHasKey = LastPromptLabel.StartsWith(TEXT("[")) && LastPromptLabel.FindChar(']', EndKey);
                PromptKeyCap->SetVisibility(bHasKey ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
                if (bHasKey) PromptKeyText->SetText(FText::FromString(LastPromptLabel.Mid(1, EndKey - 1)));
                EntrancePromptText->SetText(FText::FromString(bHasKey ? LastPromptLabel.Mid(EndKey + 1).TrimStart() : LastPromptLabel));
            }
            const float Progress = FMath::Clamp(EntranceHold / EntranceHoldDuration, 0.f, 1.f);
            EntranceProgress->SetPercent(Progress);
            EntranceProgress->SetVisibility(Progress > 0.f ? EVisibility::HitTestInvisible : EVisibility::Hidden);
        }
    }
}

void UAirportDoorInput::CancelEntrance()
{
    if (bEntranceFading && Controller.IsValid())
    {
        Controller->SetIgnoreMoveInput(false);
        Controller->SetIgnoreLookInput(false);
        if (!bEntranceArrived && Controller->PlayerCameraManager)
        {
            Controller->PlayerCameraManager->StopCameraFade();
        }
    }
    HeldEntrance.Reset();
    EntranceHold = 0.f;
    EntranceFadeElapsed = 0.f;
    bEntranceFading = false;
    bEntranceArrived = false;
    SetInteractionPrompt();
}


bool UAirportDoorInput::CanReadOrder() const
{
    if (bUsingMainSystemCharacter || bMainSystemGameEnded || bOrderTaken || !OrderSheet.IsValid() || !Controller.IsValid() ||
        !Cast<ACharacter>(Controller->GetPawn()) || bEntranceFading) return false;
    FVector Eye;
    FRotator View;
    Controller->GetPlayerViewPoint(Eye, View);
    const FVector Target = OrderSheet->GetComponentLocation();
    const FVector Offset = Target - Eye;
    if (Offset.SizeSquared() > FMath::Square(260.f) ||
        FVector::DotProduct(Offset.GetSafeNormal(), View.Vector()) < .90) return false;
    FHitResult Hit;
    FCollisionQueryParams Query(NAME_None, false, Controller->GetPawn());
    if (AActor* SheetOwner = OrderSheet->GetOwner())
    {
        Query.AddIgnoredActor(SheetOwner);
    }
    return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Target, ECC_Visibility, Query);
}

void UAirportDoorInput::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    const TArray<FString> Names = {TEXT("parts_case"), TEXT("oil_can"), TEXT("cable"), TEXT("rag"),
        TEXT("wrench"), TEXT("screwdriver"), TEXT("tape"), TEXT("file_bundle"), TEXT("paperwork"),
        TEXT("radio"), TEXT("small_carton"), TEXT("pencil")};
    const TArray<int32> Maintenance = {0, 1, 2, 3, 4, 5, 6, 9, 10};
    const TArray<int32> Staff = {2, 3, 6, 7, 8, 9, 10, 11};
    TArray<UStaticMesh*> Meshes;
    TSet<uint32> UsedSets;
    FRandomStream Random;
    Random.GenerateNewSeed();
    for (TActorIterator<AStaticMeshActor> It(&InWorld); It; ++It)
    {
        AStaticMeshActor* Cabinet = *It;
        if (!Cabinet->ActorHasTag(TEXT("SearchClutter"))) continue;
        UStaticMeshComponent* Original = Cabinet->GetStaticMeshComponent();
        const FString Layout = GetNameSafe(Original->GetStaticMesh());
        const bool bTall = Layout.StartsWith(TEXT("SM_LockerClutter_Vent"));
        if (!bTall && !Layout.StartsWith(TEXT("SM_LockerClutter_Staff")) && Layout != TEXT("SM_LockerClutter_D14")) continue;
        if (Meshes.IsEmpty())
        {
            for (const FString& Name : Names)
            {
                const FString Path = TEXT("/Game/Airport/Current/SearchFurniture/IndividualProps/SM_Prop_") + Name;
                UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
                if (!ensure(Mesh)) return;
                Meshes.Add(Mesh);
            }
        }
        const FVector Origin = Cabinet->GetActorLocation();
        const bool bReserveFloor = Origin.Equals(FVector(2249.1, 77.14, 8.72), 1);
        const bool bReserveShelf = Origin.Equals(FVector(34.83, 1712, 8.72), 1);
        const double Shelf = bTall ? 174.1 : 130.67;
        TArray<FVector> Slots = {FVector(-9, -8, 0), FVector(9, 8, 0), FVector(0, 0, Shelf)};
        if (bReserveFloor || bReserveShelf)
        {
            const double Z = bReserveFloor ? Shelf : 0;
            Slots = {FVector(-9, -8, Z), FVector(9, 8, Z)};
        }
        const TArray<int32>& Pool = bTall ? Maintenance : Staff;
        TArray<int32> Picks;
        uint32 Mask = 0;
        for (int32 Attempt = 0; Attempt < 128; ++Attempt)
        {
            TArray<int32> Candidates = Pool;
            Picks.Reset();
            Mask = 0;
            for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
            {
                const int32 Index = Random.RandRange(0, Candidates.Num() - 1);
                Picks.Add(Candidates[Index]);
                Mask |= 1u << Candidates[Index];
                Candidates.RemoveAtSwap(Index);
            }
            if (!UsedSets.Contains(Mask)) break;
        }
        UsedSets.Add(Mask);
        Original->SetVisibility(false);
        for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
        {
            UStaticMeshComponent* Prop = NewObject<UStaticMeshComponent>(Cabinet);
            Prop->SetupAttachment(Original);
            Prop->SetMobility(EComponentMobility::Movable);
            Prop->SetStaticMesh(Meshes[Picks[Slot]]);
            Prop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Prop->SetCanEverAffectNavigation(false);
            Prop->SetRelativeLocation(Slots[Slot]);
            Prop->SetRelativeRotation(FRotator(0, Random.FRandRange(-6, 6), 0));
            Cabinet->AddInstanceComponent(Prop);
            Prop->RegisterComponent();
        }
    }
}

void UAirportDoorInput::StartRecovery()
{
    ClearDecoyTraps();
    const bool Book = FMath::RandBool();
    const bool Swap = FMath::RandBool();

    const TCHAR* RealAsset = Book ? TEXT("Book") : TEXT("Figure");
    const TCHAR* FakeAsset = Book ? TEXT("Figure") : TEXT("Book");
    const TCHAR* RealName = Book ? TEXT("낡은 책") : TEXT("청동 조각상");
    const TCHAR* FakeName = Book ? TEXT("청동 조각상") : TEXT("낡은 책");
    const TCHAR* RealClue = Book
        ? TEXT("녹색 표지 사이로 붉은 책갈피가 보인다.")
        : TEXT("검은 받침 위에 선 작은 청동 인물상.");

    auto LoadOrderMesh = [&](const TCHAR* AssetKey) -> UStaticMesh*
    {
        if (const TObjectPtr<UStaticMesh>* Cached = CachedOrderMeshes.Find(AssetKey))
        {
            return Cached->Get();
        }
        const FString Path = FString::Printf(TEXT("/Game/Airport/Current/SearchFurniture/Orders/SM_Order%s"), AssetKey);
        UStaticMesh* Loaded = LoadObject<UStaticMesh>(nullptr, *Path);
        if (Loaded) CachedOrderMeshes.Add(AssetKey, Loaded);
        return Loaded;
    };

    TArray<AAirportDoor*> Cabinets;
    TArray<AAirportDoor*> Drawers;
    for (const TWeakObjectPtr<AAirportDoor>& Weak : InteractionDoors)
    {
        AAirportDoor* Candidate = Weak.Get();
        if (!Candidate || Candidate->Leaves.IsEmpty() || IsStorageInUse(Candidate)) continue;
        if (Candidate->ActorHasTag(TEXT("SearchCabinet")))
        {
            Cabinets.Add(Candidate);
        }
        else if (Candidate->ActorHasTag(TEXT("SearchDrawer")))
        {
            Drawers.Add(Candidate);
        }
    }

    auto ShuffleDoors = [](TArray<AAirportDoor*>& Arr)
    {
        for (int32 i = Arr.Num() - 1; i > 0; --i)
        {
            const int32 j = FMath::RandRange(0, i);
            if (i != j) Arr.Swap(i, j);
        }
    };
    ShuffleDoors(Cabinets);
    ShuffleDoors(Drawers);

    TArray<AAirportDoor*> AllContainers;
    AllContainers.Append(Cabinets);
    AllContainers.Append(Drawers);

    auto SpawnInContainer = [&](AAirportDoor* Door, const TCHAR* AssetKey, bool bIsDrawer) -> AStaticMeshActor*
    {
        if (!Door || !GetWorld() || Door->Leaves.IsEmpty()) return nullptr;
        UStaticMesh* Mesh = LoadOrderMesh(AssetKey);
        if (!Mesh) return nullptr;

        const FAirportDoorLeaf& Leaf = Door->Leaves[0];
        FVector SpawnLoc;
        if (!FindStorageSpot(*Door, SpawnLoc)) return nullptr;

        AStaticMeshActor* Actor = GetWorld()->SpawnActor<AStaticMeshActor>(SpawnLoc, FRotator::ZeroRotator);
        if (!Actor) return nullptr;
        UStaticMeshComponent* Comp = Actor->GetStaticMeshComponent();
        if (!Comp) { Actor->Destroy(); return nullptr; }
        Comp->SetMobility(EComponentMobility::Movable);
        Comp->SetStaticMesh(Mesh);
        AirportStorage::Seat(*Actor, *Door);
        Actor->SetActorEnableCollision(false);
        if (bIsDrawer && Leaf.Pieces.IsValidIndex(0) && IsValid(Leaf.Pieces[0]))
        {
            Actor->AttachToActor(Leaf.Pieces[0], FAttachmentTransformRules::KeepWorldTransform);
        }
        return Actor;
    };

    TSet<AAirportDoor*> UsedDoors;
    auto PickUnused = [&](TArray<AAirportDoor*>& Primary, TArray<AAirportDoor*>& Fallback, bool& bOutIsDrawer) -> AAirportDoor*
    {
        for (AAirportDoor* D : Primary)
        {
            if (D && !UsedDoors.Contains(D))
            {
                UsedDoors.Add(D);
                bOutIsDrawer = D->ActorHasTag(TEXT("SearchDrawer"));
                return D;
            }
        }
        for (AAirportDoor* D : Fallback)
        {
            if (D && !UsedDoors.Contains(D))
            {
                UsedDoors.Add(D);
                bOutIsDrawer = D->ActorHasTag(TEXT("SearchDrawer"));
                return D;
            }
        }
        return nullptr;
    };

    {
        bool bIsDrawer = false;
        if (AAirportDoor* Door = PickUnused(Cabinets, Drawers, bIsDrawer))
        {
            if (AStaticMeshActor* Actor = SpawnInContainer(Door, RealAsset, bIsDrawer))
            {
                RecoveryItems.Add({ RealName, RealClue, Actor, Door });
            }
        }
    }
    const TCHAR* SecAssets[2] = { Swap ? TEXT("Badge") : TEXT("Tag"), Swap ? TEXT("Tag") : TEXT("Badge") };
    const TCHAR* SecNames[2] = { Swap ? TEXT("직원증") : TEXT("수하물표"), Swap ? TEXT("수하물표") : TEXT("직원증") };
    for (int32 s = 0; s < FMath::Clamp(UAirportGameConfig::Get()->SecondaryItemSpawnCount, 0, 2); ++s)
    {
        bool bIsDrawer = true;
        if (AAirportDoor* Door = PickUnused(Drawers, Cabinets, bIsDrawer))
        {
            if (AStaticMeshActor* Actor = SpawnInContainer(Door, SecAssets[s], bIsDrawer))
            {
                RecoveryItems.Add({ SecNames[s], TEXT(""), Actor, Door });
            }
        }
    }

    const int32 TotalTrapSpawns = UAirportGameConfig::Get()->DecoyTrapSpawnCount + (bEnableHiddenBonusRelic ? 1 : 0);
    for (int32 d = 0; d < TotalTrapSpawns; ++d)
    {
        bool bIsDrawer = false;
        AAirportDoor* Door = PickUnused(Cabinets, Drawers, bIsDrawer);
        if (!Door) break;
        const bool bHidden = bEnableHiddenBonusRelic && (d == TotalTrapSpawns - 1);
        const bool bWrong = (d == 0);
        const TCHAR* TrapAsset = bHidden ? FakeAsset : (bWrong ? FakeAsset : RealAsset);
        const TCHAR* TrapName = bHidden ? TEXT("미등록 변칙 유물") : (bWrong ? FakeName : RealName);
        if (AStaticMeshActor* Actor = SpawnInContainer(Door, TrapAsset, bIsDrawer))
        {
            GDecoyTraps.Add({ TrapName, bWrong, bHidden, false, false, Actor, Door });
        }
    }

    if (RecoveryItems.Num() < 1)
    {
        for (auto& Item : RecoveryItems) if (Item.Actor.IsValid()) Item.Actor->Destroy();
        RecoveryItems.Reset();
    }
}

int32 UAirportDoorInput::AimedRecovery() const
{
    if (!Controller.IsValid() || bEntranceFading) return INDEX_NONE;
    FVector Eye; FRotator View; Controller->GetPlayerViewPoint(Eye,View);
    for (int32 I=0; I<RecoveryItems.Num(); ++I)
    {
        const auto& Item=RecoveryItems[I];
        if (Item.State!=ERecoveryState::Missing || !Item.Actor.IsValid() ||
            !Item.Container.IsValid() || !Item.Container->IsOpening()) continue;
        const FVector Target=Item.Actor->GetComponentsBoundingBox(true).GetCenter();
        const FVector Delta=Target-Eye;
        if (Delta.SizeSquared()>FMath::Square(190.f) || FVector::DotProduct(Delta.GetSafeNormal(),View.Vector())<.994) continue;
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit,Eye,Target,ECC_Visibility,
            FCollisionQueryParams(NAME_None,true,Controller->GetPawn())) && Hit.Distance+2<Delta.Size()) continue;
        return I;
    }
    return INDEX_NONE;
}

bool UAirportDoorInput::AtTrunk() const
{
    if (!OrderSheet.IsValid() || !Controller.IsValid() || !Controller->GetPawn() || bEntranceFading) return false;
    AActor* SheetOwner = OrderSheet->GetOwner();
    if (!SheetOwner) return false;
    const FVector Rear=SheetOwner->GetActorTransform().TransformPosition(FVector(-367,0,0));
    FVector Eye; FRotator View; Controller->GetPlayerViewPoint(Eye,View);
    return FVector::DistSquared(Eye,Rear)<FMath::Square(300.f) &&
        FVector::DotProduct((Rear-Eye).GetSafeNormal(),View.Vector())>.70;
}

FString UAirportDoorInput::RecoveryLine(int32 I) const
{
    if (!RecoveryItems.IsValidIndex(I)) return {};
    const auto& Item=RecoveryItems[I];
    const TCHAR* State=Item.State==ERecoveryState::Delivered?TEXT("인계 완료"):
        Item.State==ERecoveryState::Held?TEXT("소지 중"):TEXT("미회수");
    return FString::Printf(TEXT("%s   %s   ·   %s"),I==0?TEXT("필수"):TEXT("선택"),*Item.Name,State);
}

FString UAirportDoorInput::RecoveryPrompt() const
{
    if (bUsingMainSystemCharacter || bMainSystemGameEnded || !bOrderTaken || bDeparted || RecoveryItems.IsEmpty()) return {};
    if (AtTrunk())
    {
        if (CarriedHazardBox.IsValid() && CarriedHazardBox->IsSealed())
        {
            return TEXT("[F]  봉인 박스 인계 후 철수");
        }
        for (int32 Idx = 1; Idx < RecoveryItems.Num(); ++Idx)
        {
            if (RecoveryItems[Idx].State == ERecoveryState::Held) return TEXT("[F]  추가 회수품 인계");
        }
        if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
        {
            if (Psych->GetTruckPurifierCharges() > 0 && (Psych->GetRadiation() > 5.f || Psych->GetSanity() < 95.f))
            {
                return FString::Printf(TEXT("[F]  트럭 정화 장치 사용 (잔여 %d회)"), Psych->GetTruckPurifierCharges());
            }
        }
        return {};
    }
    const int32 I=AimedRecovery();
    if (I==INDEX_NONE)
    {
        const int32 TrapIdx = FindAimedDecoyTrap(Controller.Get(), GetWorld());
        if (TrapIdx != INDEX_NONE && GDecoyTraps.IsValidIndex(TrapIdx))
        {
            const FDecoyTrap& Trap = GDecoyTraps[TrapIdx];
            if (Trap.bRevealed)
            {
                return Trap.bIsHiddenBonus
                    ? TEXT("[F]  의뢰서에 없는 유물 챙기기")
                    : TEXT("손대지 않는 편이 좋겠다");
            }
            return IsDetectorEquipped()
                ? FString::Printf(TEXT("[좌클릭 길게]  정밀 검사   |   [F] %s 회수"), *Trap.Name)
                : FString::Printf(TEXT("[F]  %s 회수"), *Trap.Name);
        }
        return {};
    }
    if (I>0) return FString::Printf(TEXT("[F]  %s 챙기기"),*RecoveryItems[I].Name);
    if (!bInspected)
    {
        if (CarriedHazardBox.IsValid()) return TEXT("[G]  봉인 박스를 내려놓고 검사기 사용");
        return IsDetectorEquipped() ? TEXT("[좌클릭 길게]  저주 정밀 검사") : TEXT("검사기가 필요하다");
    }
    if (!bPurified)
    {
        if (CarriedHazardBox.IsValid()) return TEXT("[G]  봉인 박스를 내려놓고 정화 도구 사용");
        return IsPurifierEquipped() ? TEXT("[좌클릭]  저주 정화") : TEXT("정화 도구가 필요하다");
    }
    if (CarriedHazardBox.IsValid())
    {
        return CarriedHazardBox->IsSealed()
            ? TEXT("봉인 박스가 이미 가득 찼습니다")
            : TEXT("[F]  Hazard 봉인 박스에 담기");
    }
    return TEXT("맨손으로는 옮길 수 없다. 봉인 박스는 트럭에 있다");
}

void UAirportDoorInput::InspectRecovery()
{
    if (bUsingMainSystemCharacter || InventoryPanel || bHiding || CarriedHazardBox.IsValid() || !IsDetectorEquipped() || FieldPulse > 0.f) return;

    const int32 TrapIdx = FindAimedDecoyTrap(Controller.Get(), GetWorld());
    if (TrapIdx != INDEX_NONE && GDecoyTraps.IsValidIndex(TrapIdx))
    {
        GDecoyTraps[TrapIdx].bRevealed = true;
        if (GDecoyTraps[TrapIdx].bIsHiddenBonus)
        {
            PlayFieldAction(1, FLinearColor(0.98f, 0.85f, 0.28f));
            AirportNotice::Show(this, 412, 4.0f, FColor(205, 197, 180),
                TEXT("바늘이 느리게 흔들린다. 의뢰서에는 없지만 값나가 보인다."));
        }
        else
        {
            PlayFieldAction(0, FLinearColor(0.92f, 0.18f, 0.55f));
            AirportNotice::Show(this, 412, 4.0f, FColor(205, 197, 180),
                TEXT("바늘이 거꾸로 떤다. 의뢰서의 물건이 아니다."));
        }
        return;
    }

    const bool bDetected = AimedRecovery() == 0 && !bPurified;
    if (bDetected)
    {
        bInspected = true;
        AirportNotice::Show(this, 412, 3.5f, FColor(205, 197, 180),
            TEXT("바늘이 끝까지 치솟는다. 의뢰서에 적힌 그 물건이다."));
    }
    PlayFieldAction(bDetected ? 1 : 0, bDetected ? FLinearColor(1,.26,.04) : FLinearColor(.12,.55,.48));
}

void UAirportDoorInput::UseEquippedTool()
{
    if (bUsingMainSystemCharacter || bMainSystemGameEnded || InventoryPanel || bHiding || CarriedHazardBox.IsValid()) return;
    if (DevMenuPanel || bEntranceFading || GChokeQTEActive || ActiveSkillTask != ESkillCheckTaskType::None
        || !Controller.IsValid() || Controller->bShowMouseCursor) return;
    if (IsFlashlightEquipped())
    {
        ToggleFlashlight();
        return;
    }
    if (IsDetectorEquipped()) return;
    if (IsPurifierEquipped())
    {
        if (AimedRecovery() == 0 && bInspected && !bPurified)
        {
            UseRecovery(0);
            return;
        }
        if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
        {
            if (Psych->CalmActiveAnomalyWithPurifier())
            {
                PlayFieldAction(2, FLinearColor(.18f, .85f, .72f));
            }
        }
        return;
    }
    if (IsMedicineEquipped() && PlayerInventory)
    {
        if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
        {
            const int32 SlotIdx = PlayerInventory->GetEquippedSlotIndex();
            if (SlotIdx != INDEX_NONE && Psych->UsePsychMedicine())
            {
                PlayerInventory->RemoveItemFromSlot(SlotIdx, 1);
                RefreshEquippedVisuals();
                SyncUMGHUD();
            }
        }
        return;
    }
    if (GetEquippedItemId() == TEXT("RadDeconKit") && PlayerInventory)
    {
        if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
        {
            const int32 SlotIdx = PlayerInventory->GetEquippedSlotIndex();
            if (SlotIdx != INDEX_NONE && Psych->UseRadDeconKit())
            {
                PlayerInventory->RemoveItemFromSlot(SlotIdx, 1);
                RefreshEquippedVisuals();
                SyncUMGHUD();
            }
        }
        return;
    }
    if (GetEquippedItemId() == TEXT("HazmatSuit") && PlayerInventory)
    {
        if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
        {
            const int32 SlotIdx = PlayerInventory->GetEquippedSlotIndex();
            if (SlotIdx != INDEX_NONE && !Psych->IsWearingHazmatSuit())
            {
                Psych->ToggleHazmatSuit();
                PlayerInventory->RemoveItemFromSlot(SlotIdx, 1);
                RefreshEquippedVisuals();
                SyncUMGHUD();
            }
            else
            {
                Psych->ToggleHazmatSuit();
            }
        }
        return;
    }
}

void UAirportDoorInput::ToggleWristwatch()
{
    if (bUsingMainSystemCharacter || bMainSystemGameEnded || InventoryPanel) return;
    if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
    {
        Psych->ToggleWristwatch();
    }
}

void UAirportDoorInput::DebugTriggerDarkWhisper()
{
    if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
    {
        Psych->TriggerAnomaly(EAirportAnomalyType::DarkWhisper, true);
    }
}

void UAirportDoorInput::DebugTriggerDarkDoorSlam()
{
    if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
    {
        Psych->TriggerAnomaly(EAirportAnomalyType::DarkDoorSlam, true);
    }
}

void UAirportDoorInput::DebugTriggerLightFlicker()
{
    if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
    {
        Psych->TriggerAnomaly(EAirportAnomalyType::LightFlicker, true);
    }
}

void UAirportDoorInput::DebugTriggerLightBroadcast()
{
    if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
    {
        Psych->TriggerAnomaly(EAirportAnomalyType::LightBroadcast, true);
    }
}

void UAirportDoorInput::DebugApplyStress()
{
    if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
    {
        const bool bShift = Controller.IsValid() && (Controller->IsInputKeyDown(EKeys::LeftShift) || Controller->IsInputKeyDown(EKeys::RightShift));
        if (bShift)
        {
            Psych->ApplyDebugStress();
        }
        else
        {
            Psych->TriggerEnding(EPsychologicalEndingType::MadnessBleeding);
        }
    }
}

float UAirportDoorInput::UpdateDetectorNeedle(float DeltaSeconds)
{
    UStaticMeshComponent* Needle = DetectorNeedle.Get();
    if (!Needle) return 0.f;

    float Signal = 0.f;
    float DesiredYaw = DetectorNeedleRest;
    const bool bActivelyScanning = GDetectorHoldAlpha > 0.15f;

    if (bActivelyScanning && !bHiding && !bEntranceFading && Controller.IsValid())
    {
        if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
        {
            if (Psych->IsPlayerInsideBuilding() && !Psych->IsEndingActive())
            {
                GDetectorProvocation = FMath::Min(1.f, GDetectorProvocation + DeltaSeconds * 0.11f);
                if (GDetectorProvocation >= GDetectorWarnThreshold && !GDetectorProvWarned)
                {
                    GDetectorProvWarned = true;
                    if (FMath::FRand() < 0.72f)
                    {
                        AirportNotice::Show(this, 413, 2.6f, FColor(205, 197, 180),
                            TEXT("검사기 소리에 맞춰, 어딘가에서 무언가 움직인다."));
                    }
                }
                GDetectorProvRollTimer -= DeltaSeconds;
                if (GDetectorProvocation > 0.24f && GDetectorProvRollTimer <= 0.f)
                {
                    GDetectorProvRollTimer = FMath::FRandRange(0.55f, 0.95f);
                    const float TriggerChance = FMath::Square(GDetectorProvocation) * 0.26f;
                    if (FMath::FRand() < TriggerChance)
                    {
                        GDetectorProvocation = 0.f;
                        GDetectorProvWarned = false;
                        GDetectorWarnThreshold = FMath::FRandRange(0.26f, 0.62f);
                        const float Roll = FMath::FRand();
                        if (Roll < 0.40f)
                        {
                            if (UAirportAtmosphere* Atmosphere = GetWorld()->GetSubsystem<UAirportAtmosphere>())
                                Atmosphere->PlayOmen(UAirportAtmosphere::EOmen::Breath);
                        }
                        else if (!bAllowChokeOnDetectorProv || Roll < 0.80f)
                        {
                            Psych->TriggerAnomaly(
                                Psych->IsPowerGridOn()
                                    ? (FMath::RandBool() ? EAirportAnomalyType::LightBroadcast : EAirportAnomalyType::LightFlicker)
                                    : (FMath::RandBool() ? EAirportAnomalyType::DarkWhisper : EAirportAnomalyType::DarkDoorSlam),
                                false);
                        }
                        else
                        {
                            GChokeQTEActive = true;
                            GChokeElapsed = 0.f;
                            GChokeStruggle = 0.08f;
                            GChokeLiftZ = 0.f;
                            Controller->SetIgnoreMoveInput(true);
                            if (const APawn* P = Controller->GetPawn()) GChokeOriginLoc = P->GetActorLocation();
                            ShowChokeOverlay(GetSharedAirportMenuFont());
                        }
                        return 0.f;
                    }
                }
            }
        }

        if (!RecoveryItems.IsValidIndex(0))
        {
            const float Time = GetWorld()->GetTimeSeconds();
            DesiredYaw = -46.f + FMath::Sin(Time * 11.f) * 5.f;
            Signal = 0.08f;
            AirportNotice::Show(this, 411, 2.0f, FColor(205, 197, 180),
                TEXT("바늘이 갈피를 못 잡는다. 트럭 옆 서류판부터 봐야 한다."));
        }
        else
        {
            FVector Eye;
            FRotator Aim;
            Controller->GetPlayerViewPoint(Eye, Aim);

            constexpr float ProximityMaxDist = 1150.f;
            float BestSignal = 0.f;
            int32 NearestKind = 0; // 0 = Real, 1 = Decoy Trap, 2 = Hidden Bonus Relic

            const FRecoveryItem& RealItem = RecoveryItems[0];
            if (!bPurified)
            {
                if (const AStaticMeshActor* RealTarget = RealItem.Actor.Get(); RealTarget && RealItem.State == ERecoveryState::Missing)
                {
                    const float Dist = FVector::Dist(RealTarget->GetActorLocation(), Eye);
                    if (Dist < ProximityMaxDist)
                    {
                        BestSignal = FMath::GetMappedRangeValueClamped(FVector2D(ProximityMaxDist, 160.f), FVector2D(0.12f, 1.f), Dist);
                        NearestKind = 0;
                    }
                }
            }
            for (const FDecoyTrap& Trap : GDecoyTraps)
            {
                if (Trap.bTriggered || !Trap.Actor.IsValid()) continue;
                const float Dist = FVector::Dist(Trap.Actor->GetActorLocation(), Eye);
                if (Dist < ProximityMaxDist)
                {
                    const float DecoySig = FMath::GetMappedRangeValueClamped(FVector2D(ProximityMaxDist, 160.f), FVector2D(0.12f, 0.92f), Dist);
                    if (DecoySig > BestSignal)
                    {
                        BestSignal = DecoySig;
                        NearestKind = Trap.bIsHiddenBonus ? 2 : 1;
                    }
                }
            }

            const float Time = GetWorld()->GetTimeSeconds();
            if (BestSignal > 0.01f)
            {
                Signal = BestSignal;
                if (NearestKind == 1)
                {
                    const float Stutter = FMath::Sin(Time * 9.f) > 0.f ? 1.f : -1.f;
                    const float Glitch = FMath::Cos(Time * 43.f) * 34.f * Signal;
                    DesiredYaw = FMath::Clamp(Stutter * (22.f + 32.f * Signal) + Glitch, -DetectorNeedleStop, DetectorNeedleStop);

                    GDetectorBeepTimer -= DeltaSeconds;
                    if (GDetectorBeepTimer <= 0.f)
                    {
                        GDetectorBeepTimer = FMath::FRandRange(0.18f, 0.72f) * (1.15f - 0.5f * Signal);
                        if (FieldSounds.IsValidIndex(0) && FieldSounds[0])
                        {
                            UGameplayStatics::PlaySound2D(this, FieldSounds[0], 0.24f + 0.35f * Signal, FMath::FRandRange(0.48f, 0.68f));
                        }
                    }
                }
                else if (NearestKind == 2)
                {
                    const float SubtleWave = FMath::Sin(Time * 16.f) * (5.f + 9.f * Signal);
                    DesiredYaw = FMath::Clamp(SubtleWave, -DetectorNeedleStop, DetectorNeedleStop);

                    GDetectorBeepTimer -= DeltaSeconds;
                    if (GDetectorBeepTimer <= 0.f)
                    {
                        GHiddenDoublePulseToggle = !GHiddenDoublePulseToggle;
                        GDetectorBeepTimer = GHiddenDoublePulseToggle ? 0.14f : FMath::Lerp(0.75f, 0.30f, Signal);
                        if (FieldSounds.IsValidIndex(0) && FieldSounds[0])
                        {
                            const float HarmPitch = GHiddenDoublePulseToggle ? 1.18f : 0.74f;
                            UGameplayStatics::PlaySound2D(this, FieldSounds[0], 0.20f + 0.36f * Signal, HarmPitch);
                        }
                    }
                }
                else
                {
                    const float BaseDeflect = FMath::Lerp(-28.f, 44.f, Signal);
                    const float Tremor = (FMath::Sin(Time * 28.f) + 0.55f * FMath::Cos(Time * 47.f)) * (6.f + 16.f * Signal);
                    DesiredYaw = FMath::Clamp(BaseDeflect + Tremor, -DetectorNeedleStop, DetectorNeedleStop);

                    GDetectorBeepTimer -= DeltaSeconds;
                    if (GDetectorBeepTimer <= 0.f)
                    {
                        GDetectorBeepTimer = FMath::Lerp(0.85f, 0.14f, Signal);
                        if (FieldSounds.IsValidIndex(0) && FieldSounds[0])
                        {
                            UGameplayStatics::PlaySound2D(this, FieldSounds[0], 0.22f + 0.45f * Signal, 0.88f + 0.62f * Signal);
                        }
                    }
                }
            }
            else
            {
                DesiredYaw = -56.f + FMath::Sin(Time * 8.f) * 4.f;
                Signal = 0.04f;
            }

            const bool bAimingReal = !bInspected && AimedRecovery() == 0;
            const bool bAimingDecoy = FindAimedDecoyTrap(Controller.Get(), GetWorld()) != INDEX_NONE;
            if (bAimingReal || bAimingDecoy)
            {
                GDetectorInspectHold += DeltaSeconds;
                if (GDetectorInspectHold >= 0.45f)
                {
                    GDetectorInspectHold = 0.f;
                    InspectRecovery();
                }
            }
            else
            {
                GDetectorInspectHold = 0.f;
            }
        }
    }
    else
    {
        GDetectorInspectHold = 0.f;
        GDetectorBeepTimer = 0.f;
        GDetectorProvocation = FMath::Max(0.f, GDetectorProvocation - DeltaSeconds * 0.055f);
        if (GDetectorProvocation < 0.35f) GDetectorProvWarned = false;
    }

    if (Signal < 0.1f && GetWorld())
    {
        if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
        {
            if (Psych->IsGaslightingActive())
            {
                const float Time = GetWorld()->GetTimeSeconds();
                const float Cycle = FMath::Fmod(Time, 4.2f);
                if (Cycle < 0.75f)
                {
                    const float Intensity = Psych->GetGaslightingIntensity();
                    const float FalseSwing = FMath::Sin(Cycle * 18.f) * 44.f * Intensity + FMath::Cos(Time * 27.f) * 14.f * Intensity;
                    DesiredYaw = FMath::Clamp(FalseSwing, -DetectorNeedleStop, DetectorNeedleStop);
                    Signal = FMath::Max(Signal, 0.35f * Intensity);
                }
            }
        }
    }
    DetectorNeedleYaw = FMath::FInterpTo(DetectorNeedleYaw, DesiredYaw, DeltaSeconds, bActivelyScanning ? (14.f + 16.f * Signal) : 8.f);
    Needle->SetRelativeRotation(FRotator(0.f, DetectorNeedleYaw, 0.f));
    return Signal;
}

void UAirportDoorInput::CreateFieldTools(ACharacter& Character, UCameraComponent& Camera)
{
    const FString Path = TEXT("/Game/Airport/Current/SearchFurniture/Orders/FieldTools/");
    for (const TCHAR* Name : {TEXT("SM_FieldDetector"), TEXT("SM_FieldPurifier")})
        FieldMeshes.Add(LoadObject<UStaticMesh>(nullptr, *(Path + Name)));
    for (const TCHAR* Name : {TEXT("S_FieldClear"), TEXT("S_FieldScan"), TEXT("S_FieldPurify")})
        FieldSounds.Add(LoadObject<USoundBase>(nullptr, *(Path + Name)));
    auto* Tool = NewObject<UStaticMeshComponent>(&Character, TEXT("HeldFieldTool"));
    Tool->SetupAttachment(&Camera);
    Tool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Tool->SetGenerateOverlapEvents(false);
    Tool->SetCanEverAffectNavigation(false);
    Tool->SetCastShadow(false);
    Tool->SetOnlyOwnerSee(true);
    Tool->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
    Tool->SetLightingChannels(true,true,false);
    Tool->SetVisibility(ToolSlot != 0);
    if (ToolSlot && FieldMeshes.IsValidIndex(ToolSlot - 1)) Tool->SetStaticMesh(FieldMeshes[ToolSlot-1]);
    Tool->RegisterComponent();
    FieldView = Tool;
    if (auto* Mesh = LoadObject<UStaticMesh>(nullptr, *(Path + TEXT("SM_FieldDetectorNeedle"))))
    {
        auto* Needle = NewObject<UStaticMeshComponent>(&Character);
        Needle->SetupAttachment(Tool);
        Needle->SetRelativeLocation(FVector(0.f, -1.95f, 2.36f));
        DetectorNeedleYaw = DetectorNeedleRest;
        Needle->SetRelativeRotation(FRotator(0.f, DetectorNeedleYaw, 0.f));
        Needle->SetStaticMesh(Mesh);
        Needle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Needle->SetCanEverAffectNavigation(false);
        Needle->SetCastShadow(false);
        Needle->SetOnlyOwnerSee(true);
        Needle->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
        Needle->SetLightingChannels(true, true, false);
        Needle->SetVisibility(!bHiding && ToolSlot == 1);
        Needle->RegisterComponent();
        DetectorNeedle = Needle;
    }
    auto* Light = NewObject<UPointLightComponent>(&Character, TEXT("FieldToolIndicator"));
    Light->SetupAttachment(Tool);
    Light->SetRelativeLocation(FVector(0,0,9));
    Light->SetIntensityUnits(ELightUnits::Candelas);
    Light->SetIntensity(0.f);
    Light->SetAttenuationRadius(22.f);
    Light->SetLightingChannels(false,true,false);
    Light->SetCastShadows(false);
    Light->RegisterComponent();
    FieldLamp = Light;
}

void UAirportDoorInput::SwitchFieldTool(int32 Slot)
{
    if (bUsingMainSystemCharacter || bMainSystemGameEnded || !bOrderTaken || InventoryPanel || bHiding || !FieldView.IsValid()) return;
    ToolSlot = ToolSlot == Slot ? 0 : Slot;
    FieldView->SetStaticMesh((ToolSlot && FieldMeshes.IsValidIndex(ToolSlot - 1)) ? FieldMeshes[ToolSlot-1].Get() : nullptr);
    FieldDraw = 1.f;
    FieldPulse = 0.f;
    if (auto* Needle = DetectorNeedle.Get())
    {
        DetectorNeedleYaw = DetectorNeedleRest;
        Needle->SetRelativeRotation(FRotator(0.f, DetectorNeedleYaw, 0.f));
    }
    if (auto* Light = FieldLamp.Get()) Light->SetIntensity(0.f);
    UpdateFlashlightVisibility();
}

void UAirportDoorInput::PlayFieldAction(int32 SoundIndex, FLinearColor Color)
{
    FieldPulse = 1.f;
    if (auto* Light = FieldLamp.Get()) Light->SetLightColor(Color);
    if (FieldSounds.IsValidIndex(SoundIndex) && FieldSounds[SoundIndex])
        UGameplayStatics::PlaySound2D(this, FieldSounds[SoundIndex], .44f);
}



void UAirportDoorInput::DebugGiveItemToInventory(FName ItemId)
{
    if (!Controller.IsValid()) return;
    ACharacter* Char = Cast<ACharacter>(Controller->GetPawn());
    if (!Char) return;
    EnsurePlayerInventory(*Char);
    EnsureRuntimeItemDefinitions();
    if (!PlayerInventory) return;

    if (TObjectPtr<ULostAndFoundItemDefinition>* FoundDef = RuntimeItemDefinitions.Find(ItemId))
    {
        bool bUnbound = false;
        if (AirportHotbar::Add(*PlayerInventory, *FoundDef, bUnbound))
        {
            RefreshEquippedVisuals();
            SyncUMGHUD();
            AirportNotice::Show(this, -1, 2.2f, FColor(120, 235, 160),
                FString::Printf(TEXT("[디버그] %s 인벤토리 지급 완료"), *ItemId.ToString()));
        }
        else
        {
            AirportNotice::Show(this, -1, 2.2f, FColor(245, 160, 80),
                TEXT("[디버그] 소지품 9칸이 가득 찼습니다."));
        }
    }
}

void UAirportDoorInput::DebugSummonHazardBox()
{
    if (!GetWorld() || !Controller.IsValid()) return;
    const FVector DropLoc = ComputeGroundDropLocation(125.f);
    const FRotator DropRot(0.f, Controller->GetControlRotation().Yaw, 0.f);
    if (AHazardContainmentBox* Existing = TruckHazardBox.Get())
    {
        if (CarriedHazardBox.Get() == Existing)
        {
            DropCarriedBox();
        }
        Existing->SetActorLocationAndRotation(DropLoc, DropRot, false, nullptr, ETeleportType::TeleportPhysics);
    }
    else
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        TruckHazardBox = GetWorld()->SpawnActor<AHazardContainmentBox>(DropLoc, DropRot, Params);
    }
    AirportNotice::Show(this, -1, 2.2f, FColor(120, 225, 245), TEXT("[디버그] Hazard 봉인 박스를 플레이어 앞으로 소환했습니다."));
}

bool UAirportDoorInput::IsChoking() const
{
    return GChokeQTEActive;
}

bool UAirportDoorInput::IsBusy() const
{
    return ActiveSkillTask != ESkillCheckTaskType::None || InventoryPanel || DevMenuPanel || GChokeQTEActive || bEntranceFading
        || LockerTransition != ELockerTransition::None;
}

bool UAirportDoorInput::IsTrapStorage(const AAirportDoor* Door) const
{
    return GDecoyTraps.ContainsByPredicate([Door](const FDecoyTrap& Trap) { return !Trap.bTriggered && Trap.Container.Get() == Door; });
}

bool UAirportDoorInput::ShouldShowSubtitles() const
{
    const UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();
    return Controller.IsValid() && !InventoryPanel && !bDeparted && !bMainSystemGameEnded && !GChokeQTEActive && !(Psych && Psych->IsEndingActive());
}

bool UAirportDoorInput::ShouldShowHud() const
{
    const UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();
    return Controller.IsValid() && Cast<ACharacter>(Controller->GetPawn()) && !bUsingMainSystemCharacter && !InventoryPanel && !DevMenuPanel
        && !bDeparted && !bMainSystemGameEnded && !bEntranceFading && !GChokeQTEActive && !(Psych && Psych->IsEndingActive());
}

bool UAirportDoorInput::HasGear(FName ItemId) const
{
    return PlayerInventory && PlayerInventory->FindFirstSlotByItemId(ItemId) != INDEX_NONE;
}

FString UAirportDoorInput::DescribeObjective() const
{
    if (bDeparted) return {};
    if (!bOrderTaken || !RecoveryItems.IsValidIndex(0)) return TEXT("트럭 옆 서류판에서 의뢰서 확인");
    const FRecoveryItem& Main = RecoveryItems[0];
    if (Main.State == ERecoveryState::Held) return TEXT("봉인 박스를 트럭 뒤로 옮기고 철수");
    if (bPurified) return FString::Printf(TEXT("봉인 박스를 가져와 %s 담기"), *Main.Name);
    if (bInspected) return HasGear(TEXT("Purifier")) ? FString::Printf(TEXT("정화 도구로 %s 정화"), *Main.Name) : TEXT("정화 도구 챙기기");
    const bool bDetector = HasGear(TEXT("Detector"));
    if (bDetector && HasGear(TEXT("Purifier"))) return FString::Printf(TEXT("공항 안에서 %s 찾기"), *Main.Name);
    const UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();
    if (!Psych || !Psych->IsPlayerInsideBuilding()) return TEXT("트럭 옆 장비를 챙겨 공항으로 들어가기");
    return bDetector ? TEXT("정화 도구 찾기") : TEXT("검사기 찾기");
}

void UAirportDoorInput::FinishRun()
{
    CloseInventory();
    CancelSkillCheckTask(false);
    if (UAirportGhostDirectorSubsystem* Director = GetWorld()->GetSubsystem<UAirportGhostDirectorSubsystem>()) Director->ClearAllGhosts();
    FAirportRunSummary Summary;
    Summary.MainItem = RecoveryItems[0].Name;
    Summary.OptionalTotal = RecoveryItems.Num() - 1;
    for (int32 Index = 1; Index < RecoveryItems.Num(); ++Index) Summary.OptionalFound += RecoveryItems[Index].State == ERecoveryState::Delivered;
    if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
    {
        Psych->FinishRun();
        Summary.Seconds = Psych->GetElapsedSeconds();
        Summary.SecondsLeft = Psych->GetRemainingTimeSeconds();
        Summary.Sanity = Psych->GetSanity();
        Summary.Radiation = Psych->GetRadiation();
    }
    SetInteractionPrompt();
    if (UAirportRunFlow* Flow = GetWorld()->GetSubsystem<UAirportRunFlow>()) Flow->ShowResult(Summary);
}

#include "AirportFieldUI.inl"
#include "AirportDevMenu.inl"
