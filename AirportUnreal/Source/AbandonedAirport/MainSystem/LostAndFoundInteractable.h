// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "LostAndFoundGameplayTypes.h"
#include "LostAndFoundInteractable.generated.h"

class ULostAndFoundItemDefinition;

UINTERFACE(BlueprintType)
class ABANDONEDAIRPORT_API ULostAndFoundInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Contract for any team-created world actor the player can inspect or use.
 * Implement only the actions that make sense for that actor in its Blueprint.
 */
class ABANDONEDAIRPORT_API ILostAndFoundInteractable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Lost and Found|Interaction")
	bool CanInteract(AActor* Interactor) const;
	virtual bool CanInteract_Implementation(AActor* Interactor) const;

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Lost and Found|Interaction")
	FText GetInteractionPrompt(AActor* Interactor) const;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const;

	/** Return an item definition for inventory objects; return nullptr for world mechanisms. */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Lost and Found|Item")
	ULostAndFoundItemDefinition* GetItemDefinition() const;
	virtual ULostAndFoundItemDefinition* GetItemDefinition_Implementation() const;

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Lost and Found|Interaction")
	ELostAndFoundActionResult Interact(AActor* Interactor);
	virtual ELostAndFoundActionResult Interact_Implementation(AActor* Interactor);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Lost and Found|Item")
	ELostAndFoundActionResult InspectWithTool(AActor* Interactor, ULostAndFoundItemDefinition* EquippedTool);
	virtual ELostAndFoundActionResult InspectWithTool_Implementation(AActor* Interactor, ULostAndFoundItemDefinition* EquippedTool);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Lost and Found|Item")
	ELostAndFoundActionResult PurifyWithTool(AActor* Interactor, ULostAndFoundItemDefinition* EquippedTool);
	virtual ELostAndFoundActionResult PurifyWithTool_Implementation(AActor* Interactor, ULostAndFoundItemDefinition* EquippedTool);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Lost and Found|Item")
	ELostAndFoundActionResult PickUp(AActor* Interactor);
	virtual ELostAndFoundActionResult PickUp_Implementation(AActor* Interactor);

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Lost and Found|Item")
	bool IsPurified() const;
	virtual bool IsPurified_Implementation() const;
};
