// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "LostAndFoundGameState.generated.h"

class ALostAndFoundClockHazard;
class ALostAndFoundGhostHazard;

UENUM(BlueprintType)
enum class ELostAndFoundRunStatus : uint8
{
	InProgress UMETA(DisplayName = "In Progress"),
	Won UMETA(DisplayName = "Won"),
	Lost UMETA(DisplayName = "Lost")
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLOFGameEnded, bool, bPlayerWon, const FText&, Message);

/** Owns run progress and the three timed hazards for the current level. */
UCLASS(Blueprintable)
class ABANDONEDAIRPORT_API ALostAndFoundGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ALostAndFoundGameState();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Win Condition", meta = (ClampMin = "1"))
	int32 RequiredCursedItems = 6;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Lost and Found|Win Condition")
	int32 RecoveredCursedItems = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Lost and Found|Run")
	ELostAndFoundRunStatus RunStatus = ELostAndFoundRunStatus::InProgress;

	UPROPERTY(BlueprintAssignable, Category = "Lost and Found|Events")
	FLOFGameEnded OnGameEnded;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards")
	bool bAutoStartHazards = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Clock", meta = (ClampMin = "1.0"))
	float ClockFirstDelayMin = 60.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Clock", meta = (ClampMin = "1.0"))
	float ClockFirstDelayMax = 120.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Clock", meta = (ClampMin = "1.0"))
	float ClockFailureSeconds = 30.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Poltergeist", meta = (ClampMin = "1.0"))
	float PoltergeistFirstDelayMin = 60.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Poltergeist", meta = (ClampMin = "1.0"))
	float PoltergeistFirstDelayMax = 120.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Poltergeist", meta = (ClampMin = "1.0"))
	float PoltergeistFailureSeconds = 20.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Ghost")
	TSubclassOf<ALostAndFoundGhostHazard> GhostClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Ghost", meta = (ClampMin = "1.0"))
	float GhostFirstDelaySeconds = 180.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Ghost", meta = (ClampMin = "1.0"))
	float GhostRepeatIntervalSeconds = 180.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Ghost", meta = (ClampMin = "1.0"))
	float GhostDurationSeconds = 20.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Hazards|Ghost", meta = (ClampMin = "100.0"))
	float GhostSpawnRadius = 1200.0f;

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Run")
	void RecordCursedItemRecovered();

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Run")
	void ReportPlayerDeath(const FText& Reason);

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Run")
	void EndGame(bool bPlayerWon, const FText& Message);

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Hazards")
	void StartHazards();

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Hazards")
	void RegisterCursedItem(AActor* ItemActor);

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Hazards")
	void RegisterClock(ALostAndFoundClockHazard* ClockActor);

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Hazards")
	void NotifyItemPurified(AActor* ItemActor);

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Hazards|Clock")
	bool RepairClock(ALostAndFoundClockHazard* ClockActor);

	UFUNCTION(BlueprintPure, Category = "Lost and Found|Run")
	bool IsRunActive() const { return RunStatus == ELostAndFoundRunStatus::InProgress; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ScheduleClockEvent(float MinDelay, float MaxDelay);
	void TriggerRandomClockEvent();
	void HandleClockTimeout();
	void SchedulePoltergeistEvent(float MinDelay, float MaxDelay);
	void TriggerRandomPoltergeistEvent();
	void HandlePoltergeistTimeout();
	void ScheduleGhostEvent(float DelaySeconds);
	void SpawnGhostEvent();
	void ClearHazardTimers();

	TArray<TWeakObjectPtr<AActor>> CursedItemActors;
	TArray<TWeakObjectPtr<ALostAndFoundClockHazard>> ClockActors;
	TWeakObjectPtr<AActor> ActivePoltergeistTarget;
	TWeakObjectPtr<ALostAndFoundClockHazard> ActiveClock;
	TWeakObjectPtr<ALostAndFoundGhostHazard> ActiveGhost;

	FTimerHandle ClockScheduleTimer;
	FTimerHandle ClockFailureTimer;
	FTimerHandle PoltergeistScheduleTimer;
	FTimerHandle PoltergeistFailureTimer;
	FTimerHandle GhostScheduleTimer;
	FTimerHandle IntroFallbackTimer;
	bool bHazardsStarted = false;
};
