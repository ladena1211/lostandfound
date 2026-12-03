#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "AirportDoor.generated.h"

class UBoxComponent;
class UInputComponent;
class SWidget;
class STextBlock;
class SProgressBar;

USTRUCT(BlueprintType)
struct FAirportDoorLeaf
{
    GENERATED_BODY()

    // Every piece is moved together, including glazing, handles and markings.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    TArray<TObjectPtr<AActor>> Pieces;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    FVector Pivot = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    FVector BoxCenter = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    FVector BoxExtent = FVector(3, 50, 100);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    FVector ClosedOffset = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    FVector OpenOffset = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    float ClosedYaw = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    float OpenYaw = 0;

    UPROPERTY(Transient)
    TObjectPtr<UBoxComponent> Barrier;

    TArray<FTransform> RestTransforms;

    FTransform Motion(float Alpha) const;
};

UCLASS()
class ABANDONEDAIRPORT_API AAirportDoor : public AActor
{
    GENERATED_BODY()

public:
    AAirportDoor();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    TArray<FAirportDoorLeaf> Leaves;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    bool bStartsOpen = false;

    UPROPERTY(EditInstanceOnly, Category="Door|Transition")
    bool bTransitionsBetweenSpaces = false;

    UPROPERTY(EditInstanceOnly, Category="Door|Transition", meta=(EditCondition="bTransitionsBetweenSpaces"))
    FVector ExteriorArrival = FVector::ZeroVector;

    UPROPERTY(EditInstanceOnly, Category="Door|Transition", meta=(EditCondition="bTransitionsBetweenSpaces"))
    FVector InteriorArrival = FVector::ZeroVector;

    bool IsExteriorSide(const FVector& Position) const;
    void Toggle();
    float AimDistance(const FVector& Start, const FVector& Direction, float Range) const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;

private:
    bool IsBlocked(float Alpha) const;
    void ApplyMotion(float Alpha);

    float Progress = 0;
    bool bOpening = false;
};

UCLASS()
class UAirportDoorInput : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

    void RegisterEntrance(AAirportDoor* Door);
    void UnregisterEntrance(AAirportDoor* Door);

private:
    void Interact();
    void ToggleFlashlight();
    AAirportDoor* FindAimedDoor(const FVector& Start, const FVector& Direction, const APawn* Pawn) const;
    void TickEntrance(APlayerController& Player, APawn* Pawn, float DeltaSeconds);
    void SetEntrancePrompt(bool bVisible, bool bEntering = true);
    void CancelEntrance();
    void CreateHeldFlashlight(class ACharacter& Character, class UCameraComponent& Camera);
    void ReleasePawn();
    void UnbindInput();

    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<class USpotLightComponent> Flashlight;
    TWeakObjectPtr<class UStaticMeshComponent> FlashlightView;
    TWeakObjectPtr<class UPointLightComponent> FlashlightFill;
    TWeakObjectPtr<class UMaterialInstanceDynamic> FlashlightLens;
    TWeakObjectPtr<class UMaterialInstanceDynamic> FlashlightStatus;
    TWeakObjectPtr<class USkeletalMeshComponent> ReplacedFirstPersonMesh;
    TWeakObjectPtr<class UCharacterMovementComponent> PlayerMovement;
    TWeakObjectPtr<APawn> LastPawn;
    float OriginalWalkSpeed = 0.f;
    float FlashlightStepPhase = 0.f;
    float FlashlightStride = 0.f;
    TArray<TWeakObjectPtr<AAirportDoor>> EntranceDoors;
    TWeakObjectPtr<AAirportDoor> HeldEntrance;
    FVector EntranceDestination = FVector::ZeroVector;
    FRotator EntranceFacing = FRotator::ZeroRotator;
    float EntranceHold = 0.f;
    float EntranceFadeElapsed = 0.f;
    bool bEntranceFading = false;
    bool bEntranceArrived = false;
    TSharedPtr<SWidget> EntrancePrompt;
    TSharedPtr<STextBlock> EntrancePromptText;
    TSharedPtr<SProgressBar> EntranceProgress;
    UPROPERTY(Transient)
    TObjectPtr<UInputComponent> Input;
};
