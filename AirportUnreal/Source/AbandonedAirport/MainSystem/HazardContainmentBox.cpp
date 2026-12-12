// Copyright Epic Games, Inc. All Rights Reserved.

#include "HazardContainmentBox.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float HazardBoxMeshScale = 150.f;
}

AHazardContainmentBox::AHazardContainmentBox()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	BoxMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BoxMesh"));
	BoxMesh->SetupAttachment(Root);
	BoxMesh->SetMobility(EComponentMobility::Movable);
	BoxMesh->SetRelativeScale3D(FVector(HazardBoxMeshScale));
	BoxMesh->SetRelativeLocation(FVector::ZeroVector);
	BoxMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BoxMesh->SetCollisionResponseToAllChannels(ECR_Block);
	BoxMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> HazardBoxMesh(TEXT("/Game/Airport/Current/Props/SovietGear/SM_HazardContainmentBox.SM_HazardContainmentBox"));
	if (HazardBoxMesh.Succeeded())
	{
		BoxMesh->SetStaticMesh(HazardBoxMesh.Object);
	}
	else
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (CubeMesh.Succeeded())
		{
			BoxMesh->SetStaticMesh(CubeMesh.Object);
			BoxMesh->SetRelativeScale3D(FVector(0.32f, 0.24f, 0.20f));
			BoxMesh->SetRelativeLocation(FVector(0.f, 0.f, 10.f));
		}
	}

	StatusBeacon = CreateDefaultSubobject<UPointLightComponent>(TEXT("StatusBeacon"));
	StatusBeacon->SetupAttachment(Root);
	StatusBeacon->SetRelativeLocation(FVector(0.f, 0.f, 46.f));
	StatusBeacon->SetIntensityUnits(ELightUnits::Candelas);
	StatusBeacon->SetIntensity(3.5f);
	StatusBeacon->SetAttenuationRadius(110.f);
	StatusBeacon->SetCastShadows(false);
	StatusBeacon->SetIndirectLightingIntensity(0.f);

	UpdateBeaconVisual();
}

void AHazardContainmentBox::PickUpBox(USceneComponent* AttachParent, const FVector& RelativeLocation, const FRotator& RelativeRotation)
{
	if (!AttachParent || BoxState == EHazardBoxState::Delivered)
	{
		return;
	}

	bIsCarried = true;
	SetActorEnableCollision(false);
	if (StatusBeacon)
	{
		StatusBeacon->SetIntensity(0.f);
		StatusBeacon->SetVisibility(false);
	}
	if (BoxMesh)
	{
		BoxMesh->SetRelativeScale3D(FVector(HazardBoxMeshScale));
		BoxMesh->SetRelativeLocation(FVector::ZeroVector);
		BoxMesh->SetCastShadow(false);
		BoxMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	}
	AttachToComponent(AttachParent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	SetActorRelativeLocation(RelativeLocation);
	SetActorRelativeRotation(RelativeRotation);
}

void AHazardContainmentBox::DropBox(const FVector& WorldLocation, const FRotator& WorldRotation)
{
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	bIsCarried = false;
	SetActorLocationAndRotation(WorldLocation, WorldRotation, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorEnableCollision(true);
	if (BoxMesh)
	{
		BoxMesh->SetRelativeScale3D(FVector(HazardBoxMeshScale));
		BoxMesh->SetRelativeLocation(FVector::ZeroVector);
		BoxMesh->SetCastShadow(true);
		BoxMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::None);
	}
}

bool AHazardContainmentBox::SealItem(int32 RecoveryIndex, const FString& ItemName, AActor* ItemActor)
{
	if (BoxState != EHazardBoxState::Empty)
	{
		return false;
	}

	BoxState = EHazardBoxState::Sealed;
	SealedRecoveryIndex = RecoveryIndex;
	SealedItemName = ItemName;
	SealedItemActor = ItemActor;
	UpdateBeaconVisual();
	OnBoxStateChanged(BoxState);
	return true;
}

void AHazardContainmentBox::MarkDelivered(const FVector& RestLocation, const FRotator& RestRotation)
{
	DropBox(RestLocation, RestRotation);
	BoxState = EHazardBoxState::Delivered;
	UpdateBeaconVisual();
	OnBoxStateChanged(BoxState);
}

bool AHazardContainmentBox::CanInteract_Implementation(AActor* Interactor) const
{
	return !bIsCarried && BoxState != EHazardBoxState::Delivered;
}

FText AHazardContainmentBox::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	if (BoxState == EHazardBoxState::Sealed)
	{
		return FText::FromString(FString::Printf(TEXT("[F]  봉인된 Hazard 박스 들기 (%s)"), *SealedItemName));
	}
	return FText::FromString(TEXT("[F]  Hazard 봉인 박스 들기"));
}

ULostAndFoundItemDefinition* AHazardContainmentBox::GetItemDefinition_Implementation() const
{
	return nullptr;
}

ELostAndFoundActionResult AHazardContainmentBox::Interact_Implementation(AActor* Interactor)
{
	return CanInteract_Implementation(Interactor) ? ELostAndFoundActionResult::Completed : ELostAndFoundActionResult::Rejected;
}

void AHazardContainmentBox::UpdateBeaconVisual()
{
	if (!StatusBeacon || !StatusBeacon->IsVisible())
	{
		return;
	}

	switch (BoxState)
	{
	case EHazardBoxState::Empty:
		StatusBeacon->SetLightColor(FLinearColor(0.95f, 0.58f, 0.12f));
		StatusBeacon->SetIntensity(3.5f);
		break;
	case EHazardBoxState::Sealed:
		StatusBeacon->SetLightColor(FLinearColor(0.18f, 0.85f, 0.72f));
		StatusBeacon->SetIntensity(5.5f);
		break;
	case EHazardBoxState::Delivered:
		StatusBeacon->SetLightColor(FLinearColor(0.20f, 0.92f, 0.35f));
		StatusBeacon->SetIntensity(2.0f);
		break;
	}
}
