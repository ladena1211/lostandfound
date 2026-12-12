#include "AirportGhostDirectorSubsystem.h"
#include "AirportGameConfig.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "MainSystem/AirportPsychologySubsystem.h"
#include "MainSystem/LostAndFoundGhostHazard.h"
#include "TimerManager.h"

bool UAirportGhostDirectorSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAirportGhostDirectorSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	InWorld.GetTimerManager().SetTimer(FootprintTimer, this, &UAirportGhostDirectorSubsystem::RecordFootprint, .1f, true);
}

void UAirportGhostDirectorSubsystem::RecordFootprint()
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	if (!Pawn) return;
	const FVector Location = Pawn->GetActorLocation();
	const float Step = Footprints.IsEmpty() ? 0.f : FVector::Dist2D(Footprints.Last(), Location);
	if (Step > 400.f) Footprints.Reset();
	if (!Footprints.IsEmpty() && Step < 50.f) return;
	Footprints.Add(Location);
	if (Footprints.Num() > 80) Footprints.RemoveAt(0);
}

void UAirportGhostDirectorSubsystem::Deinitialize()
{
	ClearAllGhosts();
	Super::Deinitialize();
}

ALostAndFoundGhostHazard* UAirportGhostDirectorSubsystem::SpawnGhostNearPawn(APawn* TargetPawn, float DurationSeconds)
{
	UWorld* World = GetWorld();
	if (!World || !IsValid(TargetPawn))
	{
		return nullptr;
	}

	const UAirportGameConfig* Config = UAirportGameConfig::Get();
	const float ChaseDuration = DurationSeconds > 0.f
		? DurationSeconds
		: (Config ? Config->DefaultGhostChaseDuration : 30.f);

	const FVector SpawnLoc = ResolveSpawnLocation(*TargetPawn);
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ALostAndFoundGhostHazard* Ghost = World->SpawnActor<ALostAndFoundGhostHazard>(
		ALostAndFoundGhostHazard::StaticClass(), SpawnLoc, FRotator::ZeroRotator, SpawnParams);
	if (!Ghost)
	{
		return nullptr;
	}

	Ghost->ActivateForDuration(ChaseDuration, Config ? Config->GhostAppearDelay : 3.f);
	ActiveGhosts.RemoveAll([](const TWeakObjectPtr<ALostAndFoundGhostHazard>& Entry) { return !Entry.IsValid(); });
	ActiveGhosts.Add(Ghost);

	if (UAirportPsychologySubsystem* Psych = World->GetSubsystem<UAirportPsychologySubsystem>())
	{
		Psych->Announce(TEXT("방 안의 공기가 무거워진다."), 3.f, FColor(205, 197, 180));
	}
	return Ghost;
}

void UAirportGhostDirectorSubsystem::ClearAllGhosts()
{
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ALostAndFoundGhostHazard> It(World); It; ++It) It->DeactivateGhost();
	}
	ActiveGhosts.Reset();
}

int32 UAirportGhostDirectorSubsystem::GetActiveGhostCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<ALostAndFoundGhostHazard>& WeakGhost : ActiveGhosts)
	{
		if (WeakGhost.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

FVector UAirportGhostDirectorSubsystem::ResolveSpawnLocation(const APawn& TargetPawn) const
{
	const UWorld* World = GetWorld();
	const UAirportGameConfig* Config = UAirportGameConfig::Get();
	const float OpenDistance = Config ? Config->GhostSpawnDistance : 520.f;
	constexpr float NearestOpen = 300.f;
	constexpr float WallDistance = 420.f;
	const FVector Origin = TargetPawn.GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GhostDirectorSpawn), false, &TargetPawn);
	const auto Clear = [&](const FVector& To, float Radius)
	{
		FHitResult Hit;
		const bool bHit = World->SweepSingleByChannel(Hit, Origin, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Radius), Params);
		return bHit ? static_cast<float>(Hit.Distance) : static_cast<float>(FVector::Dist(Origin, To));
	};

	int32 Exit = INDEX_NONE;
	for (int32 Index = Footprints.Num() - 1, Unseen = 0; Index >= 0 && Unseen < 4; --Index)
	{
		const bool bSeen = Clear(Footprints[Index], 5.f) >= FVector::Dist(Origin, Footprints[Index]) - 1.f;
		Unseen = bSeen ? 0 : Unseen + 1;
		if (bSeen) Exit = Index;
	}
	FVector Away = TargetPawn.GetActorForwardVector();
	if (Exit != INDEX_NONE && FVector::Dist2D(Origin, Footprints[Exit]) > 60.f) Away = Origin - Footprints[Exit];
	Away = Away.GetSafeNormal2D();

	FVector Best = Origin + Away * WallDistance;
	float BestScore = -UE_BIG_NUMBER;
	for (const float Angle : { 0.f, 35.f, -35.f, 70.f, -70.f })
	{
		const FVector Direction = Away.RotateAngleAxis(Angle, FVector::UpVector);
		const float Open = Clear(Origin + Direction * OpenDistance, 35.f);
		const bool bOpen = Open >= NearestOpen;
		const FVector Spot = Origin + Direction * (bOpen ? Open : WallDistance);
		float RouteGap = 400.f;
		for (int32 Index = 0; Index < Exit; ++Index) RouteGap = FMath::Min(RouteGap, static_cast<float>(FVector::Dist2D(Spot, Footprints[Index])));
		const float Score = RouteGap + (bOpen ? 150.f : 0.f) - FMath::Abs(Angle) * .5f;
		if (Score > BestScore) { BestScore = Score; Best = Spot; }
	}
	return Best;
}
