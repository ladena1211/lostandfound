// Copyright Epic Games, Inc. All Rights Reserved.

#include "LostAndFoundGhostHazard.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "LostAndFoundGameState.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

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
	GhostVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GhostVisual"));
	GhostVisual->SetupAttachment(CollisionSphere);
	GhostVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GhostVisual->SetGenerateOverlapEvents(false);
	GhostVisual->SetRelativeLocation(FVector(0.0f, 0.0f, -221.0f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ClothGhostMesh(TEXT("/Game/Characters/ClothGhost/ClothGhost.ClothGhost"));
	if (ClothGhostMesh.Succeeded())
	{
		GhostVisual->SetStaticMesh(ClothGhostMesh.Object);
	}
}

void ALostAndFoundGhostHazard::BeginPlay()
{
	Super::BeginPlay();
	CollisionSphere->OnComponentBeginOverlap.AddDynamic(this, &ALostAndFoundGhostHazard::HandleOverlap);
}

void ALostAndFoundGhostHazard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bIsActive)
	{
		return;
	}

	ACharacter* PlayerCharacter = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!IsValid(PlayerCharacter)) return;

	const FVector CurrentLocation = GetActorLocation();
	FVector Direction = PlayerCharacter->GetActorLocation() - CurrentLocation;
	Direction.Z = 0.0f;
	Direction = Direction.GetSafeNormal();
	if (Direction.IsNearlyZero()) return;

	SetActorRotation(FRotator(0.0f, Direction.Rotation().Yaw, 0.0f));
	const float MoveDistance = MoveSpeed * DeltaSeconds;
	FHitResult Hit;
	SetActorLocation(CurrentLocation + Direction * MoveDistance, true, &Hit);
	if (Hit.bBlockingHit)
	{
		const FVector SlideDirection = FVector::VectorPlaneProject(Direction, Hit.Normal).GetSafeNormal();
		if (!SlideDirection.IsNearlyZero())
		{
			const float RemainingDistance = MoveDistance * (1.0f - Hit.Time);
			SetActorLocation(GetActorLocation() + SlideDirection * RemainingDistance, true);
		}
	}
}

void ALostAndFoundGhostHazard::ActivateForDuration(float DurationSeconds)
{
	bIsActive = true;
	SetLifeSpan(FMath::Max(0.1f, DurationSeconds));
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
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
