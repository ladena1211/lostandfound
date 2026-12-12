// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LostAndFoundInteractable.h"
#include "HazardContainmentBox.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EHazardBoxState : uint8
{
	Empty UMETA(DisplayName = "Empty"),
	Sealed UMETA(DisplayName = "Sealed"),
	Delivered UMETA(DisplayName = "Delivered")
};

/**
 * Two-handed Hazard containment crate used to seal purified radioactive items
 * and carry them back to the truck. Blueprint children may replace BoxMesh/materials.
 */
UCLASS(Blueprintable)
class ABANDONEDAIRPORT_API AHazardContainmentBox : public AActor, public ILostAndFoundInteractable
{
	GENERATED_BODY()

public:
	AHazardContainmentBox();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HazardBox")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HazardBox")
	TObjectPtr<UStaticMeshComponent> BoxMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HazardBox")
	TObjectPtr<UPointLightComponent> StatusBeacon;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "HazardBox")
	EHazardBoxState BoxState = EHazardBoxState::Empty;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "HazardBox")
	bool bIsCarried = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "HazardBox")
	FString SealedItemName;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "HazardBox")
	int32 SealedRecoveryIndex = INDEX_NONE;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "HazardBox")
	TWeakObjectPtr<AActor> SealedItemActor;

	UFUNCTION(BlueprintImplementableEvent, Category = "HazardBox")
	void OnBoxStateChanged(EHazardBoxState NewState);

	UFUNCTION(BlueprintCallable, Category = "HazardBox")
	void PickUpBox(USceneComponent* AttachParent, const FVector& RelativeLocation, const FRotator& RelativeRotation);

	UFUNCTION(BlueprintCallable, Category = "HazardBox")
	void DropBox(const FVector& WorldLocation, const FRotator& WorldRotation);

	UFUNCTION(BlueprintCallable, Category = "HazardBox")
	bool SealItem(int32 RecoveryIndex, const FString& ItemName, AActor* ItemActor = nullptr);

	UFUNCTION(BlueprintCallable, Category = "HazardBox")
	void MarkDelivered(const FVector& RestLocation, const FRotator& RestRotation);

	UFUNCTION(BlueprintPure, Category = "HazardBox")
	bool IsSealed() const { return BoxState == EHazardBoxState::Sealed; }

	UFUNCTION(BlueprintPure, Category = "HazardBox")
	bool IsDelivered() const { return BoxState == EHazardBoxState::Delivered; }

	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	virtual ULostAndFoundItemDefinition* GetItemDefinition_Implementation() const override;
	virtual ELostAndFoundActionResult Interact_Implementation(AActor* Interactor) override;

private:
	void UpdateBeaconVisual();
};
