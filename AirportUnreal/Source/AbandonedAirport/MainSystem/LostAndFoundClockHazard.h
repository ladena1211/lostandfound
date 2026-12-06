// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LostAndFoundInteractable.h"
#include "LostAndFoundClockHazard.generated.h"

class ULostAndFoundItemDefinition;

/** Team-made clock Blueprint can inherit this class and add its mesh/materials. */
UCLASS(Blueprintable)
class ABANDONEDAIRPORT_API ALostAndFoundClockHazard : public AActor, public ILostAndFoundInteractable
{
	GENERATED_BODY()

public:
	ALostAndFoundClockHazard();

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Lost and Found|Hazard")
	bool bClockHazardActive = false;

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|Hazard")
	void OnClockHazardStateChanged(bool bIsActive);

	UFUNCTION(BlueprintImplementableEvent, Category = "Lost and Found|Hazard")
	void OnClockExploded();

	void SetClockHazardActive(bool bIsActive);
	void TriggerExplosion();

	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	virtual ULostAndFoundItemDefinition* GetItemDefinition_Implementation() const override;
	virtual ELostAndFoundActionResult Interact_Implementation(AActor* Interactor) override;

protected:
	virtual void BeginPlay() override;
};
