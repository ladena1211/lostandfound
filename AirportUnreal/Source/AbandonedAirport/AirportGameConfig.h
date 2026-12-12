#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AirportGameConfig.generated.h"

class USkeletalMesh;
class UStaticMesh;

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Abandoned Airport Gameplay"))
class ABANDONEDAIRPORT_API UAirportGameConfig : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UAirportGameConfig* Get() { return GetDefault<UAirportGameConfig>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(EditAnywhere, Config, Category = "Movement")
	float WalkSpeedScale = 0.80f;

	UPROPERTY(EditAnywhere, Config, Category = "Movement")
	float RunSpeedScale = 650.f / 600.f;

	UPROPERTY(EditAnywhere, Config, Category = "Movement")
	float JumpZVelocity = 480.f;

	UPROPERTY(EditAnywhere, Config, Category = "Movement")
	float AirControl = 0.35f;

	UPROPERTY(EditAnywhere, Config, Category = "Lighting")
	float FlashlightBaseIntensity = 320.f;

	UPROPERTY(EditAnywhere, Config, Category = "Lighting")
	float HeadlampBaseIntensity = 28.f;

	UPROPERTY(EditAnywhere, Config, Category = "Lighting")
	float HeadlampAttenuationRadius = 420.f;

	UPROPERTY(EditAnywhere, Config, Category = "Lighting")
	float NightAmbientBaseIntensity = 0.14f;

	UPROPERTY(EditAnywhere, Config, Category = "Interaction")
	float DoorInteractionRange = 245.f;

	UPROPERTY(EditAnywhere, Config, Category = "Interaction|Locker")
	float LockerPeekProgress = 0.37f;

	UPROPERTY(EditAnywhere, Config, Category = "Interaction|Locker")
	float LockerPeekEyeDepth = 13.f;

	UPROPERTY(EditAnywhere, Config, Category = "Spawning")
	bool bRandomizeGear = true;

	UPROPERTY(EditAnywhere, Config, Category = "Spawning")
	bool bSpawnHazmatAtTruck = true;

	UPROPERTY(EditAnywhere, Config, Category = "Spawning")
	int32 SecondaryItemSpawnCount = 1;

	UPROPERTY(EditAnywhere, Config, Category = "Spawning")
	int32 DecoyTrapSpawnCount = 2;

	UPROPERTY(EditAnywhere, Config, Category = "Hazards")
	float DecoyTrapChokeChance = 0.25f;

	UPROPERTY(EditAnywhere, Config, Category = "Hazards|Ghost")
	float DefaultGhostChaseDuration = 30.f;

	UPROPERTY(EditAnywhere, Config, Category = "Hazards|Ghost")
	float GhostSpawnDistance = 520.f;

	UPROPERTY(EditAnywhere, Config, Category = "Hazards|Ghost")
	float GhostAppearDelay = 3.f;

	UPROPERTY(EditAnywhere, Config, Category = "Hazards|Ghost")
	float GhostSightRange = 1500.f;

	UPROPERTY(EditAnywhere, Config, Category = "Assets")
	TSoftObjectPtr<USkeletalMesh> HazmatFullBodyMesh = TSoftObjectPtr<USkeletalMesh>(
		FSoftObjectPath(TEXT("/Game/PlayerHazmat/Mesh/SK_Player_FullBody.SK_Player_FullBody")));

	UPROPERTY(EditAnywhere, Config, Category = "Assets")
	TSoftObjectPtr<USkeletalMesh> HazmatFirstPersonArmsMesh = TSoftObjectPtr<USkeletalMesh>(
		FSoftObjectPath(TEXT("/Game/PlayerHazmat/Mesh/SK_Player_FP_Arms.SK_Player_FP_Arms")));

	UPROPERTY(EditAnywhere, Config, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> SovietFlashlightMesh = TSoftObjectPtr<UStaticMesh>(
		FSoftObjectPath(TEXT("/Game/Airport/Current/Props/SovietGear/SM_Flashlight_Pickup.SM_Flashlight_Pickup")));
};
