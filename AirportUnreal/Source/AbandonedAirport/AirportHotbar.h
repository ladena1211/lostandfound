#pragma once

#include "CoreMinimal.h"
#include "MainSystem/LostAndFoundInventoryComponent.h"

namespace AirportHotbar
{
constexpr int32 KeyCount = 4;
constexpr int32 CellCount = 9;
constexpr int32 KeyBase = 50;

inline int32 GKeys[KeyCount] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
inline TWeakObjectPtr<const ULostAndFoundInventoryComponent> GOwner;

inline bool IsKey(int32 Code) { return Code >= KeyBase && Code < KeyBase + KeyCount; }

inline bool IsFilled(const ULostAndFoundInventoryComponent* Bag, int32 Cell)
{
    return Bag && Bag->GetSlots().IsValidIndex(Cell) && !Bag->GetSlots()[Cell].IsEmpty();
}

inline int32 CellOf(const ULostAndFoundInventoryComponent* Bag, int32 Code)
{
    const int32 Cell = IsKey(Code) ? GKeys[Code - KeyBase] : Code;
    return IsFilled(Bag, Cell) ? Cell : INDEX_NONE;
}

inline int32 KeyOf(int32 Cell)
{
    for (int32 Key = 0; Key < KeyCount; ++Key) if (Cell != INDEX_NONE && GKeys[Key] == Cell) return Key;
    return INDEX_NONE;
}

inline void Prune(const ULostAndFoundInventoryComponent* Bag)
{
    for (int32& Cell : GKeys) if (!IsFilled(Bag, Cell)) Cell = INDEX_NONE;
}

inline void Bind(const ULostAndFoundInventoryComponent* Bag)
{
    if (GOwner.Get() == Bag) return;
    GOwner = Bag;
    for (int32& Cell : GKeys) Cell = INDEX_NONE;
}

inline void UnequipIfUnbound(ULostAndFoundInventoryComponent& Bag)
{
    if (Bag.GetEquippedSlotIndex() != INDEX_NONE && KeyOf(Bag.GetEquippedSlotIndex()) == INDEX_NONE) Bag.Unequip();
}

inline void Assign(ULostAndFoundInventoryComponent& Bag, int32 Key, int32 Cell, bool bToggle)
{
    if (Key < 0 || Key >= KeyCount || !IsFilled(&Bag, Cell)) return;
    Prune(&Bag);
    const int32 Current = KeyOf(Cell);
    if (Current == Key) { if (bToggle) GKeys[Key] = INDEX_NONE; }
    else if (Current != INDEX_NONE) Swap(GKeys[Current], GKeys[Key]);
    else GKeys[Key] = Cell;
    UnequipIfUnbound(Bag);
}

inline void Move(ULostAndFoundInventoryComponent& Bag, int32 From, int32 To)
{
    const int32 Cell = CellOf(&Bag, From);
    if (Cell == INDEX_NONE || From == To) return;
    if (IsKey(To)) { Assign(Bag, To - KeyBase, Cell, false); return; }
    if (IsKey(From)) { GKeys[From - KeyBase] = INDEX_NONE; UnequipIfUnbound(Bag); return; }
    if (!Bag.SwapSlots(From, To)) return;
    for (int32& Bound : GKeys)
    {
        if (Bound == From) Bound = To;
        else if (Bound == To) Bound = From;
    }
}

inline bool Add(ULostAndFoundInventoryComponent& Bag, ULostAndFoundItemDefinition* Item, bool& bOutUnbound)
{
    bOutUnbound = false;
    Prune(&Bag);
    TArray<bool> Before;
    for (int32 Cell = 0; Cell < Bag.GetSlots().Num(); ++Cell) Before.Add(IsFilled(&Bag, Cell));
    if (!Bag.TryAddItem(Item, 1)) return false;
    for (int32 Cell = 0; Cell < Before.Num(); ++Cell)
    {
        if (Before[Cell] || !IsFilled(&Bag, Cell)) continue;
        bOutUnbound = true;
        for (int32& Bound : GKeys) if (Bound == INDEX_NONE) { Bound = Cell; bOutUnbound = false; break; }
    }
    return true;
}
}
