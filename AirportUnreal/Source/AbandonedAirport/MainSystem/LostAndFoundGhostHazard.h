// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LostAndFoundGhostHazard.generated.h"

class USphereComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;

/** Contact kills the player; a Blueprint child supplies the ghost's appearance. */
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
	float MoveSpeed = 240.0f; // Half of the airport's 480 uu/s unshifted walking speed.

	void ActivateForDuration(float DurationSeconds);
	void DeactivateGhost();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	bool bIsActive = true;
};
