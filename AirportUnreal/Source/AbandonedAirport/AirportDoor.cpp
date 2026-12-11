#include "AirportDoor.h"
#include "AirportMainMenu.h"
#include "MainSystem/LostAndFoundGameState.h"
#include "MainSystem/LostAndFoundInteractable.h"
#include "MainSystem/LostAndFoundPlayerCharacter.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Input/SButton.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Styling/SlateBrush.h"

#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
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
#include "Styling/CoreStyle.h"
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

namespace
{
const FVector FlashlightGrip(30.f, 12.5f, -10.8f);
const FRotator FlashlightAim(1.55f, -1.65f, 0.f);
const FVector FlashlightEmitter(13.02f, 0.f, 0.f);
constexpr float DetectorRange = 900.f;
constexpr float DetectorStableRange = 220.f;
constexpr float DetectorNeedleStop = 56.f;
constexpr float DetectorNeedleRest = -76.f;
constexpr float WalkSpeedScale = .80f;
constexpr float RunSpeedScale = 650.f / 600.f;
constexpr float PlayerJumpZVelocity = 480.f;
constexpr float PlayerAirControl = 0.35f;
constexpr float FlashlightBaseIntensity = 320.f;
constexpr float FlashlightMinScale = 0.15f;
constexpr float FlashlightDimStartDist = 220.f;
constexpr float FlashlightDimMinDist = 35.f;
constexpr float NightAmbientBaseIntensity = 0.14f;
constexpr float DoorInteractionRange = 245.f;
constexpr float CursedPropertyInteractionRange = 400.f;
constexpr float CursedPropertyHoldDuration = 5.f;
const FName HideLockerTag(TEXT("HideLocker"));
const FName LockerDoorsTag(TEXT("LockerDoors"));
constexpr float LockerPeekProgress = .37f; // About 27 degrees on each leaf after easing.
constexpr float LockerPeekEyeDepth = 13.f;
constexpr float EntranceHoldDuration = .62f;
constexpr float EntranceFadeOut = .22f;
constexpr float EntranceFadeIn = .29f;

struct FCursedPropertyDefinition
{
    const TCHAR* Id;
    const TCHAR* DisplayName;
};

constexpr FCursedPropertyDefinition CursedPropertyDefinitions[] = {
    {TEXT("briefcase"), TEXT("가죽 서류 가방")},
    {TEXT("statuette"), TEXT("부엉이 조각상")},
    {TEXT("book"), TEXT("책")},
    {TEXT("flower_pot"), TEXT("화분")},
    {TEXT("suitcase"), TEXT("캐리어")},
    {TEXT("doll"), TEXT("곰 인형")}
};

FString GetCursedPropertyId(const AActor* Actor)
{
    if (!IsValid(Actor)) return {};
    const FString Prefix = TEXT("lost_property_id=");
    for (const FName& Tag : Actor->Tags)
    {
        const FString Value = Tag.ToString();
        if (Value.StartsWith(Prefix)) return Value.RightChop(Prefix.Len());
    }
    return {};
}

FString GetCursedPropertyDisplayName(const FString& Id)
{
    for (const FCursedPropertyDefinition& Definition : CursedPropertyDefinitions)
    {
        if (Id == Definition.Id) return Definition.DisplayName;
    }
    return Id;
}

const TSharedRef<const FCompositeFont>& GetSharedAirportMenuFont()
{
    static const TSharedRef<const FCompositeFont> Font = MakeShared<FCompositeFont>(NAME_None,
        FPaths::ProjectContentDir() / TEXT("AirportMenuUI/MenuSans.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    return Font;
}
}

FTransform FAirportDoorLeaf::Motion(float Alpha) const
{
    const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(ClosedYaw + (OpenYaw - ClosedYaw) * SwingSign * Alpha));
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
            if (USceneComponent* Root = Piece->GetRootComponent())
            {
                Root->SetMobility(EComponentMobility::Movable);
            }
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
    if (UAirportDoorInput* DoorInput = GetWorld()->GetSubsystem<UAirportDoorInput>())
    {
        DoorInput->RegisterDoor(this);
    }
}

void AAirportDoor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UAirportDoorInput* DoorInput = GetWorld()->GetSubsystem<UAirportDoorInput>())
    {
        DoorInput->UnregisterDoor(this);
    }
    Super::EndPlay(EndPlayReason);
}

void AAirportDoor::Toggle(const FVector& Eye, const FVector& Aim)
{
    if (bTransitionsBetweenSpaces)
    {
        return;
    }
    // Reverse along the same arc until the leaf reaches its closed position.
    if (!bOpening && Progress == 0.f && !ActorHasTag(TEXT("SearchCabinet")))
    {
        for (FAirportDoorLeaf& Leaf : Leaves)
        {
            const float Sweep = Leaf.OpenYaw - Leaf.ClosedYaw;
            if (FMath::IsNearlyZero(Sweep)) continue; // Sliding doors follow their rails.
            const FVector ClosedCenter = Leaf.Motion(0.f).TransformPosition(Leaf.BoxCenter);
            const FVector Radius = ClosedCenter - (Leaf.Pivot + Leaf.ClosedOffset);
            const FVector PushNormal = FVector::CrossProduct(FVector::UpVector, Radius).GetSafeNormal()
                * FMath::Sign(Sweep);
            const double Side = FVector::DotProduct(ClosedCenter - Eye, PushNormal);
            const double Direction = FMath::Abs(Side) > 1.0 ? Side : FVector::DotProduct(Aim, PushNormal);
            Leaf.SwingSign = Direction < 0.0 ? -1.f : 1.f;
        }
    }
    SetOpening(!bOpening);
}

void AAirportDoor::SetOpening(bool bOpen, float InRestProgress)
{
    if (bOpening == bOpen && RestProgress == InRestProgress) return;
    bOpening = bOpen;
    RestProgress = InRestProgress;
    bWaitingForPawnClear = false;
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
    const float RestAlpha = FMath::SmoothStep(0.f, 1.f, RestProgress);
    const bool bBlockPawn = !bOpening && Alpha <= RestAlpha + 0.05f && !bWaitingForPawnClear;
    for (FAirportDoorLeaf& Leaf : Leaves)
    {
        const FTransform Motion = Leaf.Motion(Alpha);
        for (int32 Index = 0; Index < Leaf.Pieces.Num(); ++Index)
        {
            if (IsValid(Leaf.Pieces[Index]) && Leaf.RestTransforms.IsValidIndex(Index))
            {
                Leaf.Pieces[Index]->SetActorTransform(Leaf.RestTransforms[Index] * Motion, false, nullptr, ETeleportType::TeleportPhysics);
            }
        }
        if (Leaf.Barrier)
        {
            Leaf.Barrier->SetCollisionResponseToChannel(ECC_Pawn, bBlockPawn ? ECR_Block : ECR_Ignore);
            Leaf.Barrier->SetWorldLocationAndRotation(Motion.TransformPosition(Leaf.BoxCenter), Motion.GetRotation());
        }
    }
}

void AAirportDoor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bWaitingForPawnClear)
    {
        const float RestAlpha = FMath::SmoothStep(0.f, 1.f, RestProgress);
        if (!IsBlocked(RestAlpha))
        {
            bWaitingForPawnClear = false;
            ApplyMotion(RestAlpha);
            SetActorTickEnabled(false);
        }
        return;
    }
    const float Target = bOpening ? 1.f : RestProgress;
    float Remaining = FMath::Min(DeltaSeconds * 1.25f, 0.20f);
    bool bReachedTarget = false;
    while (Remaining > UE_KINDA_SMALL_NUMBER)
    {
        const float Step = FMath::Min(Remaining, 0.025f);
        Progress = FMath::FInterpConstantTo(Progress, Target, Step, 1.f);
        if (FMath::IsNearlyEqual(Progress, Target))
        {
            Progress = Target;
            bReachedTarget = true;
            break;
        }
        Remaining -= Step;
    }
    const float Alpha = FMath::SmoothStep(0.f, 1.f, Progress);
    if (bReachedTarget)
    {
        if (!bOpening && IsBlocked(Alpha))
        {
            bWaitingForPawnClear = true;
            ApplyMotion(Alpha);
            return;
        }
        ApplyMotion(Alpha);
        SetActorTickEnabled(false);
        return;
    }
    ApplyMotion(Alpha);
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
        Input->BindKey(EKeys::E, IE_Pressed, this, &UAirportDoorInput::PurifyRecovery).bConsumeInput = false;
        Input->BindKey(EKeys::E, IE_Released, this, &UAirportDoorInput::ReleaseFieldHold).bConsumeInput = false;
        Input->BindKey(EKeys::Q, IE_Pressed, this, &UAirportDoorInput::InspectRecovery).bConsumeInput = false;
        Input->BindKey(EKeys::Q, IE_Released, this, &UAirportDoorInput::ReleaseFieldHold).bConsumeInput = false;
        Input->BindKey(EKeys::One, IE_Pressed, this, &UAirportDoorInput::SelectDetector).bConsumeInput = false;
        Input->BindKey(EKeys::Two, IE_Pressed, this, &UAirportDoorInput::SelectPurifier).bConsumeInput = false;
        Input->BindKey(EKeys::I, IE_Pressed, this, &UAirportDoorInput::ToggleInventory).bConsumeInput = false;
        Input->BindKey(EKeys::T, IE_Pressed, this, &UAirportDoorInput::ToggleFlashlight);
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
                Movement->JumpZVelocity = PlayerJumpZVelocity;
                Movement->AirControl = PlayerAirControl;
                CreateHeldFlashlight(*Character, *Camera);
                if (!bUsingMainSystemCharacter)
                {
                    CreateFieldTools(*Character, *Camera);
                    AddControlHints();
                }
            }
        }
    }

    if (InventoryPanel || bMainSystemGameEnded) { SetInteractionPrompt(); return; }
    TickFieldHold(DeltaSeconds);
    if (ActiveFieldHoldAction != EFieldHoldAction::None)
    {
        SetInteractionPrompt(ActiveFieldHoldAction == EFieldHoldAction::Inspect
            ? TEXT("[Q]  검사 중") : TEXT("[E]  정화 중"));
    }
    else
    {
        if (LockerTransition != ELockerTransition::None) TickLockerTransition(DeltaSeconds);
        const FString CursedPrompt = bHiding ? FString() : CursedPropertyPrompt();
        const FString Recovery = !CursedPrompt.IsEmpty() ? CursedPrompt : (bHiding ? FString() : RecoveryPrompt());
        if (!Recovery.IsEmpty()) SetInteractionPrompt(*Recovery);
        else if (!bHiding && CanReadOrder()) SetInteractionPrompt(TEXT("[F]  회수 의뢰서 확인"));
        else if (bHiding) SetInteractionPrompt(LockerTransition == ELockerTransition::None ? TEXT("[F]  나오기") : nullptr);
        else TickEntrance(*LocalController, Pawn, DeltaSeconds);
    }

    if (UCharacterMovementComponent* Movement = PlayerMovement.Get())
    {
        const bool bShiftHeld = LocalController->IsInputKeyDown(EKeys::LeftShift)
            || LocalController->IsInputKeyDown(EKeys::RightShift);
        const float DesiredSpeed = OriginalWalkSpeed * (bShiftHeld ? RunSpeedScale : WalkSpeedScale);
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
        if (UStaticMeshComponent* View = FlashlightView.Get())
            View->SetRelativeLocationAndRotation(FlashlightGrip + Offset, FlashlightAim + WristMotion);
        if (UStaticMeshComponent* Tool = FieldView.Get(); Tool && ToolSlot)
        {
            FieldPulse = FMath::Max(0.f, FieldPulse - DeltaSeconds / (ToolSlot == 1 ? .46f : .85f));
            FieldDraw = FMath::Max(0.f, FieldDraw - DeltaSeconds / .22f);
            const float Lift = FMath::Sin(FieldPulse * PI);
            const FVector Position(30.f + Lift * 2.f, -14.f + Lift * 2.f, -11.f + Lift * 3.f - FieldDraw * 10.f);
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
                    Light->SetIntensity(Signal > 0.f ? .035f + .10f * Signal : 0.f);
                }
            }
        }
    }
}

void UAirportDoorInput::AddControlHints()
{
    if (ControlHints || !GEngine || !GEngine->GameViewport) return;
    const TSharedRef<const FCompositeFont>& Font = GetSharedAirportMenuFont();
    const auto* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
    TWeakObjectPtr<UAirportDoorInput> WeakSelf(this);
    auto Text = [&Font](const TCHAR* Value)
    {
        return SNew(STextBlock).Text(FText::FromString(Value)).Font(FSlateFontInfo(Font,12))
            .ColorAndOpacity(FLinearColor(.94,.94,.94)).ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor::Black);
    };
    auto Hint = [&](const TCHAR* Key,const TCHAR* Label,int32 Slot)
    {
        return SNew(SHorizontalBox)
            .Visibility_Lambda([WeakSelf,Slot]{
                const UAirportDoorInput* Self = WeakSelf.Get();
                if (!Self) return EVisibility::Collapsed;
                if (Slot==3 && !Self->OrderSheet.IsValid()) return EVisibility::Collapsed;
                return EVisibility::HitTestInvisible;
            })
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(.48,.48,.48)).Padding(1)
                [SNew(SBorder).BorderImage(Solid).Padding(0).BorderBackgroundColor_Lambda([WeakSelf,Slot]{
                    const UAirportDoorInput* Self = WeakSelf.Get();
                    const bool Active = Self && (Slot==0 ? Self->bFlashlightOn && Self->ToolSlot==0 : Slot==Self->ToolSlot);
                    const float V=Active?.19f:.025f;
                    return FLinearColor(V,V,V);
                })[SNew(SBox).WidthOverride(23).HeightOverride(20).HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(Key)]]]]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6,0,14,0)[Text(Label)];
    };
    ControlHints=SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBrush")).Padding(FMargin(36,0,22,24)).VAlign(VAlign_Bottom)
        .Visibility_Lambda([WeakSelf]{
            const UAirportDoorInput* Self = WeakSelf.Get();
            return !Self || Self->InventoryPanel || Self->bHiding || Self->bEntranceFading || Self->bMainSystemGameEnded || !Self->OrderSheet.IsValid()
                ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
        })
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth()[Hint(TEXT("T"),TEXT("손전등"),0)]
            +SHorizontalBox::Slot().AutoWidth()[Hint(TEXT("1"),TEXT("검사기"),1)]
            +SHorizontalBox::Slot().AutoWidth()[Hint(TEXT("2"),TEXT("정화 도구"),2)]
            +SHorizontalBox::Slot().FillWidth(1)[SNew(SSpacer)]
            +SHorizontalBox::Slot().AutoWidth()[Hint(TEXT("I"),TEXT("인수대장"),3)]];
    GEngine->GameViewport->AddViewportWidgetContent(ControlHints.ToSharedRef(),9);
}

void UAirportDoorInput::ToggleFlashlight()
{
    if (InventoryPanel) return;
    USpotLightComponent* Lamp = Flashlight.Get();
    if (bHiding || !Lamp || !Controller.IsValid() || Lamp->GetOwner() != Controller->GetPawn())
    {
        return;
    }
    SetFlashlightOn(!bFlashlightOn);
}

void UAirportDoorInput::SetFlashlightOn(bool bOn)
{
    bFlashlightOn = bOn;
    UpdateFlashlightVisibility();
    if (UMaterialInstanceDynamic* Lens = FlashlightLens.Get())
    {
        Lens->SetVectorParameterValue(TEXT("Emissive"), bFlashlightOn ? FLinearColor(.85f, .96f, 1.15f) : FLinearColor::Black);
    }
    if (UMaterialInstanceDynamic* Status = FlashlightStatus.Get())
    {
        Status->SetVectorParameterValue(TEXT("Emissive"), bFlashlightOn ? FLinearColor(.15f, .54f, .18f) : FLinearColor::Black);
    }
}

void UAirportDoorInput::UpdateFlashlightVisibility()
{
    if (auto* Tool = FieldView.Get()) Tool->SetVisibility(!bHiding && ToolSlot != 0);
    if (auto* Needle = DetectorNeedle.Get()) Needle->SetVisibility(!bHiding && ToolSlot == 1);
    if (auto* Light = FieldLamp.Get()) Light->SetVisibility(!bHiding && ToolSlot != 0);
    if (UStaticMeshComponent* View = FlashlightView.Get())
    {
        View->SetVisibility(!bHiding);
    }
    if (UPointLightComponent* Fill = FlashlightFill.Get())
    {
        Fill->SetVisibility(!bHiding);
    }
    if (USpotLightComponent* Lamp = Flashlight.Get())
    {
        Lamp->SetVisibility(bFlashlightOn && !bHiding);
    }
    if (UPointLightComponent* Ambient = NightAmbientFill.Get())
    {
        Ambient->SetVisibility(!bHiding);
    }
}

void UAirportDoorInput::StartJump()
{
    if (ActiveFieldHoldAction != EFieldHoldAction::None || InventoryPanel || bHiding || bEntranceFading || !Controller.IsValid() || Controller->IsMoveInputIgnored())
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
        // Large Z jump (teleport/respawn): snap immediately.
        CameraSmoothZOffset = 0.f;
    }
    else if (Character.GetCharacterMovement()->IsMovingOnGround() && FMath::Abs(DeltaZ) > 1.2f)
    {
        // Absorb sudden stair/step vertical snaps and ease the camera smoothly.
        CameraSmoothZOffset = FMath::Clamp(CameraSmoothZOffset - DeltaZ, -38.f, 38.f);
    }

    CameraSmoothZOffset = FMath::FInterpTo(CameraSmoothZOffset, 0.f, DeltaSeconds, 13.f);
    if (FMath::Abs(CameraSmoothZOffset) < 0.05f)
    {
        CameraSmoothZOffset = 0.f;
    }
    Camera->SetRelativeLocation(BaseCameraRelativeLocation + FVector(0.f, 0.f, CameraSmoothZOffset));
}

void UAirportDoorInput::UpdateFlashlightAndAmbient(ACharacter& Character, float DeltaSeconds)
{
    if (USpotLightComponent* Lamp = Flashlight.Get(); Lamp && bFlashlightOn && !bHiding)
    {
        FlashlightSweepCooldown -= DeltaSeconds;
        if (FlashlightSweepCooldown <= 0.f)
        {
            FlashlightSweepCooldown = 0.065f;
            float TargetScale = 1.f;
            const FVector Start = Lamp->GetComponentLocation();
            const FVector End = Start + Lamp->GetForwardVector() * FlashlightDimStartDist;
            FHitResult Hit;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(FlashlightProximity), false, &Character);
            if (GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity,
                ECC_Visibility, FCollisionShape::MakeSphere(8.f), Params))
            {
                const float Dist = Hit.Distance;
                const float Alpha = FMath::Clamp(
                    (Dist - FlashlightDimMinDist) / (FlashlightDimStartDist - FlashlightDimMinDist), 0.f, 1.f);
                TargetScale = FMath::Lerp(FlashlightMinScale, 1.f, Alpha * Alpha);
            }
            FlashlightTargetScale = TargetScale;
        }
        FlashlightIntensityScale = FMath::FInterpTo(FlashlightIntensityScale, FlashlightTargetScale, DeltaSeconds, 10.f);
        Lamp->SetIntensity(FlashlightBaseIntensity * FlashlightIntensityScale);
    }

    if (UPointLightComponent* Ambient = NightAmbientFill.Get())
    {
        const float TargetAmbient = bHiding ? 0.f : (bFlashlightOn ? 0.35f : 1.f);
        NightAmbientAlpha = FMath::FInterpTo(NightAmbientAlpha, TargetAmbient, DeltaSeconds, bFlashlightOn ? 4.f : 1.4f);
        Ambient->SetIntensity(NightAmbientBaseIntensity * NightAmbientAlpha);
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
    Lamp->SetIntensity(FlashlightBaseIntensity);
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

    // Subtle dark-adaptation silhouette fill so nearby shapes remain faintly readable even with the flashlight off.
    UPointLightComponent* Ambient = NewObject<UPointLightComponent>(&Character, TEXT("NightAmbientFill"));
    Ambient->SetupAttachment(&Camera);
    Ambient->SetRelativeLocation(FVector(12.f, 0.f, 0.f));
    Ambient->SetMobility(EComponentMobility::Movable);
    Ambient->bUseInverseSquaredFalloff = false;
    Ambient->SetLightFalloffExponent(1.6f);
    Ambient->SetIntensityUnits(ELightUnits::Unitless);
    Ambient->SetIntensity(NightAmbientBaseIntensity);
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
    UnbindInput();
    Super::Deinitialize();
}

void UAirportDoorInput::BeginPreloadAssets()
{
    bPreloadStarted = true;
    TArray<FSoftObjectPath> AssetsToLoad;
    static const TCHAR* const LedgerKeys[] = {
        TEXT("Binder"), TEXT("AirportFlashlight"), TEXT("FieldDetector"), TEXT("FieldPurifier"),
        TEXT("OrderBook"), TEXT("OrderFigure"), TEXT("OrderBadge"), TEXT("OrderTag")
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
    CancelFieldHold();
    if (ControlHints && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(ControlHints.ToSharedRef());
    ControlHints.Reset();
    CloseInventory();
    LeaveHiding(true);
    CancelEntrance();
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
    Flashlight.Reset();
    FlashlightFill.Reset();
    NightAmbientFill.Reset();
    FlashlightView.Reset();
    FlashlightLens.Reset();
    FlashlightStatus.Reset();
    bFlashlightOn = false;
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
    if (EntrancePrompt && GEngine && GEngine->GameViewport)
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
    float Nearest = DoorInteractionRange;
    AAirportDoor* Target = nullptr;
    for (const auto& WeakDoor : InteractionDoors)
    {
        AAirportDoor* Door = WeakDoor.Get();
        if (!Door) continue;
        const float Distance = Door->AimDistance(Start, Direction, DoorInteractionRange);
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
    if (ActiveFieldHoldAction != EFieldHoldAction::None || bMainSystemGameEnded || LockerTransition != ELockerTransition::None) return;
    if (InventoryPanel)
    {
        if (bShowingOrderContract) CloseInventory();
        return;
    }
    if (!bHiding && CanReadOrder())
    {
        StartRecovery();
        bOrderTaken = true;
        if (OrderSheet.IsValid()) OrderSheet->SetVisibility(false);
        OpenOrderContract();
        return;
    }
    if (!bUsingMainSystemCharacter && bOrderTaken && !bHiding && !bEntranceFading && !bDeparted)
    {
        if (AActor* CursedProperty = FindAimedCursedProperty())
        {
            if (!IsCursedPropertyPurified(CursedProperty))
            {
                ShowFieldMessage(TEXT("먼저 정화 도구로 정화하세요."));
                return;
            }

            const FString PropertyId = GetCursedPropertyId(CursedProperty);
            if (PropertyId.IsEmpty()) return;

            CursedProperty->Tags.AddUnique(FName(TEXT("CursedPropertyCollected")));
            CursedProperty->SetActorEnableCollision(false);
            CursedProperty->SetActorHiddenInGame(true);
            ShowFieldMessage(TEXT("정화된 분실물을 수집했습니다."));
            return;
        }

        if (AtTrunk())
        {
            for (auto& Item : RecoveryItems)
                if (Item.State == ERecoveryState::Held) Item.State = ERecoveryState::Delivered;
            bDeparted = RecoveryItems.IsValidIndex(0) && RecoveryItems[0].State == ERecoveryState::Delivered;
            if (bDeparted) ToggleInventory();
            return;
        }
        const int32 Item = AimedRecovery();
        if (Item != INDEX_NONE) { UseRecovery(Item); return; }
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
    if (!EntrancePrompt && Label && GEngine && GEngine->GameViewport)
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
            const float HoldProgress = ActiveFieldHoldAction != EFieldHoldAction::None
                ? ActiveFieldHoldElapsed / CursedPropertyHoldDuration
                : EntranceHold / EntranceHoldDuration;
            const float Progress = FMath::Clamp(HoldProgress, 0.f, 1.f);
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

namespace
{
// Furniture with a reachable hiding position in Airport_Current.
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

                FVector Inside = Opening - Front * LockerPeekEyeDepth;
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
            // Check the open knee space along the approach, including desk panels.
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
        // Apply the new pawn yaw before placing its attached camera.
        Character.SetActorRotation(HideFacing, ETeleportType::TeleportPhysics);
    }
    Controller->SetControlRotation(HideFacing);
    Camera->SetWorldLocation(Viewpoint);
    Character.Tags.AddUnique(bLocker ? FName(TEXT("HiddenInLocker")) : FName(TEXT("HiddenUnderDesk")));
    bHiding = true;
    if (bLocker) SetFlashlightOn(false);
    else UpdateFlashlightVisibility();
    CancelEntrance();
    if (bLocker && GEngine && GEngine->GameViewport)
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
        // Put the soft fill just beyond the door edges so the close steel stays dark.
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
    SetFlashlightOn(false);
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
                Doors->SetOpening(false, LockerPeekProgress);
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
        Doors->SetOpening(false, LockerPeekProgress);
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
    if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Yellow, TEXT("출구가 막혀 있어 나갈 수 없습니다."));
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
    if (LockerMask && GEngine && GEngine->GameViewport)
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

void UAirportDoorInput::OpenOrderContract()
{
    if (!Controller.IsValid() || !GEngine || !GEngine->GameViewport) return;

    const TSharedRef<const FCompositeFont>& Font = GetSharedAirportMenuFont();
    const FLinearColor Ink(.12f, .09f, .055f);
    const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
    auto Label = [&](const FString& Text, int32 Size)
    {
        return SNew(STextBlock)
            .Text(FText::FromString(Text))
            .Font(FSlateFontInfo(Font, Size))
            .ColorAndOpacity(Ink)
            .AutoWrapText(true);
    };

    const TArray<FString> CursedItems = {
        TEXT("가죽 서류 가방"), TEXT("부엉이 조각상"), TEXT("책"),
        TEXT("화분"), TEXT("캐리어"), TEXT("곰 인형")
    };
    auto ItemList = SNew(SVerticalBox);
    for (int32 Index = 0; Index < CursedItems.Num(); ++Index)
    {
        ItemList->AddSlot().AutoHeight().Padding(0.f, 4.f)
        [
            SNew(SBorder)
            .BorderImage(Solid)
            .BorderBackgroundColor(FLinearColor(.84f, .78f, .65f))
            .Padding(FMargin(14.f, 8.f))
            [Label(FString::Printf(TEXT("%d.   %s"), Index + 1, *CursedItems[Index]), 20)]
        ];
    }

    auto Content = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
        [Label(TEXT("회수 의뢰서"), 32)]
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 20.f)
        [Label(TEXT("다음 저주받은 분실물 6개를 찾아 검사하고 정화할 것."), 17)]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)
        [SNew(SColorBlock).Color(Ink).Size(FVector2D(500.f, 2.f))]
        + SVerticalBox::Slot().FillHeight(1.f)
        [ItemList]
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 18.f, 0.f, 0.f)
        [Label(TEXT("검사 도구: 1번 + Q   ·   정화 도구: 2번 + E"), 15)]
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
        [Label(TEXT("F 또는 I 키를 눌러 닫기"), 14)];

    InventoryPanel = SNew(SOverlay)
        + SOverlay::Slot()
        [SNew(SColorBlock).Color(FLinearColor(0.f, 0.f, 0.f, .68f))]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBorder)
            .BorderImage(Solid)
            .BorderBackgroundColor(FLinearColor(.91f, .86f, .73f))
            .Padding(FMargin(38.f, 30.f))
            [SNew(SBox).WidthOverride(580.f).HeightOverride(590.f)[Content]]
        ];

    bShowingOrderContract = true;
    bPreviousInventoryCursor = Controller->bShowMouseCursor;
    Controller->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
    Controller->SetShowMouseCursor(true);
    GEngine->GameViewport->AddViewportWidgetContent(InventoryPanel.ToSharedRef(), 120);
    Controller->SetIgnoreMoveInput(true);
    Controller->SetIgnoreLookInput(true);
    SetInteractionPrompt();
}

void UAirportDoorInput::CloseInventory()
{
    if (!InventoryPanel) return;
    if (GEngine && GEngine->GameViewport)
        GEngine->GameViewport->RemoveViewportWidgetContent(InventoryPanel.ToSharedRef());
    InventoryPanel.Reset();
    bShowingOrderContract = false;
    if (Controller.IsValid())
    {
        if (bMainSystemGameEnded)
        {
            Controller->SetShowMouseCursor(true);
            Controller->SetIgnoreMoveInput(true);
            Controller->SetIgnoreLookInput(true);
            Controller->SetInputMode(FInputModeUIOnly());
            return;
        }
        Controller->SetShowMouseCursor(bPreviousInventoryCursor);
        Controller->SetInputMode(FInputModeGameOnly());
        Controller->SetIgnoreMoveInput(false);
        Controller->SetIgnoreLookInput(false);
    }
}

void UAirportDoorInput::ToggleInventory()
{
    if (bUsingMainSystemCharacter || bMainSystemGameEnded) return;
    CancelFieldHold();
    if (InventoryPanel) { CloseInventory(); if (bDeparted) UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/Airport_MainMenu")); return; }
    if (!OrderSheet.IsValid() || !Controller.IsValid() || !Cast<ACharacter>(Controller->GetPawn()) ||
        bHiding || bEntranceFading || !GEngine || !GEngine->GameViewport) return;
    const TSharedRef<const FCompositeFont>& Font = GetSharedAirportMenuFont();
    const FLinearColor Ink(.034,.029,.024);
    const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
    auto Label = [&](const FString& Text, int Size)
    {
        return SNew(STextBlock).Text(FText::FromString(Text)).Font(FSlateFontInfo(Font,Size)).ColorAndOpacity(Ink).AutoWrapText(true);
    };
    TWeakObjectPtr<UAirportDoorInput> WeakSelf(this);
    auto Photo = [WeakSelf](const FString& Key) -> const FSlateBrush*
    {
        if (UAirportDoorInput* Self = WeakSelf.Get())
        {
            return Self->GetLedgerBrush(Key);
        }
        return FCoreStyle::Get().GetBrush("NoBrush");
    };
    auto Canvas = SNew(SConstraintCanvas);
    auto Place = [&](float X,float Y,float W,float H,TSharedRef<SWidget> Widget)
    {
        Canvas->AddSlot().Anchors(FAnchors(0,0)).Alignment(FVector2D::ZeroVector).Offset(FMargin(X,Y,W,H))[Widget];
    };
    Place(0,0,960,640,SNew(SImage).Image(Photo(TEXT("Binder"))));
    Place(135,13,80,30,Label(TEXT("소지품"),15));
    Place(760,13,80,30,Label(TEXT("의뢰서"),15));
    Place(47,65,380,42,Label(TEXT("분실물 인수대장"),26));
    Place(47,109,369,2,SNew(SColorBlock).Color(Ink));
    struct FEntry { FString Name, Image, Status; };
    TArray<FEntry> Entries;
    Entries.Add({TEXT("손전등"),TEXT("AirportFlashlight"),TEXT("휴대 장비")});
    const FString InspectionToolStatus = TEXT("[1] 장착   ·   [Q] 검사");
    const FString PurificationToolStatus = TEXT("[2] 장착   ·   [E] 정화");
    Entries.Add({TEXT("검사 도구"),TEXT("FieldDetector"),InspectionToolStatus});
    Entries.Add({TEXT("정화 도구"),TEXT("FieldPurifier"),PurificationToolStatus});
    auto ItemEntry = [&](int32 I)
    {
        const auto& Item = RecoveryItems[I];
        FString Image;
        if (const auto* Actor=Item.Actor.Get())
            if (const UStaticMesh* Mesh=Actor->GetStaticMeshComponent()->GetStaticMesh())
                Image=Mesh->GetName().RightChop(3);
        FString State = Item.State==ERecoveryState::Delivered ? TEXT("인계 완료") :
            Item.State==ERecoveryState::Held ? TEXT("소지 중") : TEXT("미회수");
        if (I==0 && Item.State==ERecoveryState::Missing)
            State=bPurified?TEXT("정화 완료"):bInspected?TEXT("저주 확인"):TEXT("미검사");
        return FEntry{Item.Name,Image,State};
    };
    if (bOrderTaken)
        for (int32 I=0; I<RecoveryItems.Num(); ++I)
            if (RecoveryItems[I].State==ERecoveryState::Held) Entries.Add(ItemEntry(I));

    TSet<FString> CollectedCursedPropertyIds;
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* Actor = *It;
        if (Actor->ActorHasTag(TEXT("CursedLostProperty")) && Actor->ActorHasTag(TEXT("CursedPropertyCollected")))
        {
            const FString Id = GetCursedPropertyId(Actor);
            if (!Id.IsEmpty()) CollectedCursedPropertyIds.Add(Id);
        }
    }
    for (const FCursedPropertyDefinition& Definition : CursedPropertyDefinitions)
    {
        if (CollectedCursedPropertyIds.Contains(Definition.Id))
        {
            Entries.Add({FString(Definition.DisplayName), FString(), TEXT("정화 완료 · 소지 중")});
        }
    }

    const FEntry First=bOrderTaken && RecoveryItems.Num() ? ItemEntry(0) : Entries[0];
    auto Title=Label(First.Name,24);
    auto Status=Label(First.Status,15);
    auto PreviewImage=SNew(SImage).Image(Photo(First.Image));
    auto PreviewFallback=Label(First.Image.IsEmpty() ? First.Name : FString(),22);
    PreviewFallback->SetJustification(ETextJustify::Center);
    PreviewFallback->SetVisibility(First.Image.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed);
    auto Preview=SNew(SOverlay)
        + SOverlay::Slot()[PreviewImage]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[PreviewFallback];
    Place(530,68,235,44,Title);
    Place(775,77,145,40,Status);
    Place(529,125,368,254,SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(.105,.104,.095)).Padding(9)[Preview]);
    auto Selected=MakeShared<FString>(First.Name);
    for (int32 I=0; I<Entries.Num(); ++I)
    {
        const FEntry Entry=Entries[I];
        auto Thumbnail=SNew(SOverlay)
            + SOverlay::Slot()[SNew(SImage).Image(Photo(Entry.Image))]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
            [Label(Entry.Image.IsEmpty() ? TEXT("회수 완료") : TEXT(""),13)];
        auto Card=SNew(SVerticalBox)
            +SVerticalBox::Slot().FillHeight(1)[SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(.10,.10,.09)).Padding(2)[Thumbnail]]
            +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(.78,.73,.62)).Padding(FMargin(4,1))[Label(Entry.Name,12)]];
        Place(47+150*(I%3),125+108*(I/3),142,100,
            SNew(SBorder).BorderImage(Solid).BorderBackgroundColor_Lambda([Selected,Entry]{
                return *Selected==Entry.Name ? FLinearColor(.62,.32,.09) : FLinearColor(.45,.41,.33);}).Padding(2)
            [SNew(SButton).IsFocusable(false).ContentPadding(2).ButtonColorAndOpacity(FLinearColor(.74,.69,.59))
             .OnClicked_Lambda([Entry,Title,Status,PreviewImage,PreviewFallback,Selected,Photo]{
                *Selected=Entry.Name; Title->SetText(FText::FromString(Entry.Name));
                Status->SetText(FText::FromString(Entry.Status));
                PreviewImage->SetImage(Photo(Entry.Image));
                PreviewFallback->SetText(FText::FromString(Entry.Image.IsEmpty() ? Entry.Name : FString()));
                PreviewFallback->SetVisibility(Entry.Image.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed);
                return FReply::Handled();
             })[Card]]);
    }
    Place(530,393,365,2,SNew(SColorBlock).Color(Ink));
    Place(530,405,365,36,Label(bDeparted?TEXT("회수 완료"):TEXT("이번 의뢰"),19));
    if (bOrderTaken)
    {
        for (int32 I=0; I<RecoveryItems.Num(); ++I)
            Place(530,443+32*I,370,32,Label(RecoveryLine(I),15));
        if (RecoveryItems.Num()) Place(530,548,365,55,Label(RecoveryItems[0].Clue,14));
    }
    else Place(530,451,350,80,Label(TEXT("차량 옆 서류판에서 의뢰서를 확인하세요."),16));
    Place(52,576,365,35,Label(bDeparted?TEXT("[ I ]  근무 종료"):TEXT("[ I ]  닫기"),14));
    InventoryPanel=SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(0,0,0,.46)).Padding(24)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(960).HeightOverride(640)[Canvas]]];
    bPreviousInventoryCursor=Controller->bShowMouseCursor;
    Controller->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
    Controller->SetShowMouseCursor(true);
    GEngine->GameViewport->AddViewportWidgetContent(InventoryPanel.ToSharedRef(), 120);
    Controller->SetIgnoreMoveInput(true);
    Controller->SetIgnoreLookInput(true);
    SetInteractionPrompt();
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
        // Leave the entire potential recovery-item shelf clear in the two quest cabinets.
        const FVector Origin = Cabinet->GetActorLocation();
        const bool bReserveFloor = Origin.Equals(FVector(2249.1,77.14,8.72), 1);
        const bool bReserveShelf = Origin.Equals(FVector(34.83,1712,8.72), 1);
        const double Shelf = bTall ? 174.1 : 130.67;
        TArray<FVector> Slots = {FVector(-9,-8,0), FVector(9,8,0), FVector(0,0,Shelf)};
        if (bReserveFloor || bReserveShelf)
        {
            const double Z = bReserveFloor ? Shelf : 0;
            Slots = {FVector(-9,-8,Z), FVector(9,8,Z)};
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
                const int32 Index = Random.RandRange(0, Candidates.Num()-1);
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
            Prop->SetRelativeRotation(FRotator(0, Random.FRandRange(-6,6), 0));
            Cabinet->AddInstanceComponent(Prop);
            Prop->RegisterComponent();
        }
    }
}

void UAirportDoorInput::StartRecovery()
{
    const bool Book = FMath::RandBool();
    const bool Swap = FMath::RandBool();
    const bool Maintenance = FMath::RandBool();
    struct FPlacement { const TCHAR* Asset; const TCHAR* Name; const TCHAR* Clue; FVector Location; FVector ContainerCenter; bool Drawer; };
    const FPlacement Spots[] = {
        {Book?TEXT("Book"):TEXT("Figure"), Book?TEXT("낡은 책"):TEXT("청동 조각상"),
         Book?TEXT("녹색 표지 사이로 붉은 책갈피가 보인다."):TEXT("검은 받침 위에 선 작은 청동 인물상."),
         Maintenance?FVector(2237,88,8.73):FVector(26,1701,139.38),
         Maintenance?FVector(2222,77,127):FVector(61,1712,97),false},
        {Swap?TEXT("Badge"):TEXT("Tag"),Swap?TEXT("직원증"):TEXT("수하물표"),TEXT(""),
         FVector(1848,-211,61.18),FVector(1849,-222,63),true},
        {Swap?TEXT("Tag"):TEXT("Badge"),Swap?TEXT("수하물표"):TEXT("직원증"),TEXT(""),
         FVector(1474,1074,67.95),FVector(1485,1082,75),true}
    };
    for (const auto& Spot : Spots)
    {
        AAirportDoor* Door=nullptr;
        for (const auto& Weak : InteractionDoors)
        {
            auto* Candidate=Weak.Get();
            if (Candidate && Candidate->Leaves.Num() && Candidate->Leaves[0].BoxCenter.Equals(Spot.ContainerCenter,1.0))
            { Door=Candidate; break; }
        }
        UStaticMesh* Mesh = nullptr;
        if (const TObjectPtr<UStaticMesh>* Cached = CachedOrderMeshes.Find(Spot.Asset))
        {
            Mesh = Cached->Get();
        }
        if (!Mesh)
        {
            const FString Path=FString::Printf(TEXT("/Game/Airport/Current/SearchFurniture/Orders/SM_Order%s"),Spot.Asset);
            Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
            if (Mesh) CachedOrderMeshes.Add(Spot.Asset, Mesh);
        }
        if (!Door || !Mesh) break;
        auto* Actor=GetWorld()->SpawnActor<AStaticMeshActor>(Spot.Location,FRotator::ZeroRotator);
        if (!Actor) break;
        auto* Component=Actor->GetStaticMeshComponent();
        if (!Component) { Actor->Destroy(); break; }
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetStaticMesh(Mesh);
        Actor->SetActorEnableCollision(false);
        if (Spot.Drawer && Door->Leaves.IsValidIndex(0) && Door->Leaves[0].Pieces.IsValidIndex(0) && IsValid(Door->Leaves[0].Pieces[0]))
        {
            auto& Leaf=Door->Leaves[0];
            // Attach directly to the sliding tray so the pickup follows its full travel.
            Actor->AttachToActor(Leaf.Pieces[0],FAttachmentTransformRules::KeepWorldTransform);
        }
        RecoveryItems.Add({Spot.Name,Spot.Clue,Actor,Door});
    }
    if (RecoveryItems.Num()!=3)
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
    return FVector::DistSquared(Eye,Rear)<FMath::Square(210.f) &&
        FVector::DotProduct((Rear-Eye).GetSafeNormal(),View.Vector())>.88;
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
        if (RecoveryItems.IsValidIndex(0) && RecoveryItems[0].State==ERecoveryState::Held) return TEXT("[F]  인계 후 철수");
        for (const auto& Item : RecoveryItems) if (Item.State==ERecoveryState::Held) return TEXT("[F]  추가 회수품 인계");
        return {};
    }
    const int32 I=AimedRecovery();
    if (I==INDEX_NONE) return {};
    if (I>0) return FString::Printf(TEXT("[F]  %s 챙기기"),*RecoveryItems[I].Name);
    if (!bInspected) return ToolSlot==1?TEXT("[Q]  저주 검사"):TEXT("[1]  검사 도구 꺼내기");
    if (!bPurified) return ToolSlot==2?TEXT("[E]  저주 정화"):TEXT("저주 감지   ·   [2] 정화 도구");
    return ToolSlot==0?TEXT("[F]  정화된 분실물 회수"):TEXT("정화 완료   ·   장비 키로 맨손 전환");
}

FString UAirportDoorInput::CursedPropertyPrompt() const
{
    if (bUsingMainSystemCharacter || bMainSystemGameEnded || !bOrderTaken || bDeparted)
    {
        return {};
    }

    AActor* Target = FindAimedCursedProperty();
    if (!Target)
    {
        return {};
    }
    if (IsCursedPropertyPurified(Target))
    {
        return Target->ActorHasTag(TEXT("CursedPropertyCollected"))
            ? TEXT("이미 수집한 물건입니다")
            : TEXT("[F]  정화된 물건 수집");
    }
    if (!IsCursedPropertyInspected(Target))
    {
        return ToolSlot == 1 ? TEXT("[Q 길게]  5초 검사") : TEXT("[1]  검사 도구 선택");
    }
    return ToolSlot == 2 ? TEXT("[E 길게]  5초 정화") : TEXT("[2]  정화 도구 선택");
}

AActor* UAirportDoorInput::FindAimedCursedProperty() const
{
    if (!Controller.IsValid() || !GetWorld())
    {
        return nullptr;
    }

    FVector Eye;
    FRotator View;
    Controller->GetPlayerViewPoint(Eye, View);
    const FVector End = Eye + View.Vector() * CursedPropertyInteractionRange;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(CursedLostProperty), true, Controller->GetPawn());
    FHitResult Hit;
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params))
    {
        return nullptr;
    }

    AActor* HitActor = Hit.GetActor();
    return IsValid(HitActor) && HitActor->ActorHasTag(TEXT("CursedLostProperty")) ? HitActor : nullptr;
}

bool UAirportDoorInput::IsCursedPropertyInspected(AActor* Actor) const
{
    return IsValid(Actor) && InspectedCursedProperties.Contains(TWeakObjectPtr<AActor>(Actor));
}

bool UAirportDoorInput::IsCursedPropertyPurified(AActor* Actor) const
{
    return IsValid(Actor) && PurifiedCursedProperties.Contains(TWeakObjectPtr<AActor>(Actor));
}

void UAirportDoorInput::InspectRecovery()
{
    StartFieldHold(EFieldHoldAction::Inspect);
}

void UAirportDoorInput::PurifyRecovery()
{
    StartFieldHold(EFieldHoldAction::Purify);
}

void UAirportDoorInput::StartFieldHold(EFieldHoldAction Action)
{
    if (ActiveFieldHoldAction != EFieldHoldAction::None || bUsingMainSystemCharacter || bMainSystemGameEnded ||
        InventoryPanel || bHiding || bEntranceFading || bDeparted || !Controller.IsValid())
    {
        return;
    }

    if (!bOrderTaken)
    {
        ShowFieldMessage(TEXT("먼저 회수 의뢰서를 확인하세요."));
        return;
    }

    const int32 RequiredToolSlot = Action == EFieldHoldAction::Inspect ? 1 : 2;
    if (ToolSlot != RequiredToolSlot)
    {
        ShowFieldMessage(Action == EFieldHoldAction::Inspect
            ? TEXT("검사 도구를 먼저 들어주세요.")
            : TEXT("정화 도구를 먼저 들어주세요."));
        return;
    }

    AActor* Target = FindAimedCursedProperty();
    bool bUsesRecoveryItem = false;
    if (!Target && AimedRecovery() == 0 && RecoveryItems.IsValidIndex(0))
    {
        Target = RecoveryItems[0].Actor.Get();
        bUsesRecoveryItem = IsValid(Target);
    }
    if (!IsValid(Target))
    {
        return;
    }

    const bool bAlreadyInspected = bUsesRecoveryItem ? bInspected : IsCursedPropertyInspected(Target);
    const bool bAlreadyPurified = bUsesRecoveryItem ? bPurified : IsCursedPropertyPurified(Target);
    if (Action == EFieldHoldAction::Inspect && bAlreadyInspected)
    {
        ShowFieldMessage(TEXT("이미 검사한 분실물입니다."));
        return;
    }
    if (Action == EFieldHoldAction::Purify && !bAlreadyInspected)
    {
        ShowFieldMessage(TEXT("먼저 검사 도구로 검사하세요."));
        return;
    }
    if (Action == EFieldHoldAction::Purify && bAlreadyPurified)
    {
        ShowFieldMessage(TEXT("이미 정화되었습니다."));
        return;
    }

    ActiveFieldHoldAction = Action;
    ActiveFieldHoldKey = Action == EFieldHoldAction::Inspect ? EKeys::Q : EKeys::E;
    ActiveFieldHoldTarget = Target;
    bActiveFieldHoldUsesRecoveryItem = bUsesRecoveryItem;
    ActiveFieldHoldElapsed = 0.f;
    bPreviousFieldHoldMoveIgnored = Controller->IsMoveInputIgnored();
    Controller->SetIgnoreMoveInput(true);
    if (ACharacter* Character = Cast<ACharacter>(Controller->GetPawn()))
    {
        if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
        {
            Movement->StopMovementImmediately();
        }
    }
    SetInteractionPrompt(Action == EFieldHoldAction::Inspect
        ? TEXT("[Q]  검사 중") : TEXT("[E]  정화 중"));
}

void UAirportDoorInput::TickFieldHold(float DeltaSeconds)
{
    if (ActiveFieldHoldAction == EFieldHoldAction::None)
    {
        return;
    }

    AActor* Target = ActiveFieldHoldTarget.Get();
    if (!Controller.IsValid() || !IsValid(Target) || !Controller->IsInputKeyDown(ActiveFieldHoldKey))
    {
        CancelFieldHold();
        return;
    }

    const bool bStillAimed = bActiveFieldHoldUsesRecoveryItem
        ? AimedRecovery() == 0
        : FindAimedCursedProperty() == Target;
    if (!bStillAimed)
    {
        CancelFieldHold();
        return;
    }

    ActiveFieldHoldElapsed += DeltaSeconds;
    if (ActiveFieldHoldElapsed >= CursedPropertyHoldDuration)
    {
        CompleteFieldHold();
    }
}

void UAirportDoorInput::CompleteFieldHold()
{
    AActor* Target = ActiveFieldHoldTarget.Get();
    if (!IsValid(Target))
    {
        CancelFieldHold();
        return;
    }

    if (ActiveFieldHoldAction == EFieldHoldAction::Inspect)
    {
        if (bActiveFieldHoldUsesRecoveryItem)
        {
            bInspected = true;
        }
        else
        {
            InspectedCursedProperties.AddUnique(TWeakObjectPtr<AActor>(Target));
        }
        PlayFieldAction(1, FLinearColor(1.f,.26f,.04f));
        ShowFieldMessage(TEXT("저주받은 물건입니다"));
    }
    else if (ActiveFieldHoldAction == EFieldHoldAction::Purify)
    {
        if (bActiveFieldHoldUsesRecoveryItem)
        {
            bPurified = true;
        }
        else
        {
            PurifiedCursedProperties.AddUnique(TWeakObjectPtr<AActor>(Target));
        }
        PlayFieldAction(2, FLinearColor(.18f,.65f,1.f));
        if (ALostAndFoundGameState* LOFGameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
        {
            LOFGameState->NotifyItemPurified(Target);
        }
        ShowFieldMessage(TEXT("정화되었습니다"));
    }

    CancelFieldHold();
}

void UAirportDoorInput::CancelFieldHold()
{
    if (ActiveFieldHoldAction == EFieldHoldAction::None)
    {
        return;
    }

    ActiveFieldHoldAction = EFieldHoldAction::None;
    ActiveFieldHoldTarget.Reset();
    ActiveFieldHoldKey = FKey();
    bActiveFieldHoldUsesRecoveryItem = false;
    ActiveFieldHoldElapsed = 0.f;
    if (Controller.IsValid())
    {
        Controller->SetIgnoreMoveInput(bPreviousFieldHoldMoveIgnored);
    }
    bPreviousFieldHoldMoveIgnored = false;
    SetInteractionPrompt();
}

void UAirportDoorInput::ReleaseFieldHold()
{
    CancelFieldHold();
}

void UAirportDoorInput::ShowFieldMessage(const TCHAR* Message) const
{
    if (GEngine && Message)
    {
        GEngine->AddOnScreenDebugMessage(7831, 3.f, FColor(245, 238, 210), Message);
    }
}

float UAirportDoorInput::UpdateDetectorNeedle(float DeltaSeconds)
{
    UStaticMeshComponent* Needle = DetectorNeedle.Get();
    if (!Needle) return 0.f;

    float Signal = 0.f;
    float DesiredYaw = DetectorNeedleRest;
    if (!bPurified && !bHiding && !bEntranceFading && Controller.IsValid() && RecoveryItems.IsValidIndex(0))
    {
        const FRecoveryItem& Item = RecoveryItems[0];
        const AStaticMeshActor* Target = Item.Actor.Get();
        if (Target && Item.State == ERecoveryState::Missing)
        {
            FVector Eye;
            FRotator Aim;
            Controller->GetPlayerViewPoint(Eye, Aim);
            const FVector Offset = Target->GetActorLocation() - Eye;
            const float Distance = Offset.Length();
            if (Distance < DetectorRange && Offset.SizeSquared2D() > 64.f)
            {
                Signal = FMath::GetMappedRangeValueClamped(
                    FVector2D(DetectorRange, DetectorStableRange), FVector2D(.03f, 1.f), Distance);
                float Bearing = FMath::FindDeltaAngleDegrees(Aim.Yaw, Offset.Rotation().Yaw);
                // Hold the last side near the rear seam so small movements do not flip the needle.
                if (FMath::Abs(Bearing) > 172.f && FMath::Abs(DetectorNeedleYaw) <= DetectorNeedleStop)
                    Bearing = FMath::Sign(DetectorNeedleYaw) * 180.f;
                const float Time = GetWorld()->GetTimeSeconds();
                const float Drift = (FMath::Sin(Time * 5.f) * 7.f + FMath::Sin(Time * 13.f) * 3.f) * (1.f - Signal);
                DesiredYaw = FMath::Clamp(Bearing + Drift, -DetectorNeedleStop, DetectorNeedleStop);
            }
        }
    }
    DetectorNeedleYaw = FMath::FInterpTo(DetectorNeedleYaw, DesiredYaw, DeltaSeconds, 6.f + 8.f * Signal);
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
    if (bUsingMainSystemCharacter || bMainSystemGameEnded || InventoryPanel || bHiding || !FieldView.IsValid()) return;
    CancelFieldHold();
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

void UAirportDoorInput::SelectDetector()
{
    SwitchFieldTool(1);
}

void UAirportDoorInput::SelectPurifier()
{
    SwitchFieldTool(2);
}

void UAirportDoorInput::UseRecovery(int32 I)
{
    if (!RecoveryItems.IsValidIndex(I)) return;
    if (I==0 && !bPurified) return;
    if (I==0 && ToolSlot!=0) return;
    if (AStaticMeshActor* Actor = RecoveryItems[I].Actor.Get())
    {
        Actor->SetActorHiddenInGame(true);
    }
    RecoveryItems[I].State=ERecoveryState::Held;
    if (I==0)
    {
        if (ALostAndFoundGameState* LOFGameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
        {
            LOFGameState->RecordCursedItemRecovered();
        }
    }
}

AActor* UAirportDoorInput::FindAimedMainSystemInteractable(const FVector& Start, const FVector& Direction, const APawn* Pawn) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(MainSystemInteractable), false, Pawn);
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Direction * DoorInteractionRange, ECC_Visibility, Params))
    {
        return nullptr;
    }
    AActor* HitActor = Hit.GetActor();
    if (IsValid(HitActor) && HitActor->GetClass()->ImplementsInterface(ULostAndFoundInteractable::StaticClass()) &&
        ILostAndFoundInteractable::Execute_CanInteract(HitActor, const_cast<APawn*>(Pawn)))
    {
        return HitActor;
    }
    return nullptr;
}

void UAirportDoorInput::HandleMainSystemGameEnded(bool bPlayerWon, const FText& Message)
{
    if (bUsingMainSystemCharacter)
    {
        return;
    }
    bMainSystemGameEnded = true;
    CancelFieldHold();
    CloseInventory();
    LeaveHiding(true);
    CancelEntrance();
    SetInteractionPrompt();
    if (GEngine)
    {
        GEngine->AddOnScreenDebugMessage(-1, 8.f, bPlayerWon ? FColor::Green : FColor::Red,
            FString::Printf(TEXT("[%s] %s"), bPlayerWon ? TEXT("회수 완료") : TEXT("임무 실패"), *Message.ToString()));
    }
    if (Controller.IsValid())
    {
        Controller->SetShowMouseCursor(true);
        Controller->SetIgnoreMoveInput(true);
        Controller->SetIgnoreLookInput(true);
        Controller->SetInputMode(FInputModeUIOnly());
    }
}



