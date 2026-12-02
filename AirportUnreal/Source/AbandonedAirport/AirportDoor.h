#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "AirportDoor.generated.h"

class UBoxComponent;
class UInputComponent;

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

    void Toggle();
    float AimDistance(const FVector& Start, const FVector& Direction, float Range) const;

protected:
    virtual void BeginPlay() override;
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

private:
    void Interact();
    void UnbindInput();

    TWeakObjectPtr<APlayerController> Controller;
    UPROPERTY(Transient)
    TObjectPtr<UInputComponent> Input;
};
