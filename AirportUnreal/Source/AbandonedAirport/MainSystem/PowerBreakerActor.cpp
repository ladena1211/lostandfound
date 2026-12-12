// Copyright Epic Games, Inc. All Rights Reserved.

#include "PowerBreakerActor.h"
#include "AirportPsychologySubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

APowerBreakerActor::APowerBreakerActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	PanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PanelMesh"));
	PanelMesh->SetupAttachment(Root);
	PanelMesh->SetRelativeScale3D(FVector(100.f));
	PanelMesh->SetRelativeLocation(FVector::ZeroVector);
	PanelMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PanelMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	PanelMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	LeverMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeverMesh"));
	LeverMesh->SetupAttachment(Root);
	LeverMesh->SetRelativeScale3D(FVector(100.f));
	LeverMesh->SetRelativeLocation(FVector(16.8f, 0.f, 26.0f));
	LeverMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> BreakerPanelMesh(TEXT("/Game/Airport/Current/Props/SovietGear/SM_PowerBreaker_Panel.SM_PowerBreaker_Panel"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BreakerLeverMesh(TEXT("/Game/Airport/Current/Props/SovietGear/SM_PowerBreaker_Lever.SM_PowerBreaker_Lever"));
	if (BreakerPanelMesh.Succeeded() && BreakerLeverMesh.Succeeded())
	{
		PanelMesh->SetStaticMesh(BreakerPanelMesh.Object);
		LeverMesh->SetStaticMesh(BreakerLeverMesh.Object);
	}
	else
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (CubeMesh.Succeeded())
		{
			PanelMesh->SetStaticMesh(CubeMesh.Object);
			PanelMesh->SetRelativeScale3D(FVector(0.18f, 0.36f, 0.52f));
			PanelMesh->SetRelativeLocation(FVector(0.f, 0.f, 26.f));
			LeverMesh->SetStaticMesh(CubeMesh.Object);
			LeverMesh->SetRelativeScale3D(FVector(0.24f, 0.05f, 0.05f));
			LeverMesh->SetRelativeLocation(FVector(12.f, 0.f, 26.f));
		}
	}

	IndicatorLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("IndicatorLight"));
	IndicatorLight->SetupAttachment(Root);
	IndicatorLight->SetRelativeLocation(FVector(18.f, 0.f, 44.f));
	IndicatorLight->SetIntensityUnits(ELightUnits::Candelas);
	IndicatorLight->SetIntensity(4.5f);
	IndicatorLight->SetAttenuationRadius(140.f);
	IndicatorLight->SetCastShadows(false);
	IndicatorLight->SetIndirectLightingIntensity(0.f);

	UpdateVisuals();
}

void APowerBreakerActor::BeginPlay()
{
	Super::BeginPlay();
	if (UStaticMesh* BreakerPanelMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Airport/Current/Props/SovietGear/SM_PowerBreaker_Panel.SM_PowerBreaker_Panel")))
	{
		if (PanelMesh)
		{
			PanelMesh->SetStaticMesh(BreakerPanelMesh);
			PanelMesh->EmptyOverrideMaterials();
			PanelMesh->SetRelativeScale3D(FVector(100.f));
			PanelMesh->SetRelativeLocation(FVector::ZeroVector);
		}
	}
	if (UStaticMesh* BreakerLeverMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Airport/Current/Props/SovietGear/SM_PowerBreaker_Lever.SM_PowerBreaker_Lever")))
	{
		if (LeverMesh)
		{
			LeverMesh->SetStaticMesh(BreakerLeverMesh);
			LeverMesh->EmptyOverrideMaterials();
			LeverMesh->SetRelativeScale3D(FVector(100.f));
			LeverMesh->SetRelativeLocation(FVector(16.8f, 0.f, 26.0f));
		}
	}
	UpdateVisuals();
}

void APowerBreakerActor::TogglePower()
{
	SetPowerOn(!bPowerOn);
}

void APowerBreakerActor::SetPowerOn(bool bNewPowerOn)
{
	bPowerOn = bNewPowerOn;
	UpdateVisuals();
	if (UWorld* World = GetWorld())
	{
		if (UAirportPsychologySubsystem* Psych = World->GetSubsystem<UAirportPsychologySubsystem>())
		{
			Psych->SetPowerGridOn(bPowerOn);
		}
	}
	OnPowerStateChanged(bPowerOn);
}

bool APowerBreakerActor::CanInteract_Implementation(AActor* Interactor) const
{
	return IsValid(Interactor);
}

FText APowerBreakerActor::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	return bPowerOn
		? FText::FromString(TEXT("[F]  발전실 전력 차단 (어둠 모드)"))
		: FText::FromString(TEXT("[F]  발전실 전력 투입 (조명 점등)"));
}

ULostAndFoundItemDefinition* APowerBreakerActor::GetItemDefinition_Implementation() const
{
	return nullptr;
}

ELostAndFoundActionResult APowerBreakerActor::Interact_Implementation(AActor* Interactor)
{
	if (!CanInteract_Implementation(Interactor))
	{
		return ELostAndFoundActionResult::Rejected;
	}
	TogglePower();
	return ELostAndFoundActionResult::Completed;
}

void APowerBreakerActor::UpdateVisuals()
{
	if (LeverMesh)
	{
		LeverMesh->SetRelativeRotation(FRotator(bPowerOn ? 78.f : -78.f, 0.f, 0.f));
	}
	if (IndicatorLight)
	{
		IndicatorLight->SetLightColor(bPowerOn ? FLinearColor(0.22f, 0.95f, 0.36f) : FLinearColor(0.95f, 0.22f, 0.14f));
	}
}
