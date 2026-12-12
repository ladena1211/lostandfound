
#include "AirportIntroTruck.h"
#include "AirportDoor.h"
#include "AirportAtmosphere.h"
#include "Components/AudioComponent.h"
#include "MainSystem/LostAndFoundGameState.h"
#include "Materials/MaterialInterface.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "AirportIntroTruck"

namespace AirportIntro
{
constexpr float ChassisHeight = 138.f;
constexpr float MaxDriveSpeed = 725.f;
constexpr float MaxReverseSpeed = 210.f;
constexpr float ParkedSpeed = 31.f;
constexpr float MaxLaneOffset = 82.f;
constexpr float OpeningCruiseSpeed = 790.f;
constexpr float HeadlightIntensity = 11500.f;
constexpr float ParkingTolerance = 6.f;
constexpr float ArrivalHold = .7f;
constexpr float ArrivalFade = .55f;
const FVector ParkingCenter(-3535.f, -1215.f, 0.f);
const FVector TerminalEntry(-2660.f, -640.f, 145.f);
const FVector FallbackExit(-2940.f, -659.f, 0.f);
}

AAirportIntroTruck::AAirportIntroTruck()
{
    using namespace AirportIntro;

    PrimaryActorTick.bCanEverTick = true;
    AutoPossessPlayer = EAutoReceiveInput::Disabled;
    Chassis = CreateDefaultSubobject<UBoxComponent>(TEXT("ChassisCollision"));
    SetRootComponent(Chassis);
    Chassis->SetBoxExtent(FVector(362.f, 122.f, 126.f));
    Chassis->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Chassis->SetCollisionObjectType(ECC_WorldDynamic);
    Chassis->SetCanEverAffectNavigation(false);

    const auto ConfigureMesh = [this](UStaticMeshComponent* Mesh, const FVector& Position)
    {
        Mesh->SetupAttachment(Chassis);
        Mesh->SetRelativeLocation(Position);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
    };

    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TruckBody"));
    ConfigureMesh(Body, FVector(0, 0, -ChassisHeight));
    Windows = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TruckWindows"));
    ConfigureMesh(Windows, FVector(0, 0, -ChassisHeight));
    Windows->SetCastShadow(false);
    Lamps = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TruckLampLenses"));
    ConfigureMesh(Lamps, FVector(0, 0, -ChassisHeight));

    const FVector Axles[] = {
        FVector(239, -108, 51), FVector(239, 108, 51),
        FVector(-218, -108, 51), FVector(-218, 108, 51)
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Axles); ++Index)
    {
        const FName Name(*FString::Printf(TEXT("Wheel%d"), Index));
        UStaticMeshComponent* Wheel = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        ConfigureMesh(Wheel, Axles[Index] - FVector(0, 0, ChassisHeight));
        Wheels.Add(Wheel);
    }

    SteeringWheel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SteeringWheel"));
    ConfigureMesh(SteeringWheel, FVector(261, -58, 174 - ChassisHeight));

    DriverCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("DriverCamera"));
    DriverCamera->SetupAttachment(Chassis);
    DriverCamera->SetRelativeLocation(FVector(199, -56, 231 - ChassisHeight));
    DriverCamera->SetFieldOfView(94);
    DriverCamera->bUsePawnControlRotation = false;

    UPointLightComponent* CabLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("InstrumentLight"));
    CabLight->SetupAttachment(Chassis);
    CabLight->SetRelativeLocation(FVector(255, -47, 204 - ChassisHeight));
    CabLight->SetAttenuationRadius(105);
    CabLight->SetIntensity(8);
    CabLight->SetLightColor(FLinearColor(.76f, .92f, .85f));
    CabLight->SetCastShadows(false);

    for (int32 Side : { -1, 1 })
    {
        const FName Name = Side < 0 ? TEXT("HeadlightLeft") : TEXT("HeadlightRight");
        USpotLightComponent* Lamp = CreateDefaultSubobject<USpotLightComponent>(Name);
        Lamp->SetupAttachment(Chassis);
        Lamp->SetRelativeLocation(FVector(366, Side * 87.f, 111.f - ChassisHeight));
        Lamp->SetRelativeRotation(FRotator(-6, Side * 2.f, 0));
        Lamp->SetInnerConeAngle(13);
        Lamp->SetOuterConeAngle(29);
        Lamp->SetAttenuationRadius(4700);
        Lamp->SetIntensityUnits(ELightUnits::Candelas);
        Lamp->SetIntensity(HeadlightIntensity);
        Lamp->SetLightColor(FLinearColor(1.f, .91f, .77f));
        Lamp->SetVisibility(false);
        Headlights.Add(Lamp);
    }

    Route = CreateDefaultSubobject<USplineComponent>(TEXT("AirportDriveRoute"));
    Route->SetupAttachment(Chassis);
    Route->SetAbsolute(true, true, true);
}

void AAirportIntroTruck::BuildRoute()
{
    Route->ClearSplinePoints(false);
    const FVector RoutePoints[] = {
        {-13000, -4180, 0}, {-12500, -4000, 0}, {-10900, -3890, 0},
        {-9100, -3890, 0}, {-7700, -3865, 0}, {-6800, -3730, 0},
        {-6200, -3425, 0}, {-5600, -2825, 0}, {-5000, -1860, 0},
        {-4500, -1200, 0}, {-4200, -1070, 0}, {-3880, -1195, 0},
        {-3500, -1215, 0}, {-3370, -1215, 0}
    };
    for (const FVector& Point : RoutePoints)
    {
        Route->AddSplinePoint(Point, ESplineCoordinateSpace::World, false);
    }
    Route->UpdateSpline();
}

void AAirportIntroTruck::BeginPlay()
{
    Super::BeginPlay();
    BuildRoute();
    if (!bStartInTruck || GetNetMode() != NM_Standalone || !Body->GetStaticMesh())
    {
        SetActorTickEnabled(false);
        return;
    }
    const FVector Start = Route->GetLocationAtDistanceAlongSpline(0, ESplineCoordinateSpace::World);
    float Ground;
    if (!ResolveGround(Start, Ground))
    {
        SetActorTickEnabled(false);
        return;
    }
    SetActorLocationAndRotation(FVector(Start.X, Start.Y, Ground + AirportIntro::ChassisHeight),
        Route->GetRotationAtDistanceAlongSpline(0, ESplineCoordinateSpace::World), false, nullptr, ETeleportType::TeleportPhysics);

    EngineSound = AirportAudio::Attach(GetRootComponent(), TEXT("TruckEngine"), .55f);

    TArray<FSoftObjectPath> ClipboardAssets = {
        FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube")),
        FSoftObjectPath(TEXT("/Game/Airport/Current/BaggageSorting/Instances/MI_BS_PlatedMetal.MI_BS_PlatedMetal")),
        FSoftObjectPath(TEXT("/Game/Airport/Current/BaggageSorting/Instances/MI_BS_PaperTag.MI_BS_PaperTag"))
    };
    TWeakObjectPtr<AAirportIntroTruck> WeakThis(this);
    ClipboardPreloadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
        ClipboardAssets,
        FStreamableDelegate::CreateLambda([WeakThis]()
        {
            AAirportIntroTruck* Self = WeakThis.Get();
            if (!Self) return;
            Self->PreloadedCubeMesh = Cast<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube")).ResolveObject());
            Self->PreloadedMetalMat = Cast<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Airport/Current/BaggageSorting/Instances/MI_BS_PlatedMetal.MI_BS_PlatedMetal")).ResolveObject());
            Self->PreloadedPaperMat = Cast<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Airport/Current/BaggageSorting/Instances/MI_BS_PaperTag.MI_BS_PaperTag")).ResolveObject());
        }));
}

void AAirportIntroTruck::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bHasStarted)
    {
        StartWait += DeltaSeconds;
        APlayerController* Player = GetWorld()->GetFirstPlayerController();
        if (Player && Player->IsLocalController())
        {
            if (ACharacter* Character = Cast<ACharacter>(Player->GetPawn()))
            {
                TakeDriverSeat(*Player, *Character);
                return;
            }
        }
        if (StartWait > 4.f)
        {
            SetActorTickEnabled(false);
        }
        return;
    }

    APlayerController* Player = Driver.Get();
    if (!Player || Player->GetPawn() != this || bHasExited)
    {
        HidePrompt();
        if (UAudioComponent* Engine = EngineSound.Get()) Engine->FadeOut(1.6f, 0.f);
        SetActorTickEnabled(false);
        return;
    }

    if (!bAutomaticArrival && (Player->IsInputKeyDown(EKeys::W) || Player->IsInputKeyDown(EKeys::S)
        || Player->IsInputKeyDown(EKeys::A) || Player->IsInputKeyDown(EKeys::D)
        || Player->IsInputKeyDown(EKeys::SpaceBar) || !bWasEmpty))
    {
        const float Drive = float(Player->IsInputKeyDown(EKeys::W)) - float(Player->IsInputKeyDown(EKeys::S));
        const float Steering = float(Player->IsInputKeyDown(EKeys::D)) - float(Player->IsInputKeyDown(EKeys::A));
        const bool bBrake = Player->IsInputKeyDown(EKeys::SpaceBar);
        SetDriveInput(Drive, Steering, bBrake);
        bWasEmpty = Drive == 0 && Steering == 0 && !bBrake;
    }
    const float Duration = FMath::Min(DeltaSeconds, .1f);
    DriveTime += Duration;
    for (float TimeLeft = Duration; TimeLeft > UE_KINDA_SMALL_NUMBER;)
    {
        const float Step = FMath::Min(TimeLeft, .02f);
        MoveTruck(Step);
        TimeLeft -= Step;
    }
    UpdateCab(DeltaSeconds);
    if (UAudioComponent* Engine = EngineSound.Get()) Engine->SetPitchMultiplier(FMath::GetMappedRangeValueClamped(FVector2D(0.f, 900.f), FVector2D(.82f, 1.35f), FMath::Abs(Speed)));
    if (bAutomaticArrival)
    {
        if (ArrivalTime == 0.f && (Player->WasInputKeyJustPressed(EKeys::SpaceBar) || Player->WasInputKeyJustPressed(EKeys::Enter)))
        {
            SkipIntro();
            return;
        }
        UpdateArrival(Duration);
        return;
    }
    bCanStepOut = CanExitTruck();
    if (Player->WasInputKeyJustPressed(EKeys::E))
    {
        ExitTruck();
    }
}

void AAirportIntroTruck::SetDriveInput(float Throttle, float Steering, bool bBrake)
{
    ThrottleInput = FMath::Clamp(Throttle, -1.0f, 1.0f);
    SteeringInput = FMath::Clamp(Steering, -1.0f, 1.0f);
    bBrakeInput = bBrake;
}

void AAirportIntroTruck::TakeDriverSeat(APlayerController& Player, ACharacter& Character)
{
    Driver = &Player;
    WalkingCharacter = &Character;
    Character.GetCharacterMovement()->StopMovementImmediately();
    Character.SetActorEnableCollision(false);
    Character.SetActorHiddenInGame(true);
    Player.Possess(this);
    if (Player.GetPawn() != this)
    {
        Character.SetActorHiddenInGame(false);
        Character.SetActorEnableCollision(true);
        Driver.Reset();
        WalkingCharacter.Reset();
        SetActorTickEnabled(false);
        return;
    }
    Player.SetControlRotation(GetActorRotation());
    for (USpotLightComponent* Lamp : Headlights)
    {
        if (bAutomaticArrival)
        {
            Lamp->SetIntensity(AirportIntro::HeadlightIntensity * .32f);
        }
        Lamp->SetVisibility(true);
    }
    bHasStarted = true;
    bWasEmpty = true;
    if (bAutomaticArrival)
    {
        if (APlayerCameraManager* Camera = Player.PlayerCameraManager)
        {
            Camera->StartCameraFade(1.f, 0.f, 1.1f, FLinearColor::Black, false);
        }
        ShowPrompt();
        UE_LOG(LogTemp, Display, TEXT("Airport intro: automatic departure"));
    }
    else
    {
        ShowPrompt();
    }
}

bool AAirportIntroTruck::ResolveGround(const FVector& Position, float& Height) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(AirportTruckGround), true, this);
    Params.AddIgnoredActor(WalkingCharacter.Get());
    const FVector FloorProbe(Position.X, Position.Y, 42);
    if (!GetWorld()->LineTraceSingleByChannel(Hit, FloorProbe, FloorProbe - FVector(0, 0, 175), ECC_Visibility, Params)
        || Hit.ImpactNormal.Z < .73f)
    {
        return false;
    }
    Height = Hit.ImpactPoint.Z;
    return true;
}

void AAirportIntroTruck::MoveTruck(float Dt)
{
    using namespace AirportIntro;
    const float RouteLength = Route->GetSplineLength();
    const float Remaining = RouteLength - Distance;
    const float ApproachSpeed = FMath::Lerp(255.f, MaxDriveSpeed, FMath::SmoothStep(0.f, 1500.f, Remaining));
    if (bAutomaticArrival)
    {
        if (DriveTime < .65f || Remaining <= ParkingTolerance || ArrivalTime > 0.f)
        {
            Speed = 0.f;
            return;
        }
        const float Yaw = Route->GetRotationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World).Yaw;
        const float Ahead = Route->GetRotationAtDistanceAlongSpline(
            FMath::Min(Distance + 680.f, RouteLength), ESplineCoordinateSpace::World).Yaw;
        const float Bend = FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, Ahead));
        const float CornerSpeed = FMath::Lerp(OpeningCruiseSpeed, 385.f, FMath::SmoothStep(4.f, 52.f, Bend));
        const float StopSpeed = FMath::Sqrt(2.f * 133.f * Remaining);
        const float TargetSpeed = FMath::Min(CornerSpeed, StopSpeed);
        Speed = FMath::FInterpConstantTo(Speed, TargetSpeed, Dt, TargetSpeed > Speed ? 175.f : 235.f);
    }
    else
    {
        const float RequestedSpeed = ThrottleInput >= 0.f ? ThrottleInput * ApproachSpeed : ThrottleInput * MaxReverseSpeed;
        const float Rate = bBrakeInput ? 630.f : FMath::IsNearlyZero(ThrottleInput) ? 142.f : 245.f;
        Speed = FMath::FInterpConstantTo(Speed, bBrakeInput ? 0.f : RequestedSpeed, Dt, Rate);
    }
    const float NextDistance = FMath::Clamp(Distance + Speed * Dt, 0.f, RouteLength);
    if (FMath::IsNearlyEqual(Distance, NextDistance))
    {
        if ((Speed > 0.f && Distance >= RouteLength - .1f) || (Speed < 0.f && Distance <= .1f))
        {
            Speed = 0.f;
        }
        return;
    }

    const FRotator Tangent = Route->GetRotationAtDistanceAlongSpline(NextDistance, ESplineCoordinateSpace::World);
    const float LaneLimit = FMath::Lerp(39.f, MaxLaneOffset, FMath::SmoothStep(250.f, 1450.f, Remaining));
    const float DesiredOffset = bAutomaticArrival ? 0.f
        : FMath::Clamp(LateralPosition + SteeringInput * Speed * Dt * .29f, -LaneLimit, LaneLimit);
    FRotator NextRotation(0.f, Tangent.Yaw, 0.f);
    FVector Next = Route->GetLocationAtDistanceAlongSpline(NextDistance, ESplineCoordinateSpace::World);
    Next += NextRotation.RotateVector(FVector(0, DesiredOffset, 0));
    const float Turn = FMath::FInterpTo(HeadingOffset, FMath::IsNearlyZero(DesiredOffset - LateralPosition, .01f)
        ? 0.f : SteeringInput * 12.f, Dt, 5.f);
    NextRotation.Yaw += Turn;

    float Height;
    if (!ResolveGround(Next, Height))
    {
        Speed = 0.f;
        bObstructed = true;
        return;
    }
    Next.Z = FMath::FInterpTo(GetActorLocation().Z, Height + ChassisHeight, Dt, 5.f);

    FCollisionQueryParams Params(SCENE_QUERY_STAT(AirportTruckChassis), false, this);
    Params.AddIgnoredActor(WalkingCharacter.Get());
    FCollisionObjectQueryParams Solids;
    Solids.AddObjectTypesToQuery(ECC_WorldStatic);
    Solids.AddObjectTypesToQuery(ECC_WorldDynamic);
    FHitResult Block;
    const FCollisionShape Shape = FCollisionShape::MakeBox(FVector(355, 118, 116));
    if (GetWorld()->SweepSingleByObjectType(Block, GetActorLocation(), Next, NextRotation.Quaternion(), Solids, Shape, Params)
        && (Block.bStartPenetrating || Block.ImpactNormal.Z < .65f))
    {
        Speed = 0.f;
        bObstructed = true;
        return;
    }

    bObstructed = false;
    SetActorLocationAndRotation(Next, NextRotation, false, nullptr, ETeleportType::TeleportPhysics);
    WheelSpin = FMath::UnwindDegrees(WheelSpin + FMath::RadiansToDegrees((NextDistance - Distance) / 51.f));
    Distance = NextDistance;
    LateralPosition = DesiredOffset;
    HeadingOffset = Turn;
    if (Distance >= RouteLength - .1f)
    {
        Speed = 0.f;
    }
}

void AAirportIntroTruck::UpdateCab(float Dt)
{
    if (bAutomaticArrival)
    {
        using namespace AirportIntro;
        const float Remaining = Route->GetSplineLength() - Distance;
        const float Yaw = GetActorRotation().Yaw;
        const float Ahead = Route->GetRotationAtDistanceAlongSpline(
            Distance + FMath::Min(Remaining, 460.f), ESplineCoordinateSpace::World).Yaw;
        const float Bend = FMath::FindDeltaAngleDegrees(Yaw, Ahead);
        const float EntranceYaw = (TerminalEntry - GetActorLocation()).Rotation().Yaw;
        const float LookIntoBend = FMath::Clamp(Bend * .36f, -11.f, 11.f);
        const float LookAtEntrance = FMath::Clamp(FMath::FindDeltaAngleDegrees(Yaw, EntranceYaw), -22.f, 22.f);
        const float TurnToEntrance = 1.f - FMath::SmoothStep(45.f, 1150.f, Remaining);
        const float SpeedAlpha = FMath::Clamp(Speed / OpeningCruiseSpeed, 0.f, 1.f);
        const float Bob = (FMath::Sin(Distance / 49.f) * .65f + FMath::Sin(Distance / 113.f) * .35f) * SpeedAlpha;
        const float Roll = FMath::Clamp(-Bend * SpeedAlpha * .065f, -1.65f, 1.65f);
        const FRotator TargetRotation(FMath::Lerp(-3.5f, -1.8f, TurnToEntrance) + Bob * .17f,
            FMath::Lerp(LookIntoBend, LookAtEntrance, TurnToEntrance), Roll);
        CabRotation = FMath::RInterpTo(CabRotation, TargetRotation, Dt, 2.8f);
        DriverCamera->SetRelativeLocation(FVector(199, -56, 231 - ChassisHeight + Bob));
        DriverCamera->SetRelativeRotation(CabRotation);

        const float SteeringAngle = FMath::Clamp(Bend * .37f * SpeedAlpha, -16.f, 16.f);
        SteeringWheel->SetRelativeRotation(FRotator(0.f, 0.f, SteeringAngle * 4.f));
        for (int32 Index = 0; Index < Wheels.Num(); ++Index)
        {
            Wheels[Index]->SetRelativeRotation(FRotator(WheelSpin, Index < 2 ? SteeringAngle : 0.f, 0.f));
        }
        const float LampOn = FMath::Lerp(.32f, 1.f, FMath::SmoothStep(.05f, 1.f, DriveTime));
        const float ApproachDim = FMath::Lerp(.20f, 1.f, FMath::SmoothStep(100.f, 2350.f, Remaining));
        const float ParkingDim = FMath::Lerp(1.f, .65f, FMath::SmoothStep(.12f, .9f, ArrivalTime));
        for (USpotLightComponent* Lamp : Headlights)
        {
            Lamp->SetIntensity(HeadlightIntensity * LampOn * ApproachDim * ParkingDim);
        }
        return;
    }

    for (int32 Index = 0; Index < Wheels.Num(); ++Index)
    {
        Wheels[Index]->SetRelativeRotation(FRotator(WheelSpin, Index < 2 ? HeadingOffset * 1.45f : 0.f, 0.f));
    }
    SteeringWheel->SetRelativeRotation(FRotator(0, 0, SteeringInput * 76.f));
    if (APlayerController* Player = Driver.Get())
    {
        float LookX = 0, LookY = 0;
        Player->GetInputMouseDelta(LookX, LookY);
        LookYaw = FMath::Clamp(LookYaw + LookX * .25f, -68.f, 68.f);
        LookPitch = FMath::Clamp(LookPitch - LookY * .25f, -26.f, 21.f);
    }

    const float T = GetWorld()->GetTimeSeconds();
    const float S = FMath::Clamp(FMath::Abs(Speed) / AirportIntro::MaxDriveSpeed, 0.f, 1.f);
    DriverCamera->SetRelativeLocation(FVector(199, -56, 231 - AirportIntro::ChassisHeight + S * .55f * FMath::Sin(T * 18.f)));
    DriverCamera->SetRelativeRotation(FRotator(LookPitch - 3.f + S * .28f * FMath::Sin(T * 13.f), LookYaw, HeadingOffset * -.09f));
}

void AAirportIntroTruck::UpdateArrival(float DeltaSeconds)
{
    using namespace AirportIntro;
    BlockedTime = bObstructed ? BlockedTime + DeltaSeconds : 0.f;
    const bool bParked = Route->GetSplineLength() - Distance <= ParkingTolerance && Speed <= ParkedSpeed;
    if (ArrivalTime == 0.f && !bParked && BlockedTime < 2.f && DriveTime < 50.f)
    {
        return;
    }

    const float PreviousTime = ArrivalTime;
    ArrivalTime += DeltaSeconds;
    if (PreviousTime < ArrivalHold && ArrivalTime >= ArrivalHold)
    {
        if (APlayerController* DriverController = Driver.Get())
        {
            if (APlayerCameraManager* Camera = DriverController->PlayerCameraManager)
            {
                Camera->StartCameraFade(0.f, 1.f, ArrivalFade, FLinearColor::Black, false, true);
            }
        }
        UE_LOG(LogTemp, Display, TEXT("Airport intro: %s after %.1f s (%.0f/%.0f cm)"),
            bParked ? TEXT("parked at terminal") : TEXT("recovering to entrance"),
            DriveTime, Distance, Route->GetSplineLength());
    }
    if (ArrivalTime >= ArrivalHold + ArrivalFade + .04f)
    {
        ExitTruck();
    }
}

void AAirportIntroTruck::SkipIntro()
{
    using namespace AirportIntro;
    const float RouteLength = Route->GetSplineLength();
    Distance = RouteLength;
    Speed = 0.f;
    FVector EndPos = Route->GetLocationAtDistanceAlongSpline(RouteLength, ESplineCoordinateSpace::World);
    FRotator EndRot = Route->GetRotationAtDistanceAlongSpline(RouteLength, ESplineCoordinateSpace::World);
    EndRot.Pitch = 0.f;
    EndRot.Roll = 0.f;
    float Ground = EndPos.Z;
    if (ResolveGround(EndPos, Ground))
    {
        EndPos.Z = Ground + ChassisHeight;
    }
    else
    {
        EndPos.Z = GetActorLocation().Z;
    }
    SetActorLocationAndRotation(EndPos, EndRot, false, nullptr, ETeleportType::TeleportPhysics);
    ArrivalTime = ArrivalHold + ArrivalFade + .05f;
    UE_LOG(LogTemp, Display, TEXT("Airport intro: skipped by player"));
    ExitTruck();
}

bool AAirportIntroTruck::CanExitTruck() const
{
    using namespace AirportIntro;
    if (!bHasStarted || bHasExited || FMath::Abs(Speed) > ParkedSpeed)
    {
        return false;
    }
    const FVector Position = GetActorLocation();
    const float Angle = FMath::Abs(FMath::FindDeltaAngleDegrees(0.f, GetActorRotation().Yaw));
    if (Angle >= 11.f)
    {
        return false;
    }
    const float Yaw = FMath::DegreesToRadians(Angle);
    const float LengthOverhang = 371.f * FMath::Cos(Yaw) + 154.f * FMath::Sin(Yaw);
    const float WidthOverhang = 371.f * FMath::Sin(Yaw) + 154.f * FMath::Cos(Yaw);
    return FMath::Abs(Position.X - ParkingCenter.X) + LengthOverhang <= 575.f
        && FMath::Abs(Position.Y - ParkingCenter.Y) + WidthOverhang <= 200.f;
}

bool AAirportIntroTruck::FindExit(FVector& Exit) const
{
    const ACharacter* Character = WalkingCharacter.Get();
    if (!Character)
    {
        return false;
    }
    const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
    const FCollisionShape BodyShape = FCollisionShape::MakeCapsule(
        Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());

    const FVector EntranceSpots[] = {
        GetActorTransform().TransformPosition(FVector(160, 252, 0)),
        GetActorTransform().TransformPosition(FVector(200, 248, 0)),
        AirportIntro::FallbackExit,
        AirportIntro::FallbackExit + FVector(-90, 0, 0),
        AirportIntro::FallbackExit + FVector(-60, 85, 0)
    };
    const FVector TruckSpots[] = {
        GetActorTransform().TransformPosition(FVector(203, 187, 0)),
        GetActorTransform().TransformPosition(FVector(430, 45, 0)),
        GetActorTransform().TransformPosition(FVector(203, -184, 0)),
        AirportIntro::FallbackExit
    };
    const TArrayView<const FVector> Spots = bAutomaticArrival
        ? MakeArrayView(EntranceSpots) : MakeArrayView(TruckSpots);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(AirportTruckExit), false, Character);
    for (FVector Spot : Spots)
    {
        float Floor;
        if (!ResolveGround(Spot, Floor))
        {
            continue;
        }
        Spot.Z = Floor + Capsule->GetScaledCapsuleHalfHeight() + 3.f;
        if (!GetWorld()->OverlapBlockingTestByChannel(Spot, FQuat::Identity, ECC_Pawn, BodyShape, Params))
        {
            Exit = Spot;
            return true;
        }
    }
    return false;
}

bool AAirportIntroTruck::ExitTruck()
{
    APlayerController* Player = Driver.Get();
    ACharacter* Character = WalkingCharacter.Get();
    FVector Exit;
    const bool bCanLeave = bAutomaticArrival
        ? ArrivalTime >= AirportIntro::ArrivalHold + AirportIntro::ArrivalFade
        : CanExitTruck();
    if (!bCanLeave || !Player || Player->GetPawn() != this || !Character)
    {
        return false;
    }
    if (!FindExit(Exit))
    {
        if (!bAutomaticArrival)
        {
            return false;
        }
        Exit = Character->GetActorLocation();
    }

    FRotator Facing = (AirportIntro::TerminalEntry - Exit).Rotation();
    Facing.Pitch = 0;
    Character->SetActorLocationAndRotation(Exit, Facing, false, nullptr, ETeleportType::TeleportPhysics);
    Character->SetActorHiddenInGame(false);
    Character->SetActorEnableCollision(true);
    Player->Possess(Character);
    UStaticMesh* Cube = PreloadedCubeMesh ? PreloadedCubeMesh.Get()
        : LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* MetalMat = PreloadedMetalMat ? PreloadedMetalMat.Get()
        : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Airport/Current/BaggageSorting/Instances/MI_BS_PlatedMetal"));
    UMaterialInterface* PaperMat = PreloadedPaperMat ? PreloadedPaperMat.Get()
        : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Airport/Current/BaggageSorting/Instances/MI_BS_PaperTag"));
    auto Plate = [&](FVector Position, FVector Size, UMaterialInterface* Material)
    {
        auto* Mesh = NewObject<UStaticMeshComponent>(this);
        Mesh->SetupAttachment(Chassis);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetStaticMesh(Cube);
        Mesh->SetRelativeLocation(Position);
        Mesh->SetRelativeScale3D(Size / 100.f);
        if (Material)
        {
            Mesh->SetMaterial(0, Material);
        }
        Mesh->RegisterComponent();
        return Mesh;
    };
    Plate(FVector(160,126,6), FVector(37,4,48), MetalMat);
    auto* Sheet = Plate(FVector(160,128.5,6), FVector(32,0.7,42), PaperMat);
    Plate(FVector(160,129.2,25), FVector(13,1.3,3), MetalMat);
    if (UAirportDoorInput* DoorInput = GetWorld()->GetSubsystem<UAirportDoorInput>())
    {
        DoorInput->RegisterOrderSheet(Sheet);
    }
    if (Sheet)
    {
        Player->SetControlRotation((Sheet->GetComponentLocation()-Character->GetPawnViewLocation()).Rotation());
    }
    if (bAutomaticArrival)
    {
        if (APlayerCameraManager* Camera = Player->PlayerCameraManager)
        {
            Camera->StartCameraFade(1.f, 0.f, .72f, FLinearColor::Black, false);
        }
        UE_LOG(LogTemp, Display, TEXT("Airport intro: walking control at %s"), *Exit.ToCompactString());
    }
    bHasExited = true;
    SetActorTickEnabled(false);
    for (USpotLightComponent* Lamp : Headlights)
    {
        Lamp->SetVisibility(false);
    }
    HidePrompt();
    if (ALostAndFoundGameState* LOFGameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
    {
        LOFGameState->StartHazards();
    }
    return true;
}

FText AAirportIntroTruck::Prompt() const
{
    if (bAutomaticArrival)
    {
        return LOCTEXT("AutoArrival", "폐공항 진입 중");
    }
    if (bCanStepOut)
    {
        return LOCTEXT("Parked", "PARKED  ·  E  Exit truck");
    }
    if (bObstructed)
    {
        return LOCTEXT("Blocked", "PATH BLOCKED  ·  S  Reverse");
    }
    const bool bApproaching = Route->GetSplineLength() - Distance < 1800.f;
    return FText::Format(bApproaching
        ? LOCTEXT("Approach", "TERMINAL 01  ·  Yellow bay     {0} km/h")
        : LOCTEXT("Drive", "AIRPORT ACCESS ROAD     {0} km/h"), FText::AsNumber(FMath::RoundToInt(GetSpeedKmh())));
}

FText AAirportIntroTruck::ControlsPrompt() const
{
    if (bAutomaticArrival)
    {
        return LOCTEXT("SkipIntro", "Space / Enter   건너뛰기");
    }
    return bCanStepOut
        ? LOCTEXT("Walk", "Follow the marked walkway to the terminal.")
        : LOCTEXT("Controls", "W / S   Drive     A / D   Steer     Space   Brake");
}

void AAirportIntroTruck::ShowPrompt()
{
    if (!GEngine->GameViewport || Overlay.IsValid())
    {
        return;
    }
    static const auto Font = MakeShared<FCompositeFont>(NAME_None,
        FPaths::ProjectContentDir() / TEXT("AirportMenuUI/MenuSans.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    Overlay = SNew(SOverlay)
        + SOverlay::Slot()
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Bottom)
        .Padding(FMargin(0, 0, 0, 32))
        [
            SNew(SBorder)
            .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.012f,.018f,.019f))
            .Padding(FMargin(18, 9))
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [
                    SNew(STextBlock).Font(FSlateFontInfo(Font, 15))
                        .ColorAndOpacity(FLinearColor(.91f, .93f, .87f))
                        .Text(TAttribute<FText>::Create(TAttribute<FText>::FGetter::CreateUObject(this, &AAirportIntroTruck::Prompt)))
                ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 0)
                [
                    SNew(STextBlock).Font(FSlateFontInfo(Font, 14))
                        .ColorAndOpacity(FLinearColor(.91f,.70f,.43f))
                        .Text(TAttribute<FText>::Create(TAttribute<FText>::FGetter::CreateUObject(this, &AAirportIntroTruck::ControlsPrompt)))
                ]
            ]
        ];
    GEngine->GameViewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 12);
}

void AAirportIntroTruck::HidePrompt()
{
    if (Overlay.IsValid() && GEngine->GameViewport)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
    }
    Overlay.Reset();
}

void AAirportIntroTruck::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (ClipboardPreloadHandle.IsValid())
    {
        ClipboardPreloadHandle->ReleaseHandle();
        ClipboardPreloadHandle.Reset();
    }
    if (bHasStarted && !bHasExited)
    {
        if (ACharacter* Character = WalkingCharacter.Get())
        {
            Character->SetActorHiddenInGame(false);
            Character->SetActorEnableCollision(true);
        }
    }
    HidePrompt();
    Super::EndPlay(EndPlayReason);
}

#undef LOCTEXT_NAMESPACE

