// Copyright Epic Games, Inc. All Rights Reserved.

#include "LostAndFoundInventoryComponent.h"
#include "LostAndFoundItemDefinition.h"

ULostAndFoundInventoryComponent::ULostAndFoundInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Slots.SetNum(SlotCount);
}

void ULostAndFoundInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
	Slots.SetNum(FMath::Max(1, SlotCount));
	EquippedSlotIndex = INDEX_NONE;
}

bool ULostAndFoundInventoryComponent::CanAddItem(ULostAndFoundItemDefinition* ItemDefinition, int32 Quantity) const
{
	if (!IsValid(ItemDefinition) || Quantity <= 0 || Slots.Num() == 0)
	{
		return false;
	}

	int32 Remaining = Quantity;
	const int32 MaxStackSize = FMath::Max(1, ItemDefinition->MaxStackSize);

	if (MaxStackSize > 1)
	{
		for (const FLOFInventorySlot& Slot : Slots)
		{
			const bool bSameItem = !Slot.IsEmpty() && (Slot.ItemDefinition == ItemDefinition
				|| (!ItemDefinition->ItemId.IsNone() && Slot.ItemDefinition->ItemId == ItemDefinition->ItemId));
			if (bSameItem)
			{
				Remaining -= FMath::Max(0, MaxStackSize - Slot.Quantity);
				if (Remaining <= 0)
				{
					return true;
				}
			}
		}
	}

	for (const FLOFInventorySlot& Slot : Slots)
	{
		if (Slot.IsEmpty())
		{
			Remaining -= MaxStackSize;
			if (Remaining <= 0)
			{
				return true;
			}
		}
	}

	return false;
}

bool ULostAndFoundInventoryComponent::TryAddItem(ULostAndFoundItemDefinition* ItemDefinition, int32 Quantity)
{
	if (!CanAddItem(ItemDefinition, Quantity))
	{
		return false;
	}

	int32 Remaining = Quantity;
	const int32 MaxStackSize = FMath::Max(1, ItemDefinition->MaxStackSize);

	if (MaxStackSize > 1)
	{
		for (FLOFInventorySlot& Slot : Slots)
		{
			const bool bSameItem = !Slot.IsEmpty() && (Slot.ItemDefinition == ItemDefinition
				|| (!ItemDefinition->ItemId.IsNone() && Slot.ItemDefinition->ItemId == ItemDefinition->ItemId));
			if (bSameItem)
			{
				const int32 Space = FMath::Max(0, MaxStackSize - Slot.Quantity);
				if (Space <= 0)
				{
					continue;
				}
				const int32 Added = FMath::Min(Remaining, Space);
				Slot.Quantity += Added;
				Remaining -= Added;
				if (Remaining <= 0)
				{
					BroadcastInventoryChanged();
					return true;
				}
			}
		}
	}

	for (FLOFInventorySlot& Slot : Slots)
	{
		if (Slot.IsEmpty())
		{
			const int32 Added = FMath::Min(Remaining, MaxStackSize);
			Slot.ItemDefinition = ItemDefinition;
			Slot.Quantity = Added;
			Remaining -= Added;
			if (Remaining <= 0)
			{
				BroadcastInventoryChanged();
				return true;
			}
		}
	}

	return false;
}

bool ULostAndFoundInventoryComponent::TryAddItemToSlot(int32 SlotIndex, ULostAndFoundItemDefinition* ItemDefinition, int32 Quantity)
{
	if (!Slots.IsValidIndex(SlotIndex) || !IsValid(ItemDefinition) || Quantity <= 0)
	{
		return false;
	}

	FLOFInventorySlot& Slot = Slots[SlotIndex];
	const int32 MaxStackSize = FMath::Max(1, ItemDefinition->MaxStackSize);
	if (Slot.IsEmpty())
	{
		Slot.ItemDefinition = ItemDefinition;
		Slot.Quantity = FMath::Min(Quantity, MaxStackSize);
		BroadcastInventoryChanged();
		return true;
	}

	const bool bSameItem = Slot.ItemDefinition == ItemDefinition
		|| (!ItemDefinition->ItemId.IsNone() && Slot.ItemDefinition->ItemId == ItemDefinition->ItemId);
	if (bSameItem && Slot.Quantity < MaxStackSize)
	{
		Slot.Quantity = FMath::Min(MaxStackSize, Slot.Quantity + Quantity);
		BroadcastInventoryChanged();
		return true;
	}

	return false;
}

bool ULostAndFoundInventoryComponent::SwapSlots(int32 IndexA, int32 IndexB)
{
	if (!Slots.IsValidIndex(IndexA) || !Slots.IsValidIndex(IndexB) || IndexA == IndexB)
	{
		return false;
	}

	Slots.Swap(IndexA, IndexB);
	if (EquippedSlotIndex == IndexA)
	{
		EquippedSlotIndex = Slots[IndexB].IsEmpty() ? INDEX_NONE : IndexB;
	}
	else if (EquippedSlotIndex == IndexB)
	{
		EquippedSlotIndex = Slots[IndexA].IsEmpty() ? INDEX_NONE : IndexA;
	}

	BroadcastInventoryChanged();
	return true;
}

bool ULostAndFoundInventoryComponent::RemoveItemFromSlot(int32 SlotIndex, int32 Quantity)
{
	if (!Slots.IsValidIndex(SlotIndex) || Quantity <= 0 || Slots[SlotIndex].IsEmpty())
	{
		return false;
	}

	FLOFInventorySlot& Slot = Slots[SlotIndex];
	Slot.Quantity = FMath::Max(0, Slot.Quantity - Quantity);
	if (Slot.Quantity <= 0)
	{
		Slot.ItemDefinition = nullptr;
		Slot.Quantity = 0;
		if (EquippedSlotIndex == SlotIndex)
		{
			EquippedSlotIndex = INDEX_NONE;
		}
	}

	BroadcastInventoryChanged();
	return true;
}

int32 ULostAndFoundInventoryComponent::FindFirstSlotByItemId(FName ItemId) const
{
	if (ItemId.IsNone())
	{
		return INDEX_NONE;
	}
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		if (!Slots[Index].IsEmpty() && Slots[Index].ItemDefinition->ItemId == ItemId)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool ULostAndFoundInventoryComponent::EquipSlot(int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex) || Slots[SlotIndex].IsEmpty())
	{
		return false;
	}

	if (EquippedSlotIndex == SlotIndex)
	{
		Unequip();
		return true;
	}

	EquippedSlotIndex = SlotIndex;
	OnEquippedItemChanged.Broadcast(EquippedSlotIndex, GetEquippedItemDefinition());
	OnInventoryChanged.Broadcast();
	return true;
}

void ULostAndFoundInventoryComponent::Unequip()
{
	if (EquippedSlotIndex != INDEX_NONE)
	{
		EquippedSlotIndex = INDEX_NONE;
		OnEquippedItemChanged.Broadcast(INDEX_NONE, nullptr);
		OnInventoryChanged.Broadcast();
	}
}

ULostAndFoundItemDefinition* ULostAndFoundInventoryComponent::GetEquippedItemDefinition() const
{
	return Slots.IsValidIndex(EquippedSlotIndex) ? Slots[EquippedSlotIndex].ItemDefinition.Get() : nullptr;
}

void ULostAndFoundInventoryComponent::BroadcastInventoryChanged()
{
	OnInventoryChanged.Broadcast();
	OnEquippedItemChanged.Broadcast(EquippedSlotIndex, GetEquippedItemDefinition());
}
