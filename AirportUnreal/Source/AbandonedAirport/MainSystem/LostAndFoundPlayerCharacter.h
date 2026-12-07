// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "LostAndFoundGameplayTypes.h"
#include "LostAndFoundInventoryComponent.h"
#include "LostAndFoundPlayerCharacter.generated.h"

class UCameraComponent;
class ULostAndFoundHUDWidget;
class ULostAndFoundItemDefinition;

/** First-person controls and the bridge between input, inventory, world actors, and UI. */
UCLASS(Blueprintable)
class ABANDONEDAIRPORT_API ALostAndFoundPlayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ALostAndFoundPlayerCharacter();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lost and Found|Player")
	TObjectPtr<UCameraComponent> PlayerCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Lost and Found|Inventory")
	TObjectPtr<ULostAndFoundInventoryComponent> Inventory;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|UI")
	TSubclassOf<ULostAndFoundHUDWidget> HUDWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Inventory")
	TArray<TObjectPtr<ULostAndFoundItemDefinition>> StartingItems;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Interaction", meta = (ClampMin = "50.0"))
	float InteractionDistance = 300.0f;

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Inventory")
	void OpenManual();

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Inventory")
	void ToggleInventory();

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Inventory")
	void EquipInventorySlot(int32 SlotIndex);

	UFUNCTION(BlueprintCallable, Category = "Lost and Found|Inventory")
	void UnequipItem();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
	void MoveForward(float Value);
	void MoveRight(float Value);
	void Turn(float Value);
	void LookUp(float Value);
	void InspectTarget();
	void InteractWithTarget();
	void UpdateFocusedInteractable();
	void TryPickUp(AActor* Target, ULostAndFoundItemDefinition* ItemDefinition);
	void SelectHotbarSlot(int32 SlotIndex);
	void ShowActionResult(ELostAndFoundActionResult Result);
	void ShowMessage(const FText& Message);
	void RefreshInventoryUI();
	void EnsureHUDWidget();

	UFUNCTION()
	void HandleGameEnded(bool bPlayerWon, const FText& Message);
	void SetInventoryInputMode(bool bVisible);

	UFUNCTION()
	void HandleInventoryChanged();

	void EquipSlot0();
	void EquipSlot1();
	void EquipSlot2();
	void EquipSlot3();
	void EquipSlot4();
	void EquipSlot5();
	void EquipSlot6();
	void EquipSlot7();
	void EquipSlot8();
	void EquipSlot9();

	TWeakObjectPtr<AActor> FocusedInteractable;

	UPROPERTY(Transient)
	TObjectPtr<ULostAndFoundHUDWidget> HUDWidget = nullptr;

	FText LastInteractionPrompt;
	float InteractionTraceCooldown = 0.0f;
	bool bInventoryVisible = false;
	bool bGameEnded = false;
};
