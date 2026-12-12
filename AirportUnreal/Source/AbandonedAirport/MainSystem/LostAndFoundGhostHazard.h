// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LostAndFoundGhostHazard.generated.h"

class USphereComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;

/** Contact kills the player; displays ClothGhost static mesh and pursues the player. */
UCLASS(Blueprintable)
class ABANDONEDAIRPORT_API ALostAndFoundGhostHazard : public AActor
{
	GENERATED_BODY()

public:
	ALostAndFoundGhostHazard();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lost and Found|Hazard")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lost and Found|Hazard")
	TObjectPtr<UStaticMeshComponent> GhostVisual;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazard", meta = (ClampMin = "0.0"))
	float MoveSpeed = 240.0f;

	void ActivateForDuration(float DurationSeconds, float WarningSeconds = 0.f);
	void DeactivateGhost();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	bool IsPathClear(const FVector& From, const FVector& To, const AActor* Target) const;
	void RecordTrail(const FVector& PlayerLocation);
	FVector ChooseTarget(const FVector& PlayerLocation, const AActor* Player, float DeltaSeconds);
	void SkipAheadOnTrail(const FVector& From, const AActor* Player);
	void SearchHidingPlace(const ACharacter& Player, float DeltaSeconds);
	void TryCatch(const ACharacter& Player);
	void Seize();
	bool CanSee(const ACharacter& Player) const;
	bool UpdateHiding(const ACharacter& Player, float DeltaSeconds);
	void MoveTowards(const FVector& Target, float DeltaSeconds);

	void Appear(const ACharacter& Player);

	bool bIsActive = true;
	float WarningTime = 0.f;
	TArray<FVector> Trail;
	int32 TrailIndex = 0;
	float LookTimer = 0.f;
	bool bPlayerInReach = false;
	bool bStartedInside = false;
	float SinceSeen = 1000.f;
	bool bWasHiding = false;
	bool bSawHiding = false;
	float AtHideoutTime = 0.f;
	FVector HideEntrance = FVector::ZeroVector;
};
