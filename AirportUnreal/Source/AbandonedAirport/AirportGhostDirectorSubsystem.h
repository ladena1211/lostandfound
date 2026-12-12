#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AirportGhostDirectorSubsystem.generated.h"

class ALostAndFoundGhostHazard;
class APawn;

UCLASS()
class ABANDONEDAIRPORT_API UAirportGhostDirectorSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Airport|Ghost")
	ALostAndFoundGhostHazard* SpawnGhostNearPawn(APawn* TargetPawn, float DurationSeconds = -1.f);

	UFUNCTION(BlueprintCallable, Category = "Airport|Ghost")
	void ClearAllGhosts();

	UFUNCTION(BlueprintPure, Category = "Airport|Ghost")
	int32 GetActiveGhostCount() const;

	FVector ResolveSpawnLocation(const APawn& TargetPawn) const;

private:
	void RecordFootprint();

	TArray<FVector> Footprints;
	FTimerHandle FootprintTimer;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<ALostAndFoundGhostHazard>> ActiveGhosts;
};
