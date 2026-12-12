#include "LostAndFoundGhostHazard.h"
#include "AirportPsychologySubsystem.h"
#include "../AirportAtmosphere.h"
#include "../AirportDoor.h"
#include "../AirportGameConfig.h"
#include "../AirportRunFlow.h"
#include "../AirportGhostDirectorSubsystem.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "LostAndFoundGameState.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
bool IsInHidingPlace(const ACharacter& Player)
{
	return Player.ActorHasTag(TEXT("HiddenInLocker")) || Player.ActorHasTag(TEXT("HiddenUnderDesk"));
}
}

ALostAndFoundGhostHazard::ALostAndFoundGhostHazard()
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	SetRootComponent(CollisionSphere);
	CollisionSphere->InitSphereRadius(90.0f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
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

	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!IsValid(Player)) return;

	if (WarningTime > 0.f)
	{
		RecordTrail(Player->GetActorLocation());
		WarningTime -= DeltaSeconds;
		if (WarningTime > 0.f) return;
		Appear(*Player);
	}

	const bool bOutOfReach = UpdateHiding(*Player, DeltaSeconds);
	if (bOutOfReach && !bSawHiding) return;

	const UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();
	if (bStartedInside && !Psych->IsPlayerInsideBuilding()) return;

	if (bOutOfReach)
	{
		SearchHidingPlace(*Player, DeltaSeconds);
		return;
	}

	const FVector PlayerLocation = Player->GetActorLocation();
	if (!bWasHiding) RecordTrail(PlayerLocation);
	MoveTowards(ChooseTarget(PlayerLocation, Player, DeltaSeconds), DeltaSeconds);
	TryCatch(*Player);
}

void ALostAndFoundGhostHazard::SearchHidingPlace(const ACharacter& Player, float DeltaSeconds)
{
	constexpr float ArrivalRadius = 45.f;
	constexpr float PauseDuration = .9f;
	if (AtHideoutTime <= 0.f && FVector::Dist2D(GetActorLocation(), HideEntrance) > ArrivalRadius)
	{
		MoveTowards(ChooseTarget(HideEntrance, &Player, DeltaSeconds), DeltaSeconds);
		return;
	}

	AtHideoutTime += DeltaSeconds;
	const float FacingYaw = (Player.GetActorLocation() - GetActorLocation()).Rotation().Yaw;
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, FacingYaw, 0.f), DeltaSeconds, 8.f));
	if (AtHideoutTime >= PauseDuration) Seize();
}

bool ALostAndFoundGhostHazard::CanSee(const ACharacter& Player) const
{
	const FVector PlayerLocation = Player.GetActorLocation();
	const FVector Eye(GetActorLocation().X, GetActorLocation().Y, PlayerLocation.Z + 50.f);
	if (FVector::Dist2D(Eye, PlayerLocation) > UAirportGameConfig::Get()->GhostSightRange) return false;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(GhostSight), false, this);
	Params.AddIgnoredActor(&Player);
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, PlayerLocation + FVector(0.f, 0.f, 30.f), ECC_Visibility, Params);
}

bool ALostAndFoundGhostHazard::UpdateHiding(const ACharacter& Player, float DeltaSeconds)
{
	const UAirportDoorInput* Input = GetWorld()->GetSubsystem<UAirportDoorInput>();
	const bool bOutOfReach = IsInHidingPlace(Player);
	const bool bHiding = bOutOfReach || Input->IsHiding();

	if (!bHiding)
	{
		bWasHiding = bSawHiding = false;
		AtHideoutTime = 0.f;
		HideEntrance = Player.GetActorLocation();
		SinceSeen = CanSee(Player) ? 0.f : SinceSeen + DeltaSeconds;
		return false;
	}

	if (!bWasHiding && HideEntrance.IsZero()) HideEntrance = Player.GetActorLocation();

	constexpr float MemoryWindow = .35f;
	const bool bSeenJustBefore = !bWasHiding && SinceSeen < MemoryWindow;
	const bool bSeenClimbingIn = !bOutOfReach && CanSee(Player);
	if (!bSawHiding && (bSeenJustBefore || bSeenClimbingIn))
	{
		bSawHiding = true;
		AirportNotice::Show(this, 414, 2.4f, FColor(205, 197, 180), TEXT("눈이 마주쳤다."));
	}
	bWasHiding = true;
	return bOutOfReach;
}

void ALostAndFoundGhostHazard::MoveTowards(const FVector& Target, float DeltaSeconds)
{
	const FVector CurrentLocation = GetActorLocation();
	FVector Offset = Target - CurrentLocation;
	Offset.Z = 0.f;
	const float Distance = Offset.Size();
	if (Distance > 1.f)
	{
		const FVector Direction = Offset / Distance;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, Direction.Rotation().Yaw, 0.f), DeltaSeconds, 8.f));
		SetActorLocation(CurrentLocation + Direction * FMath::Min(MoveSpeed * DeltaSeconds, Distance));
	}
}

bool ALostAndFoundGhostHazard::IsPathClear(const FVector& From, const FVector& To, const AActor* Target) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GhostPath), false, this);
	Params.AddIgnoredActor(Target);
	FHitResult Hit;
	return !GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(28.f), Params);
}

void ALostAndFoundGhostHazard::RecordTrail(const FVector& PlayerLocation)
{
	constexpr float TrailSpacing = 55.f;
	if (Trail.IsEmpty() || FVector::Dist2D(Trail.Last(), PlayerLocation) > TrailSpacing)
	{
		Trail.Add(PlayerLocation);
	}
}

FVector ALostAndFoundGhostHazard::ChooseTarget(const FVector& PlayerLocation, const AActor* Player, float DeltaSeconds)
{
	const FVector From(GetActorLocation().X, GetActorLocation().Y, PlayerLocation.Z);
	while (Trail.IsValidIndex(TrailIndex) && FVector::Dist2D(From, Trail[TrailIndex]) < 22.f)
	{
		++TrailIndex;
	}

	LookTimer -= DeltaSeconds;
	if (LookTimer <= 0.f)
	{
		LookTimer = 0.12f;
		bPlayerInReach = IsPathClear(From, PlayerLocation, Player);
		if (bPlayerInReach)
		{
			TrailIndex = FMath::Max(0, Trail.Num() - 1);
		}
		else
		{
			SkipAheadOnTrail(From, Player);
		}
	}

	if (bPlayerInReach || !Trail.IsValidIndex(TrailIndex)) return PlayerLocation;
	return Trail[TrailIndex];
}

void ALostAndFoundGhostHazard::SkipAheadOnTrail(const FVector& From, const AActor* Player)
{
	const int32 Furthest = FMath::Min(TrailIndex + 8, Trail.Num() - 1);
	for (int32 Index = Furthest; Index > TrailIndex; --Index)
	{
		if (IsPathClear(From, Trail[Index], Player))
		{
			TrailIndex = Index;
			return;
		}
	}
}

void ALostAndFoundGhostHazard::Appear(const ACharacter& Player)
{
	constexpr float NearestAppearance = 300.f;
	WarningTime = 0.f;

	if (FVector::Dist2D(GetActorLocation(), Player.GetActorLocation()) < NearestAppearance)
	{
		SetActorLocation(GetWorld()->GetSubsystem<UAirportGhostDirectorSubsystem>()->ResolveSpawnLocation(Player));
		Trail.Reset();
		TrailIndex = 0;
	}

	const float FacingYaw = (Player.GetActorLocation() - GetActorLocation()).Rotation().Yaw;
	SetActorRotation(FRotator(0.f, FacingYaw, 0.f));
	GhostVisual->SetVisibility(true);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	AirportAudio::Play(this, TEXT("Sting"), .55f);
}

void ALostAndFoundGhostHazard::ActivateForDuration(float DurationSeconds, float WarningSeconds)
{
	bIsActive = true;
	bStartedInside = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>()->IsPlayerInsideBuilding();
	Trail.Reset();
	TrailIndex = 0;
	WarningTime = WarningSeconds;
	SetLifeSpan(DurationSeconds + WarningSeconds);
	AirportAudio::Attach(CollisionSphere, TEXT("GhostLoop"), 1.1f);

	const bool bVisibleNow = WarningSeconds <= 0.f;
	GhostVisual->SetVisibility(bVisibleNow);
	CollisionSphere->SetCollisionEnabled(bVisibleNow ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	if (bVisibleNow) AirportAudio::Play(this, TEXT("Sting"), .55f);
}

void ALostAndFoundGhostHazard::DeactivateGhost()
{
	bIsActive = false;
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetLifeSpan(0.1f);
}

void ALostAndFoundGhostHazard::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (Player && OtherActor == Player) TryCatch(*Player);
}

void ALostAndFoundGhostHazard::TryCatch(const ACharacter& Player)
{
	if (!bIsActive || WarningTime > 0.f || IsInHidingPlace(Player)) return;

	const FVector PlayerLocation = Player.GetActorLocation();
	const FVector From(GetActorLocation().X, GetActorLocation().Y, PlayerLocation.Z);
	const float CatchDistance = CollisionSphere->GetScaledSphereRadius() + 34.f;
	if (FVector::Dist2D(From, PlayerLocation) > CatchDistance) return;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(GhostCatch), false, this);
	Params.AddIgnoredActor(&Player);
	FHitResult Wall;
	if (GetWorld()->LineTraceSingleByChannel(Wall, From, PlayerLocation, ECC_Visibility, Params)) return;

	Seize();
}

void ALostAndFoundGhostHazard::Seize()
{
	bIsActive = false;
	if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
	{
		GameState->ReportPlayerDeath(NSLOCTEXT("LostAndFound", "GhostTouchedPlayer", "천 귀신에게 붙잡혔습니다."));
	}
	GetWorld()->GetSubsystem<UAirportPsychologySubsystem>()->TriggerEnding(EPsychologicalEndingType::SpiritualAssimilation);
}
