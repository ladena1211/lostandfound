// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LostAndFoundInteractable.h"
#include "PowerBreakerActor.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Generator room power breaker lever.
 * Raising the lever powers interior airport lights (easier exploration, enables Light-triggered anomalies);
 * lowering it plunges the terminal into darkness (enables Dark-triggered anomalies).
 */
UCLASS(Blueprintable)
class ABANDONEDAIRPORT_API APowerBreakerActor : public AActor, public ILostAndFoundInteractable
{
	GENERATED_BODY()

public:
	APowerBreakerActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PowerBreaker")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PowerBreaker")
	TObjectPtr<UStaticMeshComponent> PanelMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PowerBreaker")
	TObjectPtr<UStaticMeshComponent> LeverMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "PowerBreaker")
	TObjectPtr<UPointLightComponent> IndicatorLight;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "PowerBreaker")
	bool bPowerOn = false;

	UFUNCTION(BlueprintImplementableEvent, Category = "PowerBreaker")
	void OnPowerStateChanged(bool bNewPowerOn);

	UFUNCTION(BlueprintCallable, Category = "PowerBreaker")
	void TogglePower();

	UFUNCTION(BlueprintCallable, Category = "PowerBreaker")
	void SetPowerOn(bool bNewPowerOn);

	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	virtual ULostAndFoundItemDefinition* GetItemDefinition_Implementation() const override;
	virtual ELostAndFoundActionResult Interact_Implementation(AActor* Interactor) override;

protected:
	virtual void BeginPlay() override;

private:
	void UpdateVisuals();
};
