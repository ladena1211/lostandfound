// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LostAndFoundGameplayTypes.h"
#include "AirportPsychologySubsystem.generated.h"

class APointLight;
class APowerBreakerActor;
class SWidget;
class STextBlock;
class UCameraComponent;
class UMaterialInterface;
class USoundBase;

/**
 * Owns Sanity (100->0), Radiation (0->100), Dawn countdown timer + Wristwatch (V),
 * Power Grid state, 4 Dark/Light-triggered psychological anomalies (+ F5~F8 test triggers),
 * and 3 distinct 1st-person psychological game-over cutscenes.
 */
UCLASS()
class ABANDONEDAIRPORT_API UAirportPsychologySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

	UFUNCTION(BlueprintPure, Category = "Psychology")
	float GetSanity() const { return Sanity; }

	UFUNCTION(BlueprintPure, Category = "Psychology")
	float GetRadiation() const { return Radiation; }

	UFUNCTION(BlueprintPure, Category = "Psychology")
	float GetRemainingTimeSeconds() const { return RemainingTimeSeconds; }

	UFUNCTION(BlueprintPure, Category = "Psychology")
	bool IsPowerGridOn() const { return bPowerGridOn; }

	UFUNCTION(BlueprintPure, Category = "Psychology")
	bool IsPlayerInsideBuilding() const { return bPlayerInsideBuilding; }

	UFUNCTION(BlueprintPure, Category = "Psychology")
	int32 GetTruckPurifierCharges() const { return TruckPurifierCharges; }

	UFUNCTION(BlueprintPure, Category = "Psychology")
	bool IsEndingActive() const { return ActiveEnding != EPsychologicalEndingType::None; }

	UFUNCTION(BlueprintPure, Category = "Psychology")
	EAirportAnomalyType GetActiveAnomaly() const { return ActiveAnomaly; }

	FString GetFormattedInGameClock() const;
	FString GetFormattedRemainingTime() const;

	bool IsGaslightingActive() const { return bForceGaslighting || Sanity < 45.f; }
	float GetGaslightingIntensity() const;
	bool IsWatchGlitching() const;
	FString GetWatchDisplayClock() const;
	FString GetWatchDisplaySubtext() const;
	void SetForceGaslighting(bool bEnable);
	bool IsForceGaslighting() const { return bForceGaslighting; }

	void SufferShock(float SanityLoss, float RadiationGain, const FString& Message);
	void Announce(const FString& Text, float Duration, FLinearColor Color) { ShowAnomalyBanner(Text, Duration, Color); }
	void FinishRun();
	float GetElapsedSeconds() const { return TotalRunDuration - RemainingTimeSeconds; }
	float GetSecondsToNextAnomaly() const;

	void AdjustSanity(float Delta);
	void SetSanityDirect(float NewValue);
	void AdjustRadiation(float Delta);
	void SetRadiationDirect(float NewValue);
	void AdjustRemainingTime(float DeltaSeconds);
	void ResetRunTimer();
	void RefillTruckPurifierCharges();
	void ClearActiveAnomaly();
	void NotifySkillCheckFeedback(bool bSuccess, bool bGreat, const FString& TaskName);

	void SetPlayerContext(bool bInHiding, bool bInAnyLightOn, bool bInNearCursedItem, bool bInOrderTaken);
	void SetPlayerInsideBuilding(bool bInside, const FVector& InteriorArrival = FVector::ZeroVector, const FRotator& InteriorFacing = FRotator::ZeroRotator);
	void SetPowerGridOn(bool bOn);

	void ToggleWristwatch();
	bool UsePsychMedicine();
	bool UseRadDeconKit();
	void ToggleHazmatSuit();
	bool IsWearingHazmatSuit() const { return bWearingHazmatSuit; }
	bool UseTruckPlayerPurifier();
	bool CalmActiveAnomalyWithPurifier();
	void GrantAnomalyGrace(float Seconds);

	void TriggerAnomaly(EAirportAnomalyType Type, bool bManualDebug = false);
	void ApplyDebugStress();
	void TriggerEnding(EPsychologicalEndingType EndingType);

private:
	void EnsureInteriorPowerFixtures(const FVector& AnchorLocation, const FRotator& AnchorFacing);
	void UpdatePowerLights(float DeltaSeconds);
	void TickStatusAndDebuffs(float DeltaSeconds);
	void TickActiveAnomaly(float DeltaSeconds);
	void TickEndingCutscene(float DeltaSeconds);
	void ApplyCameraPostProcessAndSway(UCameraComponent& Camera, float DeltaSeconds);
	void EnsureWatchWidget();
	void EnsureOverlayWidgets();
	void ShowAnomalyBanner(const FString& Text, float Duration = 4.5f, FLinearColor Color = FLinearColor(0.95f, 0.72f, 0.30f));
	void ShowEndingScreen();
	void ClearAllWidgets();

	float Sanity = 100.f;
	float Radiation = 0.f;
	float RemainingTimeSeconds = 600.f;
	float TotalRunDuration = 600.f;
	int32 TruckPurifierCharges = 2;

	bool bRunStarted = false;
	bool bPlayerInsideBuilding = false;
	bool bPowerGridOn = false;
	bool bPlayerHiding = false;
	bool bPlayerAnyLightOn = false;
	bool bPlayerNearCursedItem = false;
	bool bOrderTaken = false;
	bool bLastFatalWasSpiritual = false;
	bool bForceGaslighting = false;
	bool bWearingHazmatSuit = false;
	float AnomalyGraceTimer = 0.f;

	bool bWatchVisible = false;
	float WatchAutoHideTimer = 0.f;

	EAirportAnomalyType ActiveAnomaly = EAirportAnomalyType::None;
	float AnomalyElapsed = 0.f;
	float AnomalyDuration = 0.f;
	float NextRandomAnomalyTimer = 50.f;
	EAirportAnomalyType LastAnomaly = EAirportAnomalyType::None;
	bool bRunFinished = false;
	bool bAnomalyPenaltyApplied = false;
	FVector AnomalyTriggerLocation = FVector::ZeroVector;
	FVector AnomalyInitialForward = FVector::ForwardVector;

	EPsychologicalEndingType ActiveEnding = EPsychologicalEndingType::None;
	float EndingElapsed = 0.f;
	bool bEndingScreenShown = false;
	FRotator EndingStartRotation = FRotator::ZeroRotator;
	FVector EndingStartCamRel = FVector::ZeroVector;

	float FlickerIntensityAlpha = 1.f;
	float ScreenFlashAlpha = 0.f;
	FLinearColor ScreenFlashColor = FLinearColor::Red;
	float SwayPhase = 0.f;

	bool bPowerFixturesSpawned = false;
	TWeakObjectPtr<APowerBreakerActor> SpawnedBreaker;
	TArray<TWeakObjectPtr<APointLight>> PowerGridLights;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> CueScanSound;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> CuePurifySound;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> CueLatchSound;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> CachedRadCrtMaterial;

	TSharedPtr<SWidget> WatchWidget;
	TSharedPtr<SWidget> StatusOverlayWidget;
	TSharedPtr<SWidget> EndingOverlayWidget;
};
