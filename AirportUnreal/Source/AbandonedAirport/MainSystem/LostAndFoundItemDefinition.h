// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "LostAndFoundGameplayTypes.h"
#include "LostAndFoundItemDefinition.generated.h"

class UTexture2D;

/** Editable, reusable rules and UI data for a Lost and Found item. */
UCLASS(BlueprintType)
class ABANDONEDAIRPORT_API ULostAndFoundItemDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Stable key used to connect actor Blueprints, inventory entries, and item rules. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	FName ItemId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	ELostAndFoundItemCategory Category = ELostAndFoundItemCategory::Other;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI", meta = (MultiLine = "true"))
	FText Description;

	/** Optional icon. Meshes and materials remain on the team's actor/visual assets. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSoftObjectPtr<UTexture2D> InventoryIcon;

	/** For cursed lost items, IDs of the matching tools. Leave empty for other categories. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Rules")
	FName RequiredInspectionToolId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Rules")
	FName RequiredPurificationToolId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Rules")
	bool bCanBePickedUp = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Lost and Found|Rules", meta = (ClampMin = "1"))
	int32 MaxStackSize = 1;
};
