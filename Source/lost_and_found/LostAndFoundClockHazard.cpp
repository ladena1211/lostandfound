// Copyright Epic Games, Inc. All Rights Reserved.

#include "LostAndFoundClockHazard.h"
#include "LostAndFoundGameState.h"
#include "Engine/World.h"

ALostAndFoundClockHazard::ALostAndFoundClockHazard()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ALostAndFoundClockHazard::BeginPlay()
{
	Super::BeginPlay();
	if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
	{
		GameState->RegisterClock(this);
	}
}

void ALostAndFoundClockHazard::SetClockHazardActive(bool bIsActive)
{
	bClockHazardActive = bIsActive;
	OnClockHazardStateChanged(bClockHazardActive);
}

void ALostAndFoundClockHazard::TriggerExplosion()
{
	OnClockExploded();
}

bool ALostAndFoundClockHazard::CanInteract_Implementation(AActor* Interactor) const
{
	return IsValid(Interactor);
}

FText ALostAndFoundClockHazard::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	return bClockHazardActive
		? NSLOCTEXT("LostAndFound", "RepairClockPrompt", "E: 시계 수리")
		: NSLOCTEXT("LostAndFound", "ClockInactivePrompt", "시계");
}

ULostAndFoundItemDefinition* ALostAndFoundClockHazard::GetItemDefinition_Implementation() const
{
	return nullptr;
}

ELostAndFoundActionResult ALostAndFoundClockHazard::Interact_Implementation(AActor* Interactor)
{
	if (!CanInteract_Implementation(Interactor))
	{
		return ELostAndFoundActionResult::Rejected;
	}

	if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
	{
		return GameState->RepairClock(this) ? ELostAndFoundActionResult::Completed : ELostAndFoundActionResult::Rejected;
	}

	return ELostAndFoundActionResult::Rejected;
}
