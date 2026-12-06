// Copyright Epic Games, Inc. All Rights Reserved.

#include "LostAndFoundInteractable.h"
#include "LostAndFoundItemDefinition.h"

bool ILostAndFoundInteractable::CanInteract_Implementation(AActor* Interactor) const
{
	return IsValid(Interactor);
}

FText ILostAndFoundInteractable::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	return FText::GetEmpty();
}

ULostAndFoundItemDefinition* ILostAndFoundInteractable::GetItemDefinition_Implementation() const
{
	return nullptr;
}

ELostAndFoundActionResult ILostAndFoundInteractable::Interact_Implementation(AActor* Interactor)
{
	return ELostAndFoundActionResult::Rejected;
}

ELostAndFoundActionResult ILostAndFoundInteractable::InspectWithTool_Implementation(AActor* Interactor, ULostAndFoundItemDefinition* EquippedTool)
{
	return ELostAndFoundActionResult::Rejected;
}

ELostAndFoundActionResult ILostAndFoundInteractable::PurifyWithTool_Implementation(AActor* Interactor, ULostAndFoundItemDefinition* EquippedTool)
{
	return ELostAndFoundActionResult::Rejected;
}

ELostAndFoundActionResult ILostAndFoundInteractable::PickUp_Implementation(AActor* Interactor)
{
	return ELostAndFoundActionResult::Rejected;
}

bool ILostAndFoundInteractable::IsPurified_Implementation() const
{
	return false;
}
