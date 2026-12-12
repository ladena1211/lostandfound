// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LostAndFoundInventoryComponent.h"
#include "LostAndFoundHUDWidget.generated.h"

class ULostAndFoundItemDefinition;

/** C++ contract for a UMG Blueprint that draws the inventory, manual, prompts, and end screen. */
UCLASS(Abstract, Blueprintable)
class ABANDONEDAIRPORT_API ULostAndFoundHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|UI")
	void SetInventoryVisible(bool bVisible);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|UI")
	void RefreshInventory(const TArray<FLOFInventorySlot>& InventorySlots, int32 EquippedSlotIndex);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|UI")
	void SetInteractionPrompt(const FText& Prompt);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|UI")
	void ShowGameplayMessage(const FText& Message);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|UI")
	void ShowManual(ULostAndFoundItemDefinition* ManualDefinition);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|UI")
	void ShowGameResult(bool bPlayerWon, const FText& Message);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|UI")
	void SetCarriedBoxState(bool bCarryingBox, bool bBoxSealed, const FText& SealedItemName);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|UI")
	void SetHeadlampState(bool bHeadlampOn);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|UI")
	void SetFlashlightState(bool bFlashlightEquipped, bool bFlashlightOn);
};
