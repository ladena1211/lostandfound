#include "AirportAtmosphere.h"
#include "AirportDoor.h"
#include "AirportMainMenu.h"
#include "AirportRunFlow.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "MainSystem/AirportDebugSwitches.h"
#include "MainSystem/AirportPsychologySubsystem.h"
#include "MainSystem/LostAndFoundGhostHazard.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
constexpr float WalkStepLength = 150.f;
constexpr float RunStepLength = 190.f;
constexpr float StutterLength = .85f;
constexpr float SilhouetteCenterZ = 215.f;

UAirportAtmosphere* FindAtmosphere(const UObject* Context)
{
    return Context->GetWorld()->GetSubsystem<UAirportAtmosphere>();
}

FVector DoorCenter(const AAirportDoor& Door)
{
    if (Door.Leaves.IsEmpty()) return Door.GetActorLocation();
    return Door.Leaves[0].Motion(0.f).TransformPosition(Door.Leaves[0].BoxCenter);
}
}

void AirportAudio::Play(const UObject* Context, const TCHAR* Name, float Volume, float Pitch)
{
    UAirportAtmosphere* Atmosphere = FindAtmosphere(Context);
    if (USoundBase* Sound = Atmosphere ? Atmosphere->FindSound(Name) : nullptr)
        UGameplayStatics::PlaySound2D(Atmosphere, Sound, Volume, Pitch);
}

UAudioComponent* AirportAudio::PlayAt(const UObject* Context, const TCHAR* Name, const FVector& Location, float Volume, float Pitch)
{
    UAirportAtmosphere* Atmosphere = FindAtmosphere(Context);
    USoundBase* Sound = Atmosphere ? Atmosphere->FindSound(Name) : nullptr;
    return Sound
        ? UGameplayStatics::SpawnSoundAtLocation(Atmosphere, Sound, Location, FRotator::ZeroRotator, Volume, Pitch, 0.f, Atmosphere->GetAttenuation())
        : nullptr;
}

UAudioComponent* AirportAudio::Attach(USceneComponent* Parent, const TCHAR* Name, float Volume)
{
    UAirportAtmosphere* Atmosphere = FindAtmosphere(Parent);
    USoundBase* Sound = Atmosphere ? Atmosphere->FindSound(Name) : nullptr;
    return Sound
        ? UGameplayStatics::SpawnSoundAttached(Sound, Parent, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
            true, Volume, 1.f, 0.f, Atmosphere->GetAttenuation())
        : nullptr;
}

void AirportAudio::DoorMoved(const AAirportDoor& Door, bool bOpening)
{
    const bool bDrawer = Door.ActorHasTag(TEXT("SearchDrawer"));
    const bool bCabinet = Door.ActorHasTag(TEXT("SearchCabinet"))
        || Door.ActorHasTag(TEXT("LockerDoors"))
        || Door.ActorHasTag(TEXT("HideLocker"));

    const TCHAR* SoundName = bDrawer ? TEXT("DrawerMove") : bCabinet ? TEXT("CabinetMove") : TEXT("DoorMove");
    const float Volume = bDrawer ? .8f : 1.f;
    const float Pitch = FMath::FRandRange(.93f, 1.06f) * (bOpening ? 1.f : .92f);
    PlayAt(&Door, SoundName, DoorCenter(Door), Volume, Pitch);
}

bool UAirportAtmosphere::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UAirportAtmosphere::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UAirportAtmosphere, STATGROUP_Tickables);
}

void UAirportAtmosphere::Deinitialize()
{
    for (TPair<FName, FBed>& Entry : Beds)
    {
        if (UAudioComponent* Component = Entry.Value.Component.Get()) Component->Stop();
    }
    Beds.Reset();
    Sounds.Reset();
    Super::Deinitialize();
}

USoundBase* UAirportAtmosphere::FindSound(const TCHAR* Name)
{
    if (const TObjectPtr<USoundBase>* Cached = Sounds.Find(Name)) return Cached->Get();

    USoundBase* Sound = LoadObject<USoundBase>(nullptr,
        *FString::Printf(TEXT("/Game/Airport/Current/Audio/S_%s.S_%s"), Name, Name));
    if (!Sound) UE_LOG(LogTemp, Warning, TEXT("Airport audio missing: S_%s"), Name);
    Sounds.Add(Name, Sound);
    return Sound;
}

USoundAttenuation* UAirportAtmosphere::GetAttenuation()
{
    if (!Attenuation)
    {
        Attenuation = NewObject<USoundAttenuation>(this);
        FSoundAttenuationSettings& Settings = Attenuation->Attenuation;
        Settings.bAttenuate = true;
        Settings.bSpatialize = true;
        Settings.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
        Settings.dBAttenuationAtMax = -46.f;
        Settings.AttenuationShapeExtents = FVector(160.f, 0.f, 0.f);
        Settings.FalloffDistance = 2600.f;
        Settings.bAttenuateWithLPF = true;
        Settings.LPFRadiusMin = 500.f;
        Settings.LPFRadiusMax = 2600.f;
        Settings.LPFFrequencyAtMin = 20000.f;
        Settings.LPFFrequencyAtMax = 1400.f;
        Settings.bEnableOcclusion = true;
        Settings.OcclusionTraceChannel = ECC_Visibility;
        Settings.OcclusionLowPassFilterFrequency = 1500.f;
        Settings.OcclusionVolumeAttenuation = .75f;
        Settings.OcclusionInterpolationTime = .15f;
    }
    return Attenuation;
}

void UAirportAtmosphere::SetBed(FName Name, float Target, float DeltaSeconds, float Speed, float Pitch)
{
    FBed& Bed = Beds.FindOrAdd(Name);
    Bed.Volume = FMath::FInterpConstantTo(Bed.Volume, Target, DeltaSeconds, Speed);

    UAudioComponent* Component = Bed.Component.Get();
    if (Bed.Volume <= .001f)
    {
        if (Component) Component->Stop();
        Bed.Component.Reset();
        return;
    }

    if (!Component)
    {
        if (USoundBase* Sound = FindSound(*Name.ToString()))
            Component = UGameplayStatics::SpawnSound2D(this, Sound, Bed.Volume, Pitch, 0.f, nullptr, false, true);
        Bed.Component = Component;
    }

    if (Component)
    {
        Component->SetVolumeMultiplier(Bed.Volume);
        Component->SetPitchMultiplier(Pitch);
    }
}

bool UAirportAtmosphere::FindPlayer(FVector& Eye, FRotator& View) const
{
    const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
    if (!Controller || !Controller->GetPawn()) return false;
    Controller->GetPlayerViewPoint(Eye, View);
    return true;
}

void UAirportAtmosphere::Tick(float DeltaSeconds)
{
    UWorld* World = GetWorld();
    if (World->GetAuthGameMode<AAirportMenuMode>())
    {
        SetBed(TEXT("AmbOutdoor"), .45f, DeltaSeconds, .3f);
        SetBed(TEXT("PowerHum"), .10f, DeltaSeconds, .1f);
        return;
    }

    UAirportDoorInput& Input = *World->GetSubsystem<UAirportDoorInput>();
    UAirportPsychologySubsystem& Psych = *World->GetSubsystem<UAirportPsychologySubsystem>();
    TickBeds(Input, Psych, DeltaSeconds);

    const APlayerController* Controller = World->GetFirstPlayerController();
    if (!Controller || !Cast<ACharacter>(Controller->GetPawn())) return;

    const bool bInside = Psych.IsPlayerInsideBuilding();
    TickTension(Input, Psych, DeltaSeconds);
    TickSilhouette(DeltaSeconds);
    if (Psych.IsEndingActive() || Input.IsDeparted()) return;

    TickBody(Input, Psych, DeltaSeconds);
    if (bInside) TickOmens(Input, Psych, DeltaSeconds);
}

void UAirportAtmosphere::TickBeds(const UAirportDoorInput& Input, const UAirportPsychologySubsystem& Psych, float DeltaSeconds)
{
    const bool bEnding = Psych.IsEndingActive();
    const bool bInside = Psych.IsPlayerInsideBuilding();
    const EAirportAnomalyType Anomaly = Psych.GetActiveAnomaly();
    const bool bHush = bInside && Anomaly == EAirportAnomalyType::None && Psych.GetSecondsToNextAnomaly() < 4.f;

    float Level = 1.f;
    if (bEnding) Level = 0.f;
    else if (bHush) Level = .12f;
    else if (Anomaly == EAirportAnomalyType::DarkWhisper) Level = .35f;
    else if (Input.IsHiding()) Level = .55f;

    const float FadeSpeed = bHush || bEnding ? .32f : .25f;
    const float Outdoor = bInside ? .05f : .60f;
    const float Indoor = bInside ? .50f + .22f * Tension : 0.f;
    const float Hum = bInside && Psych.IsPowerGridOn() ? .13f : 0.f;
    const bool bFlicker = !bEnding && Anomaly == EAirportAnomalyType::LightFlicker;
    const bool bBroadcast = !bEnding && Anomaly == EAirportAnomalyType::LightBroadcast;

    SetBed(TEXT("AmbOutdoor"), Level * Outdoor, DeltaSeconds, FadeSpeed);
    SetBed(TEXT("AmbIndoor"), Level * Indoor, DeltaSeconds, FadeSpeed);
    SetBed(TEXT("PowerHum"), Level * Hum, DeltaSeconds, .4f);
    SetBed(TEXT("Flicker"), bFlicker ? .5f : 0.f, DeltaSeconds, 4.f);
    SetBed(TEXT("Broadcast"), bBroadcast ? .75f : 0.f, DeltaSeconds, 1.6f);
    SetBed(TEXT("ChokeLoop"), Input.IsChoking() ? .75f : 0.f, DeltaSeconds, 2.2f);
}

void UAirportAtmosphere::TickTension(const UAirportDoorInput& Input, const UAirportPsychologySubsystem& Psych, float DeltaSeconds)
{
    const bool bInside = Psych.IsPlayerInsideBuilding();
    float Target = 0.f;
    if (!Psych.IsEndingActive())
    {
        Target = .15f;
        Target += .55f * (1.f - Psych.GetSanity() / 100.f);
        Target += .25f * FMath::Min(TimeInside / 420.f, 1.f);
        if (Psych.GetActiveAnomaly() != EAirportAnomalyType::None) Target += .30f;
        if (Input.IsChoking()) Target += .5f;
        Target = FMath::Min(Target, 1.f);
    }

    const float Speed = Target > Tension ? .6f : .12f;
    Tension = FMath::FInterpTo(Tension, bInside ? Target : 0.f, DeltaSeconds, Speed);
    if (bInside) TimeInside += DeltaSeconds;
}

void UAirportAtmosphere::TickBody(const UAirportDoorInput& Input, const UAirportPsychologySubsystem& Psych, float DeltaSeconds)
{
    const ACharacter& Character = *CastChecked<ACharacter>(GetWorld()->GetFirstPlayerController()->GetPawn());
    TickFootsteps(Character, Input.IsHiding());

    float GhostNear = 0.f;
    for (TActorIterator<ALostAndFoundGhostHazard> It(GetWorld()); It; ++It)
    {
        const float Distance = FVector::Dist(It->GetActorLocation(), Character.GetActorLocation());
        GhostNear = FMath::Max(GhostNear, 1.f - Distance / 1500.f);
    }
    const float LowSanity = FMath::GetMappedRangeValueClamped(FVector2D(60.f, 10.f), FVector2D(0.f, 1.f), Psych.GetSanity());
    const float Fear = Input.IsChoking() ? 1.f : FMath::Max(GhostNear, LowSanity);

    HeartTimer -= DeltaSeconds;
    if (Fear > .05f && HeartTimer <= 0.f)
    {
        HeartTimer = FMath::Lerp(1.15f, .52f, Fear);
        AirportAudio::Play(this, TEXT("Heartbeat"), .25f + .55f * Fear, FMath::Lerp(.95f, 1.12f, Fear));
    }

    BreathTimer -= DeltaSeconds;
    if (Fear > .30f && BreathTimer <= 0.f)
    {
        BreathTimer = FMath::Lerp(6.5f, 3.7f, Fear);
        AirportAudio::Play(this, TEXT("Breath"), .16f + .30f * Fear, FMath::Lerp(.95f, 1.14f, Fear));
    }

    if (Psych.GetRadiation() <= 35.f || !Psych.IsPlayerInsideBuilding()) return;
    GeigerTimer -= DeltaSeconds;
    if (GeigerTimer <= 0.f)
    {
        const float ClicksPerSecond = FMath::GetMappedRangeValueClamped(FVector2D(35.f, 100.f), FVector2D(.6f, 11.f), Psych.GetRadiation());
        GeigerTimer = -FMath::Loge(FMath::FRandRange(.02f, 1.f)) / ClicksPerSecond;
        AirportAudio::Play(this, TEXT("Geiger"), FMath::FRandRange(.16f, .30f), FMath::FRandRange(.92f, 1.08f));
    }
}

void UAirportAtmosphere::TickFootsteps(const ACharacter& Character, bool bHiding)
{
    const FVector Location = Character.GetActorLocation();
    const float Speed = Character.GetVelocity().Size2D();
    const float Moved = FVector::Dist2D(Location, LastStepLocation);
    LastStepLocation = Location;
    if (bHiding || !Character.GetCharacterMovement()->IsMovingOnGround() || Speed <= 40.f || Moved >= 100.f) return;

    const bool bRunning = Speed > 520.f;
    StepDistance += Moved;
    if (StepDistance <= (bRunning ? RunStepLength : WalkStepLength)) return;

    StepDistance = 0.f;
    float Loudness = .36f;
    if (bRunning) Loudness = .62f;
    else if (Speed < 300.f) Loudness = .16f;

    const FString Sound = FString::Printf(TEXT("Step%d"), FMath::RandRange(1, 5));
    AirportAudio::Play(this, *Sound, Loudness * FMath::FRandRange(.85f, 1.1f), FMath::FRandRange(.92f, 1.06f));
}

void UAirportAtmosphere::TickOmens(const UAirportDoorInput& Input, const UAirportPsychologySubsystem& Psych, float DeltaSeconds)
{
    SilhouetteCooldown -= DeltaSeconds;
    if (AirportDebug::GBlockAutoAnomalies || Input.IsBusy()) return;
    if (Psych.GetActiveAnomaly() != EAirportAnomalyType::None || Psych.GetSecondsToNextAnomaly() < 5.f) return;

    OmenTimer -= DeltaSeconds;
    if (OmenTimer > 0.f) return;
    OmenTimer = FMath::Lerp(FMath::FRandRange(26.f, 42.f), FMath::FRandRange(13.f, 24.f), Tension);

    if (SilhouetteCooldown <= 0.f && Tension > .30f && FMath::FRand() < .55f && PlayOmen(EOmen::Silhouette))
    {
        SilhouetteCooldown = FMath::FRandRange(130.f, 210.f);
        return;
    }

    for (int32 Try = 0; Try < 12; ++Try)
    {
        const EOmen Omen = static_cast<EOmen>(FMath::RandHelper(static_cast<int32>(EOmen::Silhouette)));
        if (Omen == LastOmen || Omen == PreviousOmen || !PlayOmen(Omen)) continue;
        PreviousOmen = LastOmen;
        LastOmen = Omen;
        return;
    }
}

bool UAirportAtmosphere::PlayOmen(EOmen Omen)
{
    FVector Eye;
    FRotator View;
    if (!FindPlayer(Eye, View)) return false;

    const float Pitch = FMath::FRandRange(.92f, 1.06f);
    const auto PlayAround = [&](const TCHAR* Sound, float Near, float Far, float Volume, float Height = 0.f)
    {
        const float Side = FMath::FRandRange(75.f, 180.f) * (FMath::RandBool() ? 1.f : -1.f);
        const FVector Direction = FRotator(0.f, View.Yaw + Side, 0.f).Vector();
        const FVector Location = Eye + Direction * FMath::FRandRange(Near, Far) + FVector(0.f, 0.f, Height);
        AirportAudio::PlayAt(this, Sound, Location, Volume, Pitch);
        return true;
    };

    switch (Omen)
    {
    case EOmen::DistantBang: return PlayAround(TEXT("DistantBang"), 900.f, 1700.f, 1.f);
    case EOmen::MetalGroan: return PlayAround(TEXT("MetalGroan"), 700.f, 1400.f, .9f, 180.f);
    case EOmen::WalkingElsewhere: return PlayAround(TEXT("StepsBehind"), 800.f, 1300.f, .9f);
    case EOmen::Drag: return PlayAround(TEXT("Drag"), 800.f, 1400.f, .9f);
    case EOmen::Breath:
        AirportAudio::PlayAt(this, TEXT("GhostBreath"), Eye - FRotator(0.f, View.Yaw, 0.f).Vector() * 110.f, .42f, Pitch);
        return true;
    case EOmen::LightStutter:
        if (!GetWorld()->GetSubsystem<UAirportDoorInput>()->IsFlashlightLit()) return false;
        StutterStart = GetWorld()->GetTimeSeconds();
        AirportAudio::Play(this, TEXT("Geiger"), .5f, .6f);
        return true;
    case EOmen::Knock:
        if (const AAirportDoor* Door = FindOmenDoor(false, 1200.f))
        {
            AirportAudio::PlayAt(this, TEXT("Knock"), DoorCenter(*Door), 1.f, Pitch);
            return true;
        }
        return false;
    case EOmen::CabinetOpens:
        if (AAirportDoor* Cabinet = FindOmenDoor(true, 750.f))
        {
            Cabinet->SetOpening(true);
            return true;
        }
        return false;
    case EOmen::Silhouette: return SpawnSilhouette();
    default: return false;
    }
}

AAirportDoor* UAirportAtmosphere::FindOmenDoor(bool bCabinet, float Range) const
{
    FVector Eye;
    FRotator View;
    if (!FindPlayer(Eye, View)) return nullptr;

    const UAirportDoorInput* Input = GetWorld()->GetSubsystem<UAirportDoorInput>();
    const FVector Forward = FRotator(0.f, View.Yaw, 0.f).Vector();
    AAirportDoor* Nearest = nullptr;
    float NearestDistance = Range;
    for (TActorIterator<AAirportDoor> It(GetWorld()); It; ++It)
    {
        if (It->bTransitionsBetweenSpaces || It->IsOpening()) continue;
        if (It->ActorHasTag(TEXT("SearchDrawer")) || It->ActorHasTag(TEXT("LockerDoors"))) continue;
        if (It->ActorHasTag(TEXT("SearchCabinet")) != bCabinet) continue;
        if (bCabinet && Input->IsStorageInUse(*It)) continue;

        const FVector Offset = DoorCenter(**It) - Eye;
        const float Distance = Offset.Size();
        const bool bInFront = FVector::DotProduct(Offset.GetSafeNormal2D(), Forward) > .30f;
        if (bInFront || Distance < 220.f || Distance > NearestDistance) continue;
        NearestDistance = Distance;
        Nearest = *It;
    }
    return Nearest;
}

float UAirportAtmosphere::GetFlashlightStutter() const
{
    const float Age = static_cast<float>(GetWorld()->GetTimeSeconds() - StutterStart);
    if (Age >= StutterLength) return 1.f;
    return FMath::Sin(Age * 61.f) * FMath::Sin(Age * 23.f) > .02f ? .06f : .85f;
}

bool UAirportAtmosphere::FindSilhouetteSpot(const FVector& Eye, float ViewYaw, FVector& Spot) const
{
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(Silhouette), false, GetWorld()->GetFirstPlayerController()->GetPawn());
    const float Side = FMath::RandBool() ? 1.f : -1.f;
    float Furthest = 620.f;
    bool bFound = false;
    for (const float Yaw : { 8.f, -8.f, 15.f, -15.f, 24.f, -24.f, 0.f })
    {
        const FVector Direction = FRotator(0.f, ViewYaw + Yaw * Side, 0.f).Vector();
        FHitResult Wall;
        const bool bHitWall = GetWorld()->SweepSingleByChannel(Wall, Eye, Eye + Direction * 1150.f, FQuat::Identity,
            ECC_Visibility, FCollisionShape::MakeSphere(45.f), Query);
        const float Distance = (bHitWall ? Wall.Distance : 1150.f) - 30.f;
        if (Distance <= Furthest) continue;

        FHitResult Floor;
        const FVector Candidate = Eye + Direction * Distance;
        if (!GetWorld()->LineTraceSingleByChannel(Floor, Candidate, Candidate - FVector(0.f, 0.f, 260.f), ECC_Visibility, Query)) continue;
        Furthest = Distance;
        Spot = Floor.ImpactPoint + FVector(0.f, 0.f, 100.f);
        bFound = true;
    }
    return bFound;
}

bool UAirportAtmosphere::SpawnSilhouette()
{
    FVector Eye;
    FRotator View;
    FVector Spot;
    if (Silhouette.IsValid() || !FindPlayer(Eye, View) || !FindSilhouetteSpot(Eye, View.Yaw, Spot)) return false;

    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/ClothGhost/ClothGhost.ClothGhost"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PlayerHazmat/Materials/M_ChokeApparition.M_ChokeApparition"));
    if (!Mesh || !Material) return false;

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FVector Location = Spot - FVector(0.f, 0.f, SilhouetteCenterZ);
    const FRotator Facing(0.f, (Eye - Spot).Rotation().Yaw, 0.f);
    AStaticMeshActor* Ghost = GetWorld()->SpawnActor<AStaticMeshActor>(Location, Facing, Params);
    if (!Ghost) return false;

    UStaticMeshComponent* Visual = Ghost->GetStaticMeshComponent();
    Visual->SetMobility(EComponentMobility::Movable);
    Visual->SetStaticMesh(Mesh);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetCastShadow(false);
    for (int32 Slot = 0; Slot < Visual->GetNumMaterials(); ++Slot)
    {
        UMaterialInstanceDynamic* Dynamic = Visual->CreateDynamicMaterialInstance(Slot, Material);
        Dynamic->SetScalarParameterValue(TEXT("Presence"), 0.f);
        Dynamic->SetScalarParameterValue(TEXT("MaxOpacity"), .92f);
        Dynamic->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.13f, .14f, .16f));
    }

    Silhouette = Ghost;
    SilhouetteSeen = 0.f;
    SilhouetteAge = 0.f;
    SilhouetteAlpha = 0.f;
    return true;
}

void UAirportAtmosphere::TickSilhouette(float DeltaSeconds)
{
    FVector Eye;
    FRotator View;
    AStaticMeshActor* Ghost = Silhouette.Get();
    if (!Ghost || !FindPlayer(Eye, View)) return;

    const FVector Offset = Ghost->GetActorLocation() + FVector(0.f, 0.f, SilhouetteCenterZ) - Eye;
    const bool bLookedAt = FVector::DotProduct(Offset.GetSafeNormal(), View.Vector()) > .90f;
    SilhouetteAge += DeltaSeconds;
    if (bLookedAt) SilhouetteSeen += DeltaSeconds;

    const bool bLeaving = SilhouetteSeen > 2.4f || SilhouetteAge > 7.f || Offset.Size() < 480.f;
    SilhouetteAlpha = FMath::FInterpTo(SilhouetteAlpha, bLeaving ? 0.f : 1.f, DeltaSeconds, bLeaving ? 9.f : 2.4f);
    Ghost->GetStaticMeshComponent()->SetScalarParameterValueOnMaterials(TEXT("Presence"), SilhouetteAlpha);

    if (bLeaving && SilhouetteAlpha < .02f)
    {
        Ghost->Destroy();
        Silhouette.Reset();
    }
}
