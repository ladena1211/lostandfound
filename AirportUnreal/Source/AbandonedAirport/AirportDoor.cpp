#include "AirportDoor.h"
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
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Modules/ModuleManager.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, AbandonedAirport, "AbandonedAirport");

namespace
{
const FVector FlashlightGrip(30.f, 12.5f, -10.8f);
const FRotator FlashlightAim(1.55f, -1.65f, 0.f);
const FVector FlashlightEmitter(13.02f, 0.f, 0.f);
constexpr float WalkSpeedScale = .80f;
constexpr float RunSpeedScale = 650.f / 600.f;
constexpr float DoorInteractionRange = 245.f;
constexpr float EntranceHoldDuration = .62f;
constexpr float EntranceFadeOut = .22f;
constexpr float EntranceFadeIn = .29f;
}

FTransform FAirportDoorLeaf::Motion(float Alpha) const
{
    const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(FMath::Lerp(ClosedYaw, OpenYaw, Alpha)));
    return FTransform(Rotation, Pivot - Rotation.RotateVector(Pivot) + FMath::Lerp(ClosedOffset, OpenOffset, Alpha));
}

AAirportDoor::AAirportDoor()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("DoorOrigin")));
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void AAirportDoor::BeginPlay()
{
    Super::BeginPlay();
    for (FAirportDoorLeaf& Leaf : Leaves)
    {
        for (AActor* Piece : Leaf.Pieces)
        {
            Leaf.RestTransforms.Add(IsValid(Piece) ? Piece->GetActorTransform() : FTransform::Identity);
            if (!IsValid(Piece))
            {
                continue;
            }
            Piece->GetRootComponent()->SetMobility(EComponentMobility::Movable);
            Piece->SetActorEnableCollision(false);
        }
        Leaf.Barrier = NewObject<UBoxComponent>(this);
        Leaf.Barrier->SetBoxExtent(Leaf.BoxExtent);
        Leaf.Barrier->SetCollisionObjectType(ECC_WorldDynamic);
        Leaf.Barrier->SetCollisionResponseToAllChannels(ECR_Ignore);
        Leaf.Barrier->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
        Leaf.Barrier->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
        Leaf.Barrier->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Leaf.Barrier->SetCanEverAffectNavigation(false);
        Leaf.Barrier->RegisterComponent();
    }
    bOpening = bStartsOpen;
    Progress = bStartsOpen ? 1 : 0;
    ApplyMotion(Progress);
    if (bTransitionsBetweenSpaces)
    {
        if (UAirportDoorInput* DoorInput = GetWorld()->GetSubsystem<UAirportDoorInput>())
        {
            DoorInput->RegisterEntrance(this);
        }
    }
}

void AAirportDoor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (bTransitionsBetweenSpaces)
    {
        if (UAirportDoorInput* DoorInput = GetWorld()->GetSubsystem<UAirportDoorInput>())
        {
            DoorInput->UnregisterEntrance(this);
        }
    }
    Super::EndPlay(EndPlayReason);
}

void AAirportDoor::Toggle()
{
    if (bTransitionsBetweenSpaces)
    {
        return;
    }
    bOpening = !bOpening;
    SetActorTickEnabled(true);
}

bool AAirportDoor::IsExteriorSide(const FVector& Position) const
{
    const FVector Midpoint = (ExteriorArrival + InteriorArrival) * .5f;
    return FVector::DotProduct(Position - Midpoint, ExteriorArrival - InteriorArrival) > 0;
}

bool AAirportDoor::IsBlocked(float Alpha) const
{
    for (const FAirportDoorLeaf& Leaf : Leaves)
    {
        const FTransform Motion = Leaf.Motion(Alpha);
        const FCollisionObjectQueryParams Obstructions(ECC_TO_BITFIELD(ECC_Pawn) | ECC_TO_BITFIELD(ECC_PhysicsBody));
        if (GetWorld()->OverlapAnyTestByObjectType(Motion.TransformPosition(Leaf.BoxCenter), Motion.GetRotation(),
            Obstructions, FCollisionShape::MakeBox(Leaf.BoxExtent)))
        {
            return true;
        }
    }
    return false;
}

void AAirportDoor::ApplyMotion(float Alpha)
{
    for (FAirportDoorLeaf& Leaf : Leaves)
    {
        const FTransform Motion = Leaf.Motion(Alpha);
        for (int32 Index = 0; Index < Leaf.Pieces.Num(); ++Index)
        {
            if (IsValid(Leaf.Pieces[Index]))
            {
                Leaf.Pieces[Index]->SetActorTransform(Leaf.RestTransforms[Index] * Motion, false, nullptr, ETeleportType::TeleportPhysics);
            }
        }
        Leaf.Barrier->SetWorldLocationAndRotation(Motion.TransformPosition(Leaf.BoxCenter), Motion.GetRotation());
    }
}

void AAirportDoor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const float Target = bOpening ? 1 : 0;
    // Test short increments even after a slow frame to avoid stepping through the player.
    float Remaining = FMath::Min(DeltaSeconds * 1.25f, 0.20f);
    while (Remaining > UE_KINDA_SMALL_NUMBER)
    {
        const float Step = FMath::Min(Remaining, 0.025f);
        const float Next = FMath::FInterpConstantTo(Progress, Target, Step, 1);
        const float Alpha = FMath::SmoothStep(0.f, 1.f, Next);
        if (IsBlocked(Alpha))
        {
            return;
        }
        Progress = Next;
        ApplyMotion(Alpha);
        if (Progress == Target)
        {
            SetActorTickEnabled(false);
            return;
        }
        Remaining -= Step;
    }
}

float AAirportDoor::AimDistance(const FVector& Start, const FVector& Direction, float Range) const
{
    float Nearest = TNumericLimits<float>::Max();
    for (const FAirportDoorLeaf& Leaf : Leaves)
    {
        // While open, the player can still aim at the doorway as well as the moving leaf.
        for (const float Alpha : { FMath::SmoothStep(0.f, 1.f, Progress), 0.f })
        {
            const FTransform Motion = Leaf.Motion(Alpha);
            const FVector Origin = Motion.InverseTransformPosition(Start) - Leaf.BoxCenter;
            const FVector Ray = Motion.InverseTransformVectorNoScale(Direction);
            const FVector Extent = Leaf.BoxExtent + FVector(7, 7, 4);
            FVector Hit, Normal;
            float Time = 0;
            if (FMath::LineExtentBoxIntersection(FBox(-Extent, Extent), Origin, Origin + Ray * Range,
                FVector::ZeroVector, Hit, Normal, Time))
            {
                Nearest = FMath::Min(Nearest, Time * Range);
            }
        }
    }
    return Nearest;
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
    APlayerController* LocalController = GetWorld()->GetFirstPlayerController();
    if (!LocalController || !LocalController->IsLocalController())
    {
        if (Input)
        {
            UnbindInput();
        }
        return;
    }
    if (Controller.Get() != LocalController)
    {
        UnbindInput();
        Controller = LocalController;
        Input = NewObject<UInputComponent>(LocalController);
        Input->RegisterComponent();
        Input->BindKey(EKeys::F, IE_Pressed, this, &UAirportDoorInput::Interact);
        Input->BindKey(EKeys::T, IE_Pressed, this, &UAirportDoorInput::ToggleFlashlight);
        LocalController->PushInputComponent(Input);
    }

    APawn* Pawn = LocalController->GetPawn();
    if (LastPawn.Get() != Pawn || LastPawn.IsStale())
    {
        ReleasePawn();
        LastPawn = Pawn;
        if (ACharacter* Character = Cast<ACharacter>(Pawn))
        {
            if (UCameraComponent* Camera = Character->FindComponentByClass<UCameraComponent>())
            {
                UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
                PlayerMovement = Movement;
                OriginalWalkSpeed = Movement->MaxWalkSpeed;
                CreateHeldFlashlight(*Character, *Camera);
            }
        }
    }

    TickEntrance(*LocalController, Pawn, DeltaSeconds);

    if (UCharacterMovementComponent* Movement = PlayerMovement.Get())
    {
        const bool bShiftHeld = LocalController->IsInputKeyDown(EKeys::LeftShift)
            || LocalController->IsInputKeyDown(EKeys::RightShift);
        Movement->MaxWalkSpeed = OriginalWalkSpeed * (bShiftHeld ? RunSpeedScale : WalkSpeedScale);
    }

    if (UStaticMeshComponent* View = FlashlightView.Get())
    {
        const ACharacter* Character = CastChecked<ACharacter>(Pawn);
        const float GroundSpeed = Character->GetCharacterMovement()->IsMovingOnGround()
            ? static_cast<float>(Character->GetVelocity().Size2D()) : 0.f;
        const float Pace = FMath::Clamp(GroundSpeed / 430.f, 0.f, 1.f);
        FlashlightStride = FMath::FInterpTo(FlashlightStride, Pace, DeltaSeconds, 6.5f);
        if (GroundSpeed > 12.f)
        {
            constexpr float GaitCycleDistance = 325.f; // Centimeters for a left and right step.
            FlashlightStepPhase = FMath::Fmod(
                FlashlightStepPhase + (2.f * PI / GaitCycleDistance) * GroundSpeed * DeltaSeconds, 2.f * PI);
        }
        const float Side = FMath::Sin(FlashlightStepPhase) * FlashlightStride;
        const float Drop = FMath::Sin(2.f * FlashlightStepPhase) * FlashlightStride;
        const float Lag = FMath::Sin(2.f * FlashlightStepPhase - .55f) * FlashlightStride;
        const FVector Offset(.58f * Lag, .93f * Side, .97f * Drop);
        const FRotator WristMotion(1.28f * Lag, .98f * Side, -1.85f * Side);
        View->SetRelativeLocationAndRotation(FlashlightGrip + Offset, FlashlightAim + WristMotion);
    }
}

void UAirportDoorInput::ToggleFlashlight()
{
    USpotLightComponent* Lamp = Flashlight.Get();
    if (!Lamp || !Controller.IsValid() || Lamp->GetOwner() != Controller->GetPawn())
    {
        return;
    }
    const bool bOn = !Lamp->IsVisible();
    Lamp->SetVisibility(bOn);
    if (UMaterialInstanceDynamic* Lens = FlashlightLens.Get())
    {
        Lens->SetVectorParameterValue(TEXT("Emissive"), bOn ? FLinearColor(.85f, .96f, 1.15f) : FLinearColor::Black);
    }
    if (UMaterialInstanceDynamic* Status = FlashlightStatus.Get())
    {
        Status->SetVectorParameterValue(TEXT("Emissive"), bOn ? FLinearColor(.15f, .54f, .18f) : FLinearColor::Black);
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
    Lamp->SetIntensity(850.f);
    Lamp->SetLightColor(FLinearColor(.93f, .95f, 1.f));
    Lamp->SetAttenuationRadius(1050.f);
    Lamp->SetInnerConeAngle(7.f);
    Lamp->SetOuterConeAngle(17.f);
    Lamp->SetCastShadows(true);
    Lamp->SetIndirectLightingIntensity(0.f);
    Lamp->SetVisibility(false);
    Lamp->RegisterComponent();
    Flashlight = Lamp;
}

void UAirportDoorInput::Deinitialize()
{
    UnbindInput();
    Super::Deinitialize();
}

void UAirportDoorInput::ReleasePawn()
{
    CancelEntrance();
    if (UCharacterMovementComponent* Movement = PlayerMovement.Get())
    {
        Movement->MaxWalkSpeed = OriginalWalkSpeed;
    }
    if (USpotLightComponent* Lamp = Flashlight.Get())
    {
        Lamp->DestroyComponent();
    }
    if (UPointLightComponent* Fill = FlashlightFill.Get())
    {
        Fill->DestroyComponent();
    }
    if (UStaticMeshComponent* View = FlashlightView.Get())
    {
        View->DestroyComponent();
    }
    if (USkeletalMeshComponent* CharacterMesh = ReplacedFirstPersonMesh.Get())
    {
        CharacterMesh->SetHiddenInGame(false);
    }
    Flashlight.Reset();
    FlashlightFill.Reset();
    FlashlightView.Reset();
    FlashlightLens.Reset();
    FlashlightStatus.Reset();
    ReplacedFirstPersonMesh.Reset();
    PlayerMovement.Reset();
    OriginalWalkSpeed = 0.f;
    LastPawn.Reset();
    FlashlightStepPhase = 0.f;
    FlashlightStride = 0.f;
}

void UAirportDoorInput::UnbindInput()
{
    ReleasePawn();
    if (EntrancePrompt && GEngine && GEngine->GameViewport)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(EntrancePrompt.ToSharedRef());
    }
    EntrancePrompt.Reset();
    EntrancePromptText.Reset();
    EntranceProgress.Reset();
    if (Controller.IsValid() && Input)
    {
        Controller->PopInputComponent(Input);
        Input->DestroyComponent();
    }
    Input = nullptr;
    Controller.Reset();
}

void UAirportDoorInput::RegisterEntrance(AAirportDoor* Door)
{
    EntranceDoors.AddUnique(Door);
}

void UAirportDoorInput::UnregisterEntrance(AAirportDoor* Door)
{
    EntranceDoors.RemoveSwap(Door);
}

AAirportDoor* UAirportDoorInput::FindAimedDoor(const FVector& Start, const FVector& Direction, const APawn* Pawn) const
{
    float Nearest = DoorInteractionRange;
    AAirportDoor* Target = nullptr;
    for (TActorIterator<AAirportDoor> It(GetWorld()); It; ++It)
    {
        const float Distance = It->AimDistance(Start, Direction, DoorInteractionRange);
        if (Distance < Nearest)
        {
            Nearest = Distance;
            Target = *It;
        }
    }
    if (Target)
    {
        const FCollisionQueryParams Params(SCENE_QUERY_STAT(AirportDoorSight), true, Pawn);
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Direction * DoorInteractionRange,
            ECC_Visibility, Params) && Nearest >= Hit.Distance + 10.f)
        {
            return nullptr;
        }
    }
    return Target;
}

void UAirportDoorInput::Interact()
{
    APlayerController* Player = Controller.Get();
    if (!Player || !Player->GetPawn() || bEntranceFading)
    {
        return;
    }
    FVector Start;
    FRotator View;
    Player->GetPlayerViewPoint(Start, View);
    if (AAirportDoor* Target = FindAimedDoor(Start, View.Vector(), Player->GetPawn()))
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
        Target->Toggle();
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

    FVector Start;
    FRotator View;
    Player.GetPlayerViewPoint(Start, View);
    const FVector Direction = View.Vector();
    // Only the transition doors show a continuous prompt. Ordinary doors are checked on input.
    const bool bAimingAtEntrance = EntranceDoors.ContainsByPredicate(
        [&Start, &Direction](const TWeakObjectPtr<AAirportDoor>& Entrance)
        {
            const AAirportDoor* Door = Entrance.Get();
            return Door && Door->AimDistance(Start, Direction, DoorInteractionRange) < DoorInteractionRange;
        });
    AAirportDoor* Portal = bAimingAtEntrance ? FindAimedDoor(Start, Direction, Pawn) : nullptr;
    if (!Portal || !Portal->bTransitionsBetweenSpaces)
    {
        HeldEntrance.Reset();
        EntranceHold = 0.f;
        SetEntrancePrompt(false);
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
    SetEntrancePrompt(true, bEntering);
    if (EntranceHold < EntranceHoldDuration)
    {
        return;
    }

    EntranceDestination = bEntering ? Portal->InteriorArrival : Portal->ExteriorArrival;
    const FVector AlongPortal = Portal->InteriorArrival - Portal->ExteriorArrival;
    EntranceFacing = (bEntering ? AlongPortal : -AlongPortal).Rotation();
    EntranceFacing.Pitch = 0.f;
    bEntranceFading = true;
    bEntranceArrived = false;
    EntranceFadeElapsed = 0.f;
    Player.SetIgnoreMoveInput(true);
    Player.SetIgnoreLookInput(true);
    Character->GetCharacterMovement()->StopMovementImmediately();
    SetEntrancePrompt(false);
    if (Player.PlayerCameraManager)
    {
        Player.PlayerCameraManager->StartCameraFade(0.f, 1.f, EntranceFadeOut, FLinearColor::Black, false, true);
    }
    if (USoundBase* Latch = LoadObject<USoundBase>(nullptr,
        TEXT("/Game/Airport/Current/TerminalEntry/S_TerminalLatch.S_TerminalLatch")))
    {
        UGameplayStatics::PlaySound2D(this, Latch, .48f);
    }
}

void UAirportDoorInput::SetEntrancePrompt(bool bVisible, bool bEntering)
{
    if (!EntrancePrompt && bVisible && GEngine && GEngine->GameViewport)
    {
        EntrancePrompt = SNew(SOverlay)
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0, 0, 0, 74))
            [
                SNew(SBorder).Padding(FMargin(15, 8)).BorderBackgroundColor(FLinearColor(.015f, .021f, .021f, .86f))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SAssignNew(EntrancePromptText, STextBlock)
                        .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 13))
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
                    [
                        SAssignNew(EntranceProgress, SProgressBar).Percent(0.f)
                        .FillColorAndOpacity(FLinearColor(.66f, .77f, .72f))
                    ]
                ]
            ];
        GEngine->GameViewport->AddViewportWidgetContent(EntrancePrompt.ToSharedRef(), 11);
    }
    if (EntrancePrompt)
    {
        EntrancePrompt->SetVisibility(bVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
        if (bVisible)
        {
            EntrancePromptText->SetText(bEntering
                ? NSLOCTEXT("AirportEntry", "Enter", "HOLD F  |  ENTER TERMINAL")
                : NSLOCTEXT("AirportEntry", "Exit", "HOLD F  |  EXIT TERMINAL"));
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
    SetEntrancePrompt(false);
}
