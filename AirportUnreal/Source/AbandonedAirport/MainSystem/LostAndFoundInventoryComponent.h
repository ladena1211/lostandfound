// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LostAndFoundInventoryComponent.generated.h"

class ULostAndFoundItemDefinition;

USTRUCT(BlueprintType)
struct FLOFInventorySlot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<ULostAndFoundItemDefinition> ItemDefinition = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Inventory")
	int32 Quantity = 0;

	bool IsEmpty() const { return ItemDefinition == nullptr || Quantity <= 0; }
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLOFInventoryChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLOFEquippedItemChanged, int32, SlotIndex, ULostAndFoundItemDefinition*, ItemDefinition);

/** Four-slot inventory and equipped-item state shared by player and UI. */
UCLASS(ClassGroup = (LostAndFound), BlueprintType, meta = (BlueprintSpawnableComponent))
class ABANDONEDAIRPORT_API ULostAndFoundInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULostAndFoundInventoryComponent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Inventory", meta = (ClampMin = "1"))
	int32 SlotCount = 4;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Inventory")
	TArray<FLOFInventorySlot> Slots;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Inventory")
	int32 EquippedSlotIndex = INDEX_NONE;

	UPROPERTY(BlueprintAssignable, Category = "Inventory|Events")
	FLOFInventoryChanged OnInventoryChanged;

	UPROPERTY(BlueprintAssignable, Category = "Inventory|Events")
	FLOFEquippedItemChanged OnEquippedItemChanged;

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool CanAddItem(ULostAndFoundItemDefinition* ItemDefinition, int32 Quantity = 1) const;

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool TryAddItem(ULostAndFoundItemDefinition* ItemDefinition, int32 Quantity = 1);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool TryAddItemToSlot(int32 SlotIndex, ULostAndFoundItemDefinition* ItemDefinition, int32 Quantity = 1);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool SwapSlots(int32 IndexA, int32 IndexB);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool RemoveItemFromSlot(int32 SlotIndex, int32 Quantity = 1);

	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 FindFirstSlotByItemId(FName ItemId) const;

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool EquipSlot(int32 SlotIndex);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void Unequip();

	UFUNCTION(BlueprintPure, Category = "Inventory")
	ULostAndFoundItemDefinition* GetEquippedItemDefinition() const;

	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetEquippedSlotIndex() const { return EquippedSlotIndex; }

	const TArray<FLOFInventorySlot>& GetSlots() const { return Slots; }

protected:
	virtual void BeginPlay() override;

private:
	void BroadcastInventoryChanged();
};
