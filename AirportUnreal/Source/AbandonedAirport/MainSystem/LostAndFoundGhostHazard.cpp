// Copyright Epic Games, Inc. All Rights Reserved.

#include "LostAndFoundGhostHazard.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "LostAndFoundGameState.h"
#include "Kismet/GameplayStatics.h"

ALostAndFoundGhostHazard::ALostAndFoundGhostHazard()
{
	PrimaryActorTick.bCanEverTick = true;
	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	SetRootComponent(CollisionSphere);
	CollisionSphere->InitSphereRadius(90.0f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	CollisionSphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionSphere->SetGenerateOverlapEvents(true);
}

void ALostAndFoundGhostHazard::BeginPlay()
{
	Super::BeginPlay();
	HomeLocation = GetActorLocation();
	ChooseNextDestination();
	CollisionSphere->OnComponentBeginOverlap.AddDynamic(this, &ALostAndFoundGhostHazard::HandleOverlap);
}

void ALostAndFoundGhostHazard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bIsActive)
	{
		return;
	}

	if (FVector::DistSquared2D(GetActorLocation(), Destination) <= FMath::Square(100.0f))
	{
		ChooseNextDestination();
		return;
	}

	const FVector NextLocation = FMath::VInterpConstantTo(GetActorLocation(), Destination, DeltaSeconds, MoveSpeed);
	FHitResult Hit;
	SetActorLocation(NextLocation, true, &Hit);
	if (Hit.bBlockingHit)
	{
		ChooseNextDestination();
	}
}

void ALostAndFoundGhostHazard::ActivateForDuration(float DurationSeconds)
{
	bIsActive = true;
	SetLifeSpan(FMath::Max(0.1f, DurationSeconds));
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ChooseNextDestination();
}

void ALostAndFoundGhostHazard::DeactivateGhost()
{
	bIsActive = false;
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetLifeSpan(0.1f);
}

void ALostAndFoundGhostHazard::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!bIsActive || OtherActor != UGameplayStatics::GetPlayerCharacter(this, 0))
	{
		return;
	}

	// Respect hiding states from the airport locker/desk hiding system.
	if (OtherActor->ActorHasTag(TEXT("HiddenInLocker")) || OtherActor->ActorHasTag(TEXT("HiddenUnderDesk")))
	{
		return;
	}

	if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
	{
		GameState->ReportPlayerDeath(NSLOCTEXT("LostAndFound", "GhostTouchedPlayer", "귀신에게 붙잡혔습니다."));
	}
}

void ALostAndFoundGhostHazard::ChooseNextDestination()
{
	FVector RandomDirection = FMath::VRand();
	RandomDirection.Z = 0.0f;
	RandomDirection = RandomDirection.GetSafeNormal();
	if (RandomDirection.IsNearlyZero())
	{
		RandomDirection = FVector::ForwardVector;
	}

	Destination = HomeLocation + RandomDirection * FMath::FRandRange(WanderRadius * 0.25f, WanderRadius);
	Destination.Z = GetActorLocation().Z;
}
