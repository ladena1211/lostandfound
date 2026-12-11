// Copyright Epic Games, Inc. All Rights Reserved.

#include "LostAndFoundGameState.h"
#include "../AirportIntroTruck.h"
#include "Components/StaticMeshComponent.h"
#include "LostAndFoundClockHazard.h"
#include "LostAndFoundGhostHazard.h"
#include "LostAndFoundInteractable.h"
#include "LostAndFoundItemActor.h"
#include "LostAndFoundItemDefinition.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"

ALostAndFoundGameState::ALostAndFoundGameState()
{
	GhostClass = ALostAndFoundGhostHazard::StaticClass();
}

void ALostAndFoundGameState::BeginPlay()
{
	Super::BeginPlay();
	if (!bAutoStartHazards)
	{
		return;
	}

	// Defer hazard timers while the player is still inside the intro arrival truck.
	for (TActorIterator<AAirportIntroTruck> It(GetWorld()); It; ++It)
	{
		if (It->bStartInTruck && It->Body && It->Body->GetStaticMesh())
		{
			// Safety fallback in case the intro truck never reaches ExitTruck().
			GetWorldTimerManager().SetTimer(IntroFallbackTimer, this, &ALostAndFoundGameState::StartHazards, 65.0f, false);
			return;
		}
	}

	StartHazards();
}

void ALostAndFoundGameState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearHazardTimers();
	Super::EndPlay(EndPlayReason);
}

void ALostAndFoundGameState::StartHazards()
{
	GetWorldTimerManager().ClearTimer(IntroFallbackTimer);
	if (bHazardsStarted || !bAutoStartHazards || !IsRunActive())
	{
		return;
	}
	bHazardsStarted = true;
	ScheduleClockEvent(ClockFirstDelayMin, ClockFirstDelayMax);
	SchedulePoltergeistEvent(PoltergeistFirstDelayMin, PoltergeistFirstDelayMax);
}

void ALostAndFoundGameState::RecordCursedItemRecovered()
{
	if (!IsRunActive())
	{
		return;
	}

	RecoveredCursedItems = FMath::Min(RecoveredCursedItems + 1, RequiredCursedItems);
	if (RecoveredCursedItems >= RequiredCursedItems)
	{
		EndGame(true, NSLOCTEXT("LostAndFound", "VictoryMessage", "저주받은 분실물을 모두 회수했습니다."));
	}
}

void ALostAndFoundGameState::ReportPlayerDeath(const FText& Reason)
{
	EndGame(false, Reason);
}

void ALostAndFoundGameState::EndGame(bool bPlayerWon, const FText& Message)
{
	if (!IsRunActive())
	{
		return;
	}

	RunStatus = bPlayerWon ? ELostAndFoundRunStatus::Won : ELostAndFoundRunStatus::Lost;
	ClearHazardTimers();
	if (ALostAndFoundClockHazard* Clock = ActiveClock.Get())
	{
		Clock->SetClockHazardActive(false);
	}
	if (ALostAndFoundItemActor* Item = Cast<ALostAndFoundItemActor>(ActivePoltergeistTarget.Get()))
	{
		Item->NotifyPoltergeistResolved();
	}
	for (const TWeakObjectPtr<ALostAndFoundGhostHazard>& WeakGhost : ActiveGhosts)
	{
		if (ALostAndFoundGhostHazard* Ghost = WeakGhost.Get())
		{
			Ghost->DeactivateGhost();
		}
	}
	ActiveClock.Reset();
	ActivePoltergeistTarget.Reset();
	ActiveGhosts.Reset();
	OnGameEnded.Broadcast(bPlayerWon, Message);
}

void ALostAndFoundGameState::RegisterCursedItem(AActor* ItemActor)
{
	if (IsValid(ItemActor))
	{
		CursedItemActors.AddUnique(ItemActor);
	}
}

void ALostAndFoundGameState::RegisterClock(ALostAndFoundClockHazard* ClockActor)
{
	if (IsValid(ClockActor))
	{
		ClockActors.AddUnique(ClockActor);
	}
}

void ALostAndFoundGameState::NotifyItemPurified(AActor* ItemActor)
{
	if (IsValid(ItemActor) && ItemActor->ActorHasTag(TEXT("CursedLostProperty")))
	{
		const FName CountedTag(TEXT("CursedPropertyGhostEventCounted"));
		if (ItemActor->ActorHasTag(CountedTag)) return;

		ItemActor->Tags.AddUnique(CountedTag);
		int32 PurifiedCount = 0;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(TEXT("CursedLostProperty")) && It->ActorHasTag(CountedTag))
			{
				++PurifiedCount;
			}
		}

		if (PurifiedCount == 3 || PurifiedCount == 6)
		{
			SpawnGhostEvent();
		}
		return;
	}

	if (!IsValid(ItemActor) || ActivePoltergeistTarget.Get() != ItemActor)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(PoltergeistFailureTimer);
	if (ALostAndFoundItemActor* Item = Cast<ALostAndFoundItemActor>(ItemActor))
	{
		Item->NotifyPoltergeistResolved();
	}
	ActivePoltergeistTarget.Reset();
	if (bAutoStartHazards && IsRunActive())
	{
		SchedulePoltergeistEvent(PoltergeistFirstDelayMin, PoltergeistFirstDelayMax);
	}
}

bool ALostAndFoundGameState::RepairClock(ALostAndFoundClockHazard* ClockActor)
{
	if (!IsRunActive() || !IsValid(ClockActor) || ActiveClock.Get() != ClockActor)
	{
		return false;
	}

	GetWorldTimerManager().ClearTimer(ClockFailureTimer);
	ClockActor->SetClockHazardActive(false);
	ActiveClock.Reset();
	if (bAutoStartHazards)
	{
		ScheduleClockEvent(ClockFirstDelayMin, ClockFirstDelayMax);
	}
	return true;
}

void ALostAndFoundGameState::ScheduleClockEvent(float MinDelay, float MaxDelay)
{
	if (!IsRunActive() || !bAutoStartHazards)
	{
		return;
	}
	const float Low = FMath::Max(1.0f, FMath::Min(MinDelay, MaxDelay));
	const float High = FMath::Max(Low, FMath::Max(MinDelay, MaxDelay));
	GetWorldTimerManager().SetTimer(ClockScheduleTimer, this, &ALostAndFoundGameState::TriggerRandomClockEvent, FMath::FRandRange(Low, High), false);
}

void ALostAndFoundGameState::TriggerRandomClockEvent()
{
	if (!IsRunActive())
	{
		return;
	}

	ClockActors.RemoveAll([](const TWeakObjectPtr<ALostAndFoundClockHazard>& Entry) { return !Entry.IsValid(); });
	if (ClockActors.IsEmpty())
	{
		ScheduleClockEvent(ClockFirstDelayMin, ClockFirstDelayMax);
		return;
	}

	ActiveClock = ClockActors[FMath::RandRange(0, ClockActors.Num() - 1)];
	if (ALostAndFoundClockHazard* Clock = ActiveClock.Get())
	{
		Clock->SetClockHazardActive(true);
		GetWorldTimerManager().SetTimer(ClockFailureTimer, this, &ALostAndFoundGameState::HandleClockTimeout, FMath::Max(1.0f, ClockFailureSeconds), false);
	}
}

void ALostAndFoundGameState::HandleClockTimeout()
{
	if (ALostAndFoundClockHazard* Clock = ActiveClock.Get())
	{
		Clock->SetClockHazardActive(false);
		Clock->TriggerExplosion();
	}
	EndGame(false, NSLOCTEXT("LostAndFound", "ClockExplosionMessage", "시계를 제시간에 수리하지 못해 폭발했습니다."));
}

void ALostAndFoundGameState::SchedulePoltergeistEvent(float MinDelay, float MaxDelay)
{
	if (!IsRunActive() || !bAutoStartHazards)
	{
		return;
	}
	const float Low = FMath::Max(1.0f, FMath::Min(MinDelay, MaxDelay));
	const float High = FMath::Max(Low, FMath::Max(MinDelay, MaxDelay));
	GetWorldTimerManager().SetTimer(PoltergeistScheduleTimer, this, &ALostAndFoundGameState::TriggerRandomPoltergeistEvent, FMath::FRandRange(Low, High), false);
}

void ALostAndFoundGameState::TriggerRandomPoltergeistEvent()
{
	if (!IsRunActive() || ActivePoltergeistTarget.IsValid())
	{
		return;
	}

	CursedItemActors.RemoveAll([](const TWeakObjectPtr<AActor>& Entry) { return !Entry.IsValid(); });
	TArray<AActor*> EligibleItems;
	for (const TWeakObjectPtr<AActor>& Entry : CursedItemActors)
	{
		AActor* ItemActor = Entry.Get();
		if (IsValid(ItemActor) && ItemActor->GetClass()->ImplementsInterface(ULostAndFoundInteractable::StaticClass()) && !ILostAndFoundInteractable::Execute_IsPurified(ItemActor))
		{
			EligibleItems.Add(ItemActor);
		}
	}

	if (EligibleItems.IsEmpty())
	{
		SchedulePoltergeistEvent(PoltergeistFirstDelayMin, PoltergeistFirstDelayMax);
		return;
	}

	ActivePoltergeistTarget = EligibleItems[FMath::RandRange(0, EligibleItems.Num() - 1)];
	if (ALostAndFoundItemActor* Item = Cast<ALostAndFoundItemActor>(ActivePoltergeistTarget.Get()))
	{
		Item->NotifyPoltergeistStarted();
	}
	GetWorldTimerManager().SetTimer(PoltergeistFailureTimer, this, &ALostAndFoundGameState::HandlePoltergeistTimeout, FMath::Max(1.0f, PoltergeistFailureSeconds), false);
}

void ALostAndFoundGameState::HandlePoltergeistTimeout()
{
	if (AActor* ItemActor = ActivePoltergeistTarget.Get())
	{
		if (ItemActor->GetClass()->ImplementsInterface(ULostAndFoundInteractable::StaticClass()) && ILostAndFoundInteractable::Execute_IsPurified(ItemActor))
		{
			NotifyItemPurified(ItemActor);
			return;
		}
	}
	EndGame(false, NSLOCTEXT("LostAndFound", "PoltergeistMessage", "폴터가이스트 분실물을 제시간에 정화하지 못했습니다."));
}

void ALostAndFoundGameState::SpawnGhostEvent()
{
	if (!IsRunActive() || !GhostClass)
	{
		return;
	}

	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!IsValid(PlayerPawn))
	{
		return;
	}

	APlayerStart* PlayerStart = Cast<APlayerStart>(UGameplayStatics::GetActorOfClass(this, APlayerStart::StaticClass()));
	if (!IsValid(PlayerStart))
	{
		UE_LOG(LogTemp, Warning, TEXT("Ghost event skipped: no PlayerStart found in the level."));
		return;
	}
	const FVector SpawnLocation = PlayerStart->GetActorLocation() + PlayerStart->GetActorForwardVector() * GhostSpawnForwardOffset;
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ActiveGhosts.RemoveAll([](const TWeakObjectPtr<ALostAndFoundGhostHazard>& Ghost)
	{
		return !Ghost.IsValid();
	});
	if (ALostAndFoundGhostHazard* Ghost = GetWorld()->SpawnActor<ALostAndFoundGhostHazard>(GhostClass, SpawnLocation, (PlayerPawn->GetActorLocation() - SpawnLocation).Rotation(), SpawnParameters))
	{
		Ghost->ActivateForDuration(GhostDurationSeconds);
		ActiveGhosts.AddUnique(Ghost);
	}
}

void ALostAndFoundGameState::ClearHazardTimers()
{
	GetWorldTimerManager().ClearTimer(ClockScheduleTimer);
	GetWorldTimerManager().ClearTimer(ClockFailureTimer);
	GetWorldTimerManager().ClearTimer(PoltergeistScheduleTimer);
	GetWorldTimerManager().ClearTimer(PoltergeistFailureTimer);
	GetWorldTimerManager().ClearTimer(IntroFallbackTimer);
}
