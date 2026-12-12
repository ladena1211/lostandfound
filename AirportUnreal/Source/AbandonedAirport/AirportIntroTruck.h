
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "AirportIntroTruck.generated.h"

class ACharacter;
class APlayerController;
class UBoxComponent;
class UCameraComponent;
class UPrimitiveComponent;
class USplineComponent;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class SWidget;
struct FStreamableHandle;

UCLASS()
class ABANDONEDAIRPORT_API AAirportIntroTruck : public APawn
{
    GENERATED_BODY()

public:
    AAirportIntroTruck();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    /** Drive inputs for local input or an authored control sequence. Throttle and steering are -1 to 1. */
    UFUNCTION(BlueprintCallable, Category = "Airport|Truck")
    void SetDriveInput(float Throttle, float Steering, bool bBrake);

    UFUNCTION(BlueprintCallable, Category = "Airport|Truck")
    bool ExitTruck();

    UFUNCTION(BlueprintPure, Category = "Airport|Truck")
    bool CanExitTruck() const;

    UFUNCTION(BlueprintPure, Category = "Airport|Truck")
    float GetSpeedKmh() const { return FMath::Abs(Speed) * 0.036f; }

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Truck")
    TObjectPtr<UStaticMeshComponent> Body;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Truck")
    TObjectPtr<UStaticMeshComponent> Windows;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Truck")
    TObjectPtr<UStaticMeshComponent> Lamps;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Truck")
    TArray<TObjectPtr<UStaticMeshComponent>> Wheels;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Truck")
    TObjectPtr<UStaticMeshComponent> SteeringWheel;

    UPROPERTY(EditAnywhere, Category = "Truck")
    bool bStartInTruck = true;

    UPROPERTY(EditAnywhere, Category = "Truck|Opening")
    bool bAutomaticArrival = true;

protected:
    virtual void BeginPlay() override;

private:
    void BuildRoute();
    void TakeDriverSeat(APlayerController& Player, ACharacter& Character);
    void MoveTruck(float DeltaSeconds);
    void UpdateCab(float DeltaSeconds);
    void UpdateArrival(float DeltaSeconds);
    void SkipIntro();
    bool ResolveGround(const FVector& Position, float& Height) const;
    bool FindExit(FVector& Exit) const;
    void ShowPrompt();
    void HidePrompt();
    FText Prompt() const;
    FText ControlsPrompt() const;

    UPROPERTY(VisibleAnywhere, Category = "Truck")
    TObjectPtr<UBoxComponent> Chassis;

    UPROPERTY(VisibleAnywhere, Category = "Truck")
    TObjectPtr<UCameraComponent> DriverCamera;

    UPROPERTY(VisibleAnywhere, Category = "Truck")
    TObjectPtr<USplineComponent> Route;

    UPROPERTY()
    TArray<TObjectPtr<USpotLightComponent>> Headlights;

    UPROPERTY(Transient)
    TObjectPtr<UStaticMesh> PreloadedCubeMesh;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInterface> PreloadedMetalMat;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInterface> PreloadedPaperMat;

    TSharedPtr<FStreamableHandle> ClipboardPreloadHandle;

    TWeakObjectPtr<ACharacter> WalkingCharacter;
    TWeakObjectPtr<APlayerController> Driver;
    TSharedPtr<SWidget> Overlay;
    TWeakObjectPtr<class UAudioComponent> EngineSound;

    float Distance = 0.f;
    float Speed = 0.f;
    float LateralPosition = 0.f;
    float HeadingOffset = 0.f;
    float WheelSpin = 0.f;
    float LookYaw = 0.f;
    float LookPitch = 0.f;
    float ThrottleInput = 0.f;
    float SteeringInput = 0.f;
    float StartWait = 0.f;
    float DriveTime = 0.f;
    float BlockedTime = 0.f;
    float ArrivalTime = 0.f;
    FRotator CabRotation = FRotator(-3.5f, 0.f, 0.f);
    bool bBrakeInput = false;
    bool bHasStarted = false;
    bool bHasExited = false;
    bool bWasEmpty = false;
    bool bObstructed = false;
    bool bCanStepOut = false;
};

