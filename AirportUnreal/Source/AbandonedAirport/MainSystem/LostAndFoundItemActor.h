// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LostAndFoundInteractable.h"
#include "LostAndFoundItemActor.generated.h"

class ULostAndFoundItemDefinition;

/** Recommended parent for teammate-made collectible/tool Blueprints. */
UCLASS(Blueprintable)
class ABANDONEDAIRPORT_API ALostAndFoundItemActor : public AActor, public ILostAndFoundInteractable
{
	GENERATED_BODY()

public:
	ALostAndFoundItemActor();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Item")
	TObjectPtr<ULostAndFoundItemDefinition> ItemDefinition = nullptr;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Lost and Found|Item")
	bool bIsPurified = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Lost and Found|Item")
	bool bWasInspected = false;

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|Item")
	void OnItemInspected(bool bFoundCurse);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|Item")
	void OnItemPurified();

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|Hazard")
	void OnPoltergeistStarted();

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|Hazard")
	void OnPoltergeistResolved();

	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	virtual ULostAndFoundItemDefinition* GetItemDefinition_Implementation() const override;
	virtual ELostAndFoundActionResult Interact_Implementation(AActor* Interactor) override;
	virtual ELostAndFoundActionResult InspectWithTool_Implementation(AActor* Interactor, ULostAndFoundItemDefinition* EquippedTool) override;
	virtual ELostAndFoundActionResult PurifyWithTool_Implementation(AActor* Interactor, ULostAndFoundItemDefinition* EquippedTool) override;
	virtual ELostAndFoundActionResult PickUp_Implementation(AActor* Interactor) override;
	virtual bool IsPurified_Implementation() const override;

	void NotifyPoltergeistStarted();
	void NotifyPoltergeistResolved();

protected:
	virtual void BeginPlay() override;
};
