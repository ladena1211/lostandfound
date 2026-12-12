// Copyright Epic Games, Inc. All Rights Reserved.

#include "LostAndFoundItemActor.h"
#include "LostAndFoundGameState.h"
#include "LostAndFoundItemDefinition.h"
#include "Engine/World.h"

ALostAndFoundItemActor::ALostAndFoundItemActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ALostAndFoundItemActor::BeginPlay()
{
	Super::BeginPlay();
	if (IsValid(ItemDefinition) && ItemDefinition->Category == ELostAndFoundItemCategory::CursedLostItem)
	{
		if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
		{
			GameState->RegisterCursedItem(this);
		}
	}
}

bool ALostAndFoundItemActor::CanInteract_Implementation(AActor* Interactor) const
{
	return IsValid(Interactor);
}

FText ALostAndFoundItemActor::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	if (!IsValid(ItemDefinition))
	{
		return NSLOCTEXT("LostAndFound", "UnknownItemPrompt", "상호작용");
	}

	if (ItemDefinition->Category == ELostAndFoundItemCategory::CursedLostItem && !bIsPurified)
	{
		return FText::Format(NSLOCTEXT("LostAndFound", "UnpurifiedItemPrompt", "검사/정화: {0}"), ItemDefinition->DisplayName);
	}

	return FText::Format(NSLOCTEXT("LostAndFound", "PickupItemPrompt", "회수: {0}"), ItemDefinition->DisplayName);
}

ULostAndFoundItemDefinition* ALostAndFoundItemActor::GetItemDefinition_Implementation() const
{
	return ItemDefinition;
}

ELostAndFoundActionResult ALostAndFoundItemActor::Interact_Implementation(AActor* Interactor)
{
	return CanInteract_Implementation(Interactor) ? ELostAndFoundActionResult::Completed : ELostAndFoundActionResult::Rejected;
}

ELostAndFoundActionResult ALostAndFoundItemActor::InspectWithTool_Implementation(AActor* Interactor, ULostAndFoundItemDefinition* EquippedTool)
{
	if (!CanInteract_Implementation(Interactor) || !IsValid(ItemDefinition) || !IsValid(EquippedTool))
	{
		return ELostAndFoundActionResult::Rejected;
	}

	if (EquippedTool->Category != ELostAndFoundItemCategory::InspectionTool)
	{
		return ELostAndFoundActionResult::WrongTool;
	}

	const bool bIsCursedItem = ItemDefinition->Category == ELostAndFoundItemCategory::CursedLostItem;
	if (bIsCursedItem && (ItemDefinition->RequiredInspectionToolId.IsNone() || EquippedTool->ItemId != ItemDefinition->RequiredInspectionToolId))
	{
		return ELostAndFoundActionResult::WrongTool;
	}

	bWasInspected = true;
	OnItemInspected(bIsCursedItem && !bIsPurified);
	return bIsCursedItem && !bIsPurified ? ELostAndFoundActionResult::InspectedCursed : ELostAndFoundActionResult::InspectedSafe;
}

ELostAndFoundActionResult ALostAndFoundItemActor::PurifyWithTool_Implementation(AActor* Interactor, ULostAndFoundItemDefinition* EquippedTool)
{
	if (!CanInteract_Implementation(Interactor) || !IsValid(ItemDefinition) || !IsValid(EquippedTool))
	{
		return ELostAndFoundActionResult::Rejected;
	}

	if (ItemDefinition->Category != ELostAndFoundItemCategory::CursedLostItem || bIsPurified)
	{
		return ELostAndFoundActionResult::Rejected;
	}

	if (EquippedTool->Category != ELostAndFoundItemCategory::PurificationTool || ItemDefinition->RequiredPurificationToolId.IsNone() || EquippedTool->ItemId != ItemDefinition->RequiredPurificationToolId)
	{
		return ELostAndFoundActionResult::WrongTool;
	}

	bIsPurified = true;
	OnItemPurified();
	return ELostAndFoundActionResult::Purified;
}

ELostAndFoundActionResult ALostAndFoundItemActor::PickUp_Implementation(AActor* Interactor)
{
	if (!CanInteract_Implementation(Interactor) || !IsValid(ItemDefinition) || !ItemDefinition->bCanBePickedUp)
	{
		return ELostAndFoundActionResult::Rejected;
	}

	if (ItemDefinition->Category == ELostAndFoundItemCategory::CursedLostItem && !bIsPurified)
	{
		return ELostAndFoundActionResult::Rejected;
	}

	return ELostAndFoundActionResult::PickedUp;
}

bool ALostAndFoundItemActor::IsPurified_Implementation() const
{
	return bIsPurified;
}

void ALostAndFoundItemActor::NotifyPoltergeistStarted()
{
	OnPoltergeistStarted();
}

void ALostAndFoundItemActor::NotifyPoltergeistResolved()
{
	OnPoltergeistResolved();
}
