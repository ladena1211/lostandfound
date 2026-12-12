#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AirportAtmosphere.generated.h"

class AAirportDoor;
class ACharacter;
class AStaticMeshActor;
class UAudioComponent;
class USoundAttenuation;
class USoundBase;
class UAirportDoorInput;
class UAirportPsychologySubsystem;

namespace AirportAudio
{
void Play(const UObject* Context, const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f);
UAudioComponent* PlayAt(const UObject* Context, const TCHAR* Name, const FVector& Location, float Volume = 1.f, float Pitch = 1.f);
UAudioComponent* Attach(USceneComponent* Parent, const TCHAR* Name, float Volume = 1.f);
void DoorMoved(const AAirportDoor& Door, bool bOpening);
}

UCLASS()
class ABANDONEDAIRPORT_API UAirportAtmosphere : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

    enum class EOmen : uint8 { DistantBang, MetalGroan, WalkingElsewhere, Knock, CabinetOpens, LightStutter, Breath, Drag, Silhouette, Count };

    USoundBase* FindSound(const TCHAR* Name);
    USoundAttenuation* GetAttenuation();
    bool PlayOmen(EOmen Omen);
    float GetFlashlightStutter() const;
    float GetTension() const { return Tension; }

private:
    struct FBed
    {
        TWeakObjectPtr<UAudioComponent> Component;
        float Volume = 0.f;
    };
    void SetBed(FName Name, float Target, float DeltaSeconds, float Speed = .8f, float Pitch = 1.f);
    void TickBeds(const UAirportDoorInput& Input, const UAirportPsychologySubsystem& Psych, float DeltaSeconds);
    void TickTension(const UAirportDoorInput& Input, const UAirportPsychologySubsystem& Psych, float DeltaSeconds);
    void TickBody(const UAirportDoorInput& Input, const UAirportPsychologySubsystem& Psych, float DeltaSeconds);
    void TickFootsteps(const ACharacter& Character, bool bHiding);
    void TickOmens(const UAirportDoorInput& Input, const UAirportPsychologySubsystem& Psych, float DeltaSeconds);
    AAirportDoor* FindOmenDoor(bool bCabinet, float Range) const;
    bool FindSilhouetteSpot(const FVector& Eye, float ViewYaw, FVector& Spot) const;
    void TickSilhouette(float DeltaSeconds);
    bool SpawnSilhouette();
    bool FindPlayer(FVector& Eye, FRotator& View) const;

    UPROPERTY(Transient)
    TMap<FName, TObjectPtr<USoundBase>> Sounds;
    UPROPERTY(Transient)
    TObjectPtr<USoundAttenuation> Attenuation;
    TMap<FName, FBed> Beds;

    float Tension = 0.f;
    float TimeInside = 0.f;
    float OmenTimer = 22.f;
    float SilhouetteCooldown = 110.f;
    float StepDistance = 0.f;
    float HeartTimer = 0.f;
    float BreathTimer = 3.f;
    float GeigerTimer = 0.f;
    double StutterStart = -100.0;
    EOmen LastOmen = EOmen::Count;
    EOmen PreviousOmen = EOmen::Count;
    FVector LastStepLocation = FVector::ZeroVector;
    TWeakObjectPtr<AStaticMeshActor> Silhouette;
    float SilhouetteSeen = 0.f;
    float SilhouetteAge = 0.f;
    float SilhouetteAlpha = 0.f;
};
