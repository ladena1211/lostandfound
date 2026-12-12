// Copyright Epic Games, Inc. All Rights Reserved.

#include "AirportPsychologySubsystem.h"
#include "../AirportDoor.h"
#include "../AirportAtmosphere.h"
#include "../AirportRunFlow.h"
#include "TimerManager.h"
#include "Components/AudioComponent.h"
#include "../AirportMainMenu.h"
#include "AirportDebugSwitches.h"
#include "PowerBreakerActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PointLight.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Fonts/CompositeFont.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace AirportDebug
{
bool GInvincible = false;
bool GFreezeClock = false;
bool GBlockAutoAnomalies = false;
bool GRollAnomalyNow = false;

void ResetSwitches()
{
	GInvincible = GFreezeClock = GBlockAutoAnomalies = GRollAnomalyNow = false;
}
}

namespace
{
constexpr float MadnessThresholdMild = 70.f;
constexpr float MadnessThresholdMid = 45.f;
constexpr float MadnessThresholdSevere = 20.f;
constexpr float RadThresholdMild = 40.f;
constexpr float RadThresholdMid = 70.f;
constexpr float RadThresholdSevere = 90.f;

bool GLockSanity = false;
bool GLockRadiation = false;

struct FBroadcastDoorSide
{
	TWeakObjectPtr<AAirportDoor> Door;
	FVector Center = FVector::ZeroVector;
	FVector Normal = FVector::ForwardVector;
	bool bInitialPositiveSide = true;
};
TArray<FBroadcastDoorSide> GBroadcastDoorSides;

TSharedRef<const FCompositeFont> GetPsychMenuFont()
{
	static TSharedPtr<FCompositeFont> Font;
	if (!Font.IsValid())
	{
		const FString FontPath = FPaths::ProjectContentDir() / TEXT("AirportMenuUI/MenuSans.ttf");
		Font = MakeShared<FCompositeFont>(TEXT("PsychSans"), FontPath, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	}
	return Font.ToSharedRef();
}

constexpr float ScrawlDelay = 0.25f;
constexpr float ScrawlLife = 3.6f;
constexpr float ScrawlFade = 0.9f;
const FLinearColor HintColor = FColor(205, 197, 180);
constexpr int32 SubtitleKey = 400;
const TCHAR* const ScrawlLookedBack[] = { TEXT("봤구나?"), TEXT("왜 돌아봤어?"), TEXT("눈 마주쳤네") };
const TCHAR* const ScrawlMoved[] = { TEXT("거기 있었네?"), TEXT("움직였지?"), TEXT("불빛이 보여") };

TSharedPtr<SWidget> GScrawl;
TWeakObjectPtr<UWorld> GScrawlWorld;
float GScrawlStart = 0.f;

void RemoveScrawl()
{
	if (GScrawl && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(GScrawl.ToSharedRef());
	GScrawl.Reset();
}

float ScrawlAge()
{
	const UWorld* World = GScrawlWorld.Get();
	return World ? World->GetTimeSeconds() - GScrawlStart : ScrawlLife;
}

void ShowScrawl(UWorld* World, TArrayView<const TCHAR* const> Lines)
{
	if (!World || !GEngine->GameViewport || Lines.IsEmpty()) return;
	RemoveScrawl();

	static FString LastLine;
	static bool bLeft = false;
	FString Line = Lines[FMath::RandHelper(Lines.Num())];
	for (int32 Try = 0; Try < 8 && Line == LastLine; ++Try) Line = Lines[FMath::RandHelper(Lines.Num())];
	LastLine = Line;
	bLeft = !bLeft;

	TSharedRef<SHorizontalBox> Letters = SNew(SHorizontalBox);
	for (const TCHAR Letter : Line)
	{
		if (Letter == TEXT(' '))
		{
			Letters->AddSlot().AutoWidth()[SNew(SSpacer).Size(FVector2D(20.f, 1.f))];
			continue;
		}
		FSlateFontInfo LetterFont(GetPsychMenuFont(), FMath::RandRange(50, 68));
		LetterFont.OutlineSettings = FFontOutlineSettings(2, FLinearColor(0.035f, 0.f, 0.f, 0.9f));
		const FSlateRenderTransform Crooked(FQuat2D(FMath::DegreesToRadians(FMath::FRandRange(-9.f, 9.f))), FVector2f(0.f, FMath::FRandRange(-9.f, 9.f)));
		Letters->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(FText::FromString(FString::Chr(Letter))).Font(LetterFont)
			.ColorAndOpacity(FLinearColor(FMath::FRandRange(0.27f, 0.42f), 0.006f, 0.006f))
			.RenderTransform(TOptional<FSlateRenderTransform>(Crooked)).RenderTransformPivot(FVector2D(0.5f, 0.5f))
		];
	}

	const float Tilt = FMath::FRandRange(9.f, 17.f) * (FMath::RandBool() ? 1.f : -1.f);
	const float X = bLeft ? FMath::FRandRange(0.10f, 0.28f) : FMath::FRandRange(0.72f, 0.90f);
	const float Y = FMath::FRandRange(0.24f, 0.62f);
	GScrawlWorld = World;
	GScrawlStart = World->GetTimeSeconds();
	GScrawl = SNew(SBox).Padding(FMargin(70.f, 60.f)).Visibility(EVisibility::HitTestInvisible)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(Y)[SNew(SSpacer)]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(X)[SNew(SSpacer)]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBrush")).Padding(0.f)
				.RenderTransformPivot(FVector2D(0.5f, 0.5f))
				.RenderTransform_Lambda([Tilt]() -> TOptional<FSlateRenderTransform> {
					const float Age = ScrawlAge();
					const float Step = FMath::FloorToFloat(Age * 14.f);
					const float Shake = FMath::Lerp(5.f, 0.9f, FMath::Clamp((Age - ScrawlDelay) / 0.35f, 0.f, 1.f));
					return FSlateRenderTransform(
						FQuat2D(FMath::DegreesToRadians(Tilt + FMath::Sin(Step * 12.9898f) * Shake * 0.5f)),
						FVector2f(FMath::Sin(Step * 78.233f) * Shake, FMath::Cos(Step * 37.719f) * Shake));
				})
				.ColorAndOpacity_Lambda([]{
					const float Age = ScrawlAge();
					const float Alpha = Age < ScrawlDelay ? 0.f : FMath::Clamp((ScrawlLife - Age) / ScrawlFade, 0.f, 1.f);
					return FLinearColor(1.f, 1.f, 1.f, Alpha);
				})
				[Letters]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f - X)[SNew(SSpacer)]
		]
		+ SVerticalBox::Slot().FillHeight(1.f - Y)[SNew(SSpacer)]
	];
	GEngine->GameViewport->AddViewportWidgetContent(GScrawl.ToSharedRef(), 41);
}
}

void AirportDebug::PreviewFailureScrawl(UWorld* World)
{
	static bool bMoved = true;
	bMoved = !bMoved;
	ShowScrawl(World, bMoved ? MakeArrayView(ScrawlMoved) : MakeArrayView(ScrawlLookedBack));
}

bool UAirportPsychologySubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UAirportPsychologySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAirportPsychologySubsystem, STATGROUP_Tickables);
}

void UAirportPsychologySubsystem::Deinitialize()
{
	ClearAllWidgets();
	if (APowerBreakerActor* Breaker = SpawnedBreaker.Get())
	{
		Breaker->Destroy();
	}
	SpawnedBreaker.Reset();
	for (TWeakObjectPtr<APointLight>& Light : PowerGridLights)
	{
		if (APointLight* L = Light.Get())
		{
			L->Destroy();
		}
	}
	PowerGridLights.Reset();
	bPowerFixturesSpawned = false;
	CueScanSound = nullptr;
	CuePurifySound = nullptr;
	CueLatchSound = nullptr;
	CachedRadCrtMaterial = nullptr;
	GLockSanity = false;
	GLockRadiation = false;
	GBroadcastDoorSides.Reset();
	Super::Deinitialize();
}

FString UAirportPsychologySubsystem::GetFormattedInGameClock() const
{
	const float Progress = 1.f - FMath::Clamp(RemainingTimeSeconds / FMath::Max(1.f, TotalRunDuration), 0.f, 1.f);
	const int32 TotalInGameMinutes = FMath::FloorToInt(Progress * 180.f);
	const int32 Hour = 2 + (TotalInGameMinutes / 60);
	const int32 Minute = TotalInGameMinutes % 60;
	return FString::Printf(TEXT("%02d:%02d AM"), Hour, Minute);
}

FString UAirportPsychologySubsystem::GetFormattedRemainingTime() const
{
	const int32 Clamped = FMath::Max(0, FMath::CeilToInt(RemainingTimeSeconds));
	const int32 Mins = Clamped / 60;
	const int32 Secs = Clamped % 60;
	return FString::Printf(TEXT("%02d:%02d"), Mins, Secs);
}

float UAirportPsychologySubsystem::GetGaslightingIntensity() const
{
	if (bForceGaslighting)
	{
		return 1.f;
	}
	if (Sanity >= 45.f)
	{
		return 0.f;
	}
	return FMath::GetMappedRangeValueClamped(FVector2D(45.f, 10.f), FVector2D(0.25f, 1.f), Sanity);
}

bool UAirportPsychologySubsystem::IsWatchGlitching() const
{
	if (!IsGaslightingActive())
	{
		return false;
	}
	const float Time = GetWorld()->GetTimeSeconds();
	const float Period = bForceGaslighting ? 3.2f : 5.0f;
	const float Window = bForceGaslighting ? 1.5f : (0.85f + 0.55f * GetGaslightingIntensity());
	return FMath::Fmod(Time, Period) < Window;
}

FString UAirportPsychologySubsystem::GetWatchDisplayClock() const
{
	if (IsWatchGlitching())
	{
		const float Time = GetWorld()->GetTimeSeconds();
		const int32 Variant = FMath::FloorToInt(Time / 3.2f) % 3;
		switch (Variant)
		{
		case 0: return TEXT("03:33 AM");
		case 1: return TEXT("00:00 AM");
		default: return TEXT("??:?? AM");
		}
	}
	return GetFormattedInGameClock();
}

FString UAirportPsychologySubsystem::GetWatchDisplaySubtext() const
{
	if (IsWatchGlitching())
	{
		const float Time = GetWorld()->GetTimeSeconds();
		const int32 Variant = FMath::FloorToInt(Time / 3.2f) % 3;
		switch (Variant)
		{
		case 0: return TEXT("뒤를 돌아봐   |   전력: ??");
		case 1: return TEXT("시간이 멈췄다   |   나가지 마");
		default: return TEXT("이미 늦었다   |   전력: ERR");
		}
	}
	return FString::Printf(
		TEXT("동트기까지 %s   |   전력: %s"),
		*GetFormattedRemainingTime(),
		bPowerGridOn ? TEXT("ON") : TEXT("OFF"));
}

void UAirportPsychologySubsystem::SetForceGaslighting(bool bEnable)
{
	bForceGaslighting = bEnable;
	ShowAnomalyBanner(
		bEnable ? TEXT("[디버그] 도구 · UI 가스라이팅 강제 활성화 (매뉴얼/시계/검사기 왜곡)") : TEXT("[디버그] 가스라이팅 강제 해제"),
		3.2f,
		bEnable ? FLinearColor(0.95f, 0.42f, 0.36f) : FLinearColor(0.55f, 0.85f, 0.65f));
}

namespace AirportStalker
{
TWeakObjectPtr<UAudioComponent> GWhisper;
TWeakObjectPtr<UAudioComponent> GSteps;
float GSide = 1.f;
constexpr float CloseInTime = 6.f;
constexpr float WhisperFar = 430.f;
constexpr float WhisperNear = 210.f;
constexpr float StepsFar = 620.f;
constexpr float StepsNear = 330.f;

void Follow(const FVector& Eye, const FVector& ViewForward, const FVector& Forward, float Elapsed)
{
	const float Alpha = FMath::Clamp(Elapsed / CloseInTime, 0.f, 1.f);
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const float Sway = GSide * .55f * FMath::Cos(Alpha * UE_PI);
	const FVector Direction = (-Forward + Right * Sway).GetSafeNormal();
	if (UAudioComponent* Whisper = GWhisper.Get())
	{
		Whisper->SetWorldLocation(Eye + Direction * FMath::Lerp(WhisperFar, WhisperNear, Alpha));
		const float Facing = FVector::DotProduct(ViewForward, Direction);
		Whisper->SetLowPassFilterFrequency(FMath::GetMappedRangeValueClamped(FVector2D(-1.f, .2f), FVector2D(4200.f, 14000.f), Facing));
	}
	if (UAudioComponent* Steps = GSteps.Get())
		Steps->SetWorldLocation(Eye + Direction * FMath::Lerp(StepsFar, StepsNear, Alpha) - FVector(0.f, 0.f, 140.f));
}

void Start(const UObject* Context, const FVector& Eye, const FVector& Forward)
{
	GSide = FMath::RandBool() ? 1.f : -1.f;
	GWhisper = AirportAudio::PlayAt(Context, TEXT("Whisper"), Eye - Forward * WhisperFar, .8f);
	GSteps = AirportAudio::PlayAt(Context, TEXT("StepsBehind"), Eye - Forward * StepsFar, .7f);
	if (UAudioComponent* Whisper = GWhisper.Get()) Whisper->SetLowPassFilterEnabled(true);
	Follow(Eye, Forward, Forward, 0.f);
}

void Vanish()
{
	if (UAudioComponent* Whisper = GWhisper.Get()) Whisper->FadeOut(.12f, 0.f);
	if (UAudioComponent* Steps = GSteps.Get()) Steps->FadeOut(.12f, 0.f);
}

void Preview(UWorld* World)
{
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Controller) return;
	Vanish();
	FVector Eye;
	FRotator View;
	Controller->GetPlayerViewPoint(Eye, View);
	const FVector Forward = FRotator(0.f, View.Yaw, 0.f).Vector();
	Start(World, Eye, Forward);
	if (UAudioComponent* Steps = GSteps.Get()) Steps->Stop();
	const double Began = World->GetTimeSeconds();
	const TWeakObjectPtr<UAudioComponent> Mine = GWhisper;
	const TSharedRef<FTimerHandle> Handle = MakeShared<FTimerHandle>();
	World->GetTimerManager().SetTimer(*Handle, FTimerDelegate::CreateWeakLambda(World, [World, Forward, Began, Mine, Handle]
	{
		const APlayerController* Player = World->GetFirstPlayerController();
		const float Elapsed = static_cast<float>(World->GetTimeSeconds() - Began);
		if (!Player || Elapsed > CloseInTime + .5f || !Mine.IsValid() || Mine != GWhisper)
		{
			FTimerHandle Done = *Handle;
			World->GetTimerManager().ClearTimer(Done);
			return;
		}
		FVector At;
		FRotator Look;
		Player->GetPlayerViewPoint(At, Look);
		Follow(At, Look.Vector(), Forward, Elapsed);
	}), .02f, true);
}
}

void UAirportPsychologySubsystem::SufferShock(float SanityLoss, float RadiationGain, const FString& Message)
{
	if (bRunFinished || ActiveEnding != EPsychologicalEndingType::None) return;
	Sanity = FMath::Clamp(Sanity - SanityLoss, 1.f, 100.f);
	Radiation = FMath::Clamp(Radiation + RadiationGain, 0.f, 99.f);
	ScreenFlashColor = FLinearColor(0.85f, 0.12f, 0.10f);
	ScreenFlashAlpha = 0.5f;
	AirportAudio::Play(this, TEXT("Sting"), .85f);
	if (!Message.IsEmpty()) ShowAnomalyBanner(Message, 3.2f, HintColor);
}

void UAirportPsychologySubsystem::FinishRun()
{
	bRunFinished = true;
	ActiveAnomaly = EAirportAnomalyType::None;
	bWatchVisible = false;
	AirportNotice::Clear(this, SubtitleKey);
	RemoveScrawl();
}

float UAirportPsychologySubsystem::GetSecondsToNextAnomaly() const
{
	return bPlayerInsideBuilding && !AirportDebug::GBlockAutoAnomalies ? AnomalyGraceTimer + NextRandomAnomalyTimer : 1000.f;
}

void UAirportPsychologySubsystem::AdjustSanity(float Delta)
{
	Sanity = FMath::Clamp(Sanity + Delta, 1.f, 100.f);
	ShowAnomalyBanner(FString::Printf(TEXT("[디버그] 정신력 %.0f%%"), Sanity), 2.2f, FLinearColor(0.75f, 0.85f, 0.95f));
}

void UAirportPsychologySubsystem::SetSanityDirect(float NewValue)
{
	Sanity = FMath::Clamp(NewValue, 1.f, 100.f);
	GLockSanity = (Sanity < 99.f);
	ShowAnomalyBanner(
		GLockSanity
			? FString::Printf(TEXT("[디버그] 정신력 %.0f%% 고정 (100%% 회복 시 고정 해제)"), Sanity)
			: TEXT("[디버그] 정신력 100% 회복 (고정 해제)"),
		2.6f, FLinearColor(0.75f, 0.85f, 0.95f));
}

void UAirportPsychologySubsystem::AdjustRadiation(float Delta)
{
	Radiation = FMath::Clamp(Radiation + Delta, 0.f, 99.f);
	ShowAnomalyBanner(FString::Printf(TEXT("[디버그] 방사능 피폭 %.0f%%"), Radiation), 2.2f, FLinearColor(0.95f, 0.78f, 0.30f));
}

void UAirportPsychologySubsystem::SetRadiationDirect(float NewValue)
{
	Radiation = FMath::Clamp(NewValue, 0.f, 99.f);
	GLockRadiation = (Radiation > 1.f);
	ShowAnomalyBanner(
		GLockRadiation
			? FString::Printf(TEXT("[디버그] 방사능 피폭 %.0f%% 고정 (0%% 정화 시 고정 해제)"), Radiation)
			: TEXT("[디버그] 방사능 피폭 0% 정화 (고정 해제)"),
		2.6f, FLinearColor(0.95f, 0.78f, 0.30f));
}

void UAirportPsychologySubsystem::AdjustRemainingTime(float DeltaSeconds)
{
	RemainingTimeSeconds = FMath::Clamp(RemainingTimeSeconds + DeltaSeconds, 5.f, TotalRunDuration);
	ShowAnomalyBanner(FString::Printf(TEXT("[디버그] 현재 시각 %s (남은 시간 %s)"), *GetFormattedInGameClock(), *GetFormattedRemainingTime()), 2.4f, FLinearColor(0.72f, 0.88f, 0.75f));
}

void UAirportPsychologySubsystem::ResetRunTimer()
{
	RemainingTimeSeconds = TotalRunDuration;
	ShowAnomalyBanner(TEXT("[디버그] 작전 시각 02:00 AM (10:00) 으로 리셋"), 2.4f, FLinearColor(0.55f, 0.90f, 0.65f));
}

void UAirportPsychologySubsystem::RefillTruckPurifierCharges()
{
	TruckPurifierCharges = 2;
	ShowAnomalyBanner(TEXT("[디버그] 트럭 정화 장치 잔여 횟수 2회로 충전"), 2.4f, FLinearColor(0.45f, 0.90f, 0.72f));
}

void UAirportPsychologySubsystem::ClearActiveAnomaly()
{
	ActiveAnomaly = EAirportAnomalyType::None;
	AnomalyElapsed = 0.f;
	AnomalyDuration = 0.f;
	bAnomalyPenaltyApplied = false;
	ShowAnomalyBanner(TEXT("[디버그] 진행 중인 이상현상 즉시 해제"), 2.4f, FLinearColor(0.55f, 0.90f, 0.65f));
}

void UAirportPsychologySubsystem::NotifySkillCheckFeedback(bool bSuccess, bool bGreat, const FString& TaskName)
{
	if (bSuccess)
	{
		ScreenFlashColor = bGreat ? FLinearColor(0.28f, 0.95f, 0.62f) : FLinearColor(0.45f, 0.85f, 0.95f);
		ScreenFlashAlpha = bGreat ? 0.16f : 0.08f;
		if (CuePurifySound)
		{
			UGameplayStatics::PlaySound2D(GetWorld(), CuePurifySound, bGreat ? 0.55f : 0.35f, bGreat ? 1.35f : 1.05f);
		}
	}
	else
	{
		Sanity = FMath::Max(0.f, Sanity - 6.f);
		Radiation = FMath::Min(100.f, Radiation + 4.f);
		ScreenFlashColor = FLinearColor(0.95f, 0.22f, 0.14f);
		ScreenFlashAlpha = 0.42f;
		if (CueLatchSound)
		{
			UGameplayStatics::PlaySound2D(GetWorld(), CueLatchSound, 0.95f, 0.58f);
		}
		ShowAnomalyBanner(TEXT("쇳소리가 복도 끝까지 울린다."), 2.6f, HintColor);
	}
}

void UAirportPsychologySubsystem::SetPlayerContext(bool bInHiding, bool bInAnyLightOn, bool bInNearCursedItem, bool bInOrderTaken)
{
	bPlayerHiding = bInHiding;
	bPlayerAnyLightOn = bInAnyLightOn;
	bPlayerNearCursedItem = bInNearCursedItem;
	bOrderTaken = bInOrderTaken;
	if (bOrderTaken)
	{
		bRunStarted = true;
	}
}

void UAirportPsychologySubsystem::SetPlayerInsideBuilding(bool bInside, const FVector& InteriorArrival, const FRotator& InteriorFacing)
{
	bPlayerInsideBuilding = bInside;
	if (bInside)
	{
		bRunStarted = true;
		GrantAnomalyGrace(6.0f);
		if (!bPowerFixturesSpawned && !InteriorArrival.IsNearlyZero())
		{
			EnsureInteriorPowerFixtures(InteriorArrival, InteriorFacing);
		}
	}
	else if (ActiveAnomaly != EAirportAnomalyType::None)
	{
		ActiveAnomaly = EAirportAnomalyType::None;
		AnomalyElapsed = 0.f;
		ShowAnomalyBanner(TEXT("찬 공기에 머리가 조금 맑아진다."), 3.5f, HintColor);
	}
}

void UAirportPsychologySubsystem::SetPowerGridOn(bool bOn)
{
	if (bPowerGridOn != bOn)
	{
		if (SpawnedBreaker.IsValid()) AirportAudio::PlayAt(this, bOn ? TEXT("PowerOn") : TEXT("PowerOff"), SpawnedBreaker->GetActorLocation(), 1.2f);
		else AirportAudio::Play(this, bOn ? TEXT("PowerOn") : TEXT("PowerOff"), .6f);
	}
	bPowerGridOn = bOn;
	GrantAnomalyGrace(8.5f);
	for (TWeakObjectPtr<APointLight>& LightPtr : PowerGridLights)
	{
		if (APointLight* Light = LightPtr.Get())
		{
			if (UPointLightComponent* Comp = Light->PointLightComponent)
			{
				Comp->SetVisibility(bPowerGridOn);
			}
		}
	}
	if (!bPowerGridOn && (ActiveAnomaly == EAirportAnomalyType::LightFlicker || ActiveAnomaly == EAirportAnomalyType::LightBroadcast))
	{
		ActiveAnomaly = EAirportAnomalyType::None;
		AnomalyElapsed = 0.f;
		ShowAnomalyBanner(TEXT("깜빡이던 것들이 한꺼번에 조용해졌다."), 3.5f, HintColor);
	}
	else if (bPowerGridOn && (ActiveAnomaly == EAirportAnomalyType::DarkWhisper || ActiveAnomaly == EAirportAnomalyType::DarkDoorSlam))
	{
		ActiveAnomaly = EAirportAnomalyType::None;
		AnomalyElapsed = 0.f;
		ShowAnomalyBanner(TEXT("불이 들어오자 어둠 속의 기척이 사라졌다."), 3.5f, HintColor);
	}
	else
	{
		ShowAnomalyBanner(
			bPowerGridOn
				? TEXT("멀리서부터 형광등이 하나둘 켜진다.")
				: TEXT("낮게 울리던 소리가 끊기고 어둠이 내려앉는다."),
			4.0f,
			HintColor);
	}
}

void UAirportPsychologySubsystem::ToggleWristwatch()
{
	if (ActiveEnding != EPsychologicalEndingType::None) return;
	EnsureWatchWidget();
	bWatchVisible = !bWatchVisible;
	WatchAutoHideTimer = bWatchVisible ? 5.0f : 0.f;
}

bool UAirportPsychologySubsystem::UsePsychMedicine()
{
	if (ActiveEnding != EPsychologicalEndingType::None) return false;
	Sanity = FMath::Clamp(Sanity + 22.f, 0.f, 100.f);
	GrantAnomalyGrace(3.5f);
	ScreenFlashColor = FLinearColor(0.25f, 0.78f, 0.65f);
	ScreenFlashAlpha = 0.35f;
	ShowAnomalyBanner(TEXT("쓴맛이 퍼지고 손 떨림이 잦아든다."), 3.2f, HintColor);
	if (CuePurifySound)
	{
		UGameplayStatics::PlaySound2D(this, CuePurifySound, 0.45f);
	}
	return true;
}

bool UAirportPsychologySubsystem::UseRadDeconKit()
{
	if (ActiveEnding != EPsychologicalEndingType::None) return false;
	Radiation = FMath::Clamp(Radiation - 25.f, 0.f, 100.f);
	GrantAnomalyGrace(3.5f);
	ScreenFlashColor = FLinearColor(0.22f, 0.88f, 0.92f);
	ScreenFlashAlpha = 0.35f;
	ShowAnomalyBanner(TEXT("따끔거리던 피부가 조금 가라앉는다."), 3.2f, HintColor);
	if (CuePurifySound)
	{
		UGameplayStatics::PlaySound2D(this, CuePurifySound, 0.50f, 1.15f);
	}
	return true;
}

void UAirportPsychologySubsystem::ToggleHazmatSuit()
{
	if (ActiveEnding != EPsychologicalEndingType::None) return;
	if (bWearingHazmatSuit)
	{
		ShowAnomalyBanner(TEXT("방호복은 이미 입고 있다."), 2.4f, HintColor);
		return;
	}
	bWearingHazmatSuit = true;
	GrantAnomalyGrace(3.0f);
	ScreenFlashColor = FLinearColor(0.85f, 0.76f, 0.24f);
	ScreenFlashAlpha = 0.22f;
	ShowAnomalyBanner(
		TEXT("방호복을 여몄다. 내 숨소리가 크게 들린다."),
		3.6f,
		HintColor);
	if (CueLatchSound)
	{
		UGameplayStatics::PlaySound2D(this, CueLatchSound, 0.55f, 0.95f);
	}
}

void UAirportPsychologySubsystem::GrantAnomalyGrace(float Seconds)
{
	AnomalyGraceTimer = FMath::Max(AnomalyGraceTimer, Seconds);
}

bool UAirportPsychologySubsystem::UseTruckPlayerPurifier()
{
	if (ActiveEnding != EPsychologicalEndingType::None || TruckPurifierCharges <= 0) return false;
	TruckPurifierCharges = FMath::Max(TruckPurifierCharges - 1, 0);
	Radiation = FMath::Clamp(Radiation - 38.f, 0.f, 100.f);
	Sanity = FMath::Clamp(Sanity + 20.f, 0.f, 100.f);
	ScreenFlashColor = FLinearColor(0.20f, 0.75f, 1.0f);
	ScreenFlashAlpha = 0.45f;
	ShowAnomalyBanner(
		FString::Printf(TEXT("몸이 한결 가벼워졌다. 장치에 %d회분이 남았다."), TruckPurifierCharges),
		3.8f, HintColor);
	if (CuePurifySound)
	{
		UGameplayStatics::PlaySound2D(this, CuePurifySound, 0.55f);
	}
	return true;
}

bool UAirportPsychologySubsystem::CalmActiveAnomalyWithPurifier()
{
	if (ActiveAnomaly == EAirportAnomalyType::LightBroadcast)
	{
		ActiveAnomaly = EAirportAnomalyType::None;
		AnomalyElapsed = 0.f;
		ShowAnomalyBanner(TEXT("스피커가 조용해졌다."), 3.5f, HintColor);
		return true;
	}
	return false;
}

void UAirportPsychologySubsystem::TriggerAnomaly(EAirportAnomalyType Type, bool bManualDebug)
{
	if (ActiveEnding != EPsychologicalEndingType::None || Type == EAirportAnomalyType::None) return;
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn) return;

	if (!CueScanSound)
	{
		CueScanSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Airport/Current/SearchFurniture/Orders/FieldTools/S_FieldScan.S_FieldScan"));
	}
	if (!CuePurifySound)
	{
		CuePurifySound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Airport/Current/SearchFurniture/Orders/FieldTools/S_FieldPurify.S_FieldPurify"));
	}
	if (!CueLatchSound)
	{
		CueLatchSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Airport/Current/TerminalEntry/S_TerminalLatch.S_TerminalLatch"));
	}

	ActiveAnomaly = Type;
	LastAnomaly = Type;
	AnomalyElapsed = 0.f;
	bAnomalyPenaltyApplied = false;
	AnomalyTriggerLocation = Pawn->GetActorLocation();
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	AnomalyInitialForward = FRotator(0.f, View.Yaw, 0.f).Vector();

	const FString DebugTag = bManualDebug ? TEXT("[테스트 트리거] ") : TEXT("");
	switch (Type)
	{
	case EAirportAnomalyType::DarkWhisper:
		AnomalyDuration = 7.0f;
		AirportStalker::Start(this, Eye, AnomalyInitialForward);
		ShowAnomalyBanner(bManualDebug ? DebugTag + TEXT("등 뒤에서 속삭임과 발소리가 들린다...") : FString(TEXT("목덜미에 찬 기운이 스친다.")), 4.0f, HintColor);
		break;

	case EAirportAnomalyType::DarkDoorSlam:
	{
		AnomalyDuration = 7.0f;
		AAirportDoor* NearestDoor = nullptr;
		float BestDistSq = FMath::Square(1400.f);
		for (TActorIterator<AAirportDoor> It(World); It; ++It)
		{
			if (It->bTransitionsBetweenSpaces) continue;
			const float DistSq = FVector::DistSquared(Pawn->GetActorLocation(), It->GetActorLocation());
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				NearestDoor = *It;
			}
		}
		if (NearestDoor)
		{
			NearestDoor->Toggle(Eye, View.Vector());
		}
		AirportAudio::PlayAt(this, TEXT("DoorSlam"), NearestDoor && NearestDoor->Leaves.Num() ? NearestDoor->Leaves[0].Motion(0.f).TransformPosition(NearestDoor->Leaves[0].BoxCenter) : Eye - AnomalyInitialForward * 500.f, 1.2f);
		if (bManualDebug) ShowAnomalyBanner(DebugTag + TEXT("어둠 속에서 문이 저절로 움직였다..."), 5.5f, FLinearColor(0.95f, 0.60f, 0.25f));
		break;
	}

	case EAirportAnomalyType::LightFlicker:
		AnomalyDuration = 7.5f;
		if (bManualDebug) ShowAnomalyBanner(DebugTag + TEXT("형광등이 비정상적으로 점멸한다..."), 5.5f, FLinearColor(1.0f, 0.90f, 0.30f));
		break;

	case EAirportAnomalyType::LightBroadcast:
		AnomalyDuration = 22.f;
		GBroadcastDoorSides.Reset();
		if (UWorld* W = GetWorld())
		{
			for (TActorIterator<AAirportDoor> It(W); It; ++It)
			{
				AAirportDoor* D = *It;
				if (!D || D->Leaves.IsEmpty() || D->ActorHasTag(TEXT("SearchDrawer")) || D->ActorHasTag(TEXT("SearchCabinet")))
				{
					continue;
				}
				const FAirportDoorLeaf& Leaf = D->Leaves[0];
				const FVector DoorCenter = Leaf.Motion(0.f).TransformPosition(Leaf.BoxCenter);
				const FVector Radius = DoorCenter - (Leaf.Pivot + Leaf.ClosedOffset);
				FVector DoorNormal = FVector::CrossProduct(FVector::UpVector, Radius).GetSafeNormal2D();
				if (DoorNormal.IsNearlyZero())
				{
					DoorNormal = D->GetActorForwardVector().GetSafeNormal2D();
				}
				const bool bPosSide = FVector::DotProduct(AnomalyTriggerLocation - DoorCenter, DoorNormal) >= 0.f;
				GBroadcastDoorSides.Add({ D, DoorCenter, DoorNormal, bPosSide });
			}
		}
		if (bManualDebug) ShowAnomalyBanner(DebugTag + TEXT("끊어진 공항 안내방송이 울려 퍼진다..."), 6.0f, FLinearColor(0.88f, 0.55f, 1.0f));
		break;

	default:
		break;
	}
}

void UAirportPsychologySubsystem::ApplyDebugStress()
{
	if (ActiveEnding != EPsychologicalEndingType::None) return;
	Sanity = FMath::Clamp(Sanity - 35.f, 0.f, 100.f);
	Radiation = FMath::Clamp(Radiation + 35.f, 0.f, 100.f);
	bLastFatalWasSpiritual = !bLastFatalWasSpiritual;
	ScreenFlashColor = FLinearColor(0.85f, 0.20f, 0.20f);
	ScreenFlashAlpha = 0.45f;
	ShowAnomalyBanner(
		FString::Printf(TEXT("[테스트] 정신력 %.0f%% / 방사능 %.0f%%"), Sanity, Radiation),
		3.0f, FLinearColor(0.95f, 0.40f, 0.30f));
}

void UAirportPsychologySubsystem::TriggerEnding(EPsychologicalEndingType EndingType)
{
	if (bRunFinished || ActiveEnding != EPsychologicalEndingType::None || EndingType == EPsychologicalEndingType::None) return;
	ActiveEnding = EndingType;
	AirportAudio::Play(this, EndingType == EPsychologicalEndingType::SpiritualAssimilation ? TEXT("Sting") : TEXT("ResultBad"), .9f);
	EndingElapsed = 0.f;
	bEndingScreenShown = false;
	ActiveAnomaly = EAirportAnomalyType::None;
	bWatchVisible = false;

	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			PC->SetIgnoreMoveInput(true);
			PC->SetIgnoreLookInput(true);
			EndingStartRotation = PC->GetControlRotation();
			if (ACharacter* Char = Cast<ACharacter>(PC->GetPawn()))
			{
				if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
				{
					Move->StopMovementImmediately();
				}
				if (UCameraComponent* Cam = Char->FindComponentByClass<UCameraComponent>())
				{
					EndingStartCamRel = Cam->GetRelativeLocation();
				}
			}
		}
	}
	EnsureOverlayWidgets();
}

void UAirportPsychologySubsystem::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World || World->GetAuthGameMode<AAirportMenuMode>())
	{
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC || !PC->IsLocalController() || !PC->GetPawn())
	{
		return;
	}

	EnsureOverlayWidgets();

	if (GScrawl && (ActiveEnding != EPsychologicalEndingType::None || ScrawlAge() >= ScrawlLife)) RemoveScrawl();
	if (ScreenFlashAlpha > 0.f)
	{
		ScreenFlashAlpha = FMath::Max(0.f, ScreenFlashAlpha - DeltaSeconds * 1.4f);
	}
	if (bWatchVisible && WatchAutoHideTimer > 0.f)
	{
		WatchAutoHideTimer -= DeltaSeconds;
		if (WatchAutoHideTimer <= 0.f)
		{
			bWatchVisible = false;
		}
	}

	if (ActiveEnding != EPsychologicalEndingType::None)
	{
		TickEndingCutscene(DeltaSeconds);
		return;
	}

	TickStatusAndDebuffs(DeltaSeconds);
	TickActiveAnomaly(DeltaSeconds);
	UpdatePowerLights(DeltaSeconds);

	if (ACharacter* Char = Cast<ACharacter>(PC->GetPawn()))
	{
		if (UCameraComponent* Cam = Char->FindComponentByClass<UCameraComponent>())
		{
			ApplyCameraPostProcessAndSway(*Cam, DeltaSeconds);
		}
	}
}

void UAirportPsychologySubsystem::EnsureInteriorPowerFixtures(const FVector& AnchorLocation, const FRotator& AnchorFacing)
{
	UWorld* World = GetWorld();
	if (!World || bPowerFixturesSpawned) return;
	bPowerFixturesSpawned = true;

	const FVector Forward = FRotator(0.f, AnchorFacing.Yaw, 0.f).Vector();
	const FVector Right = FRotationMatrix(FRotator(0.f, AnchorFacing.Yaw, 0.f)).GetScaledAxis(EAxis::Y);

	for (TActorIterator<APowerBreakerActor> It(World); It; ++It)
	{
		SpawnedBreaker = *It;
		break;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (!SpawnedBreaker.IsValid())
	{
		AActor* TargetWall = nullptr;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetName() == TEXT("StaticMeshActor_6665"))
			{
				TargetWall = *It;
				break;
			}
#if WITH_EDITOR
			const FString Label = It->GetActorLabel();
			if (Label.Contains(TEXT("전기실")) && Label.Contains(TEXT("후벽")))
			{
				TargetWall = *It;
				break;
			}
#endif
		}

		FVector BreakerLoc = FVector(1590.5f, 1525.f, 120.f);
		FRotator BreakerRot = FRotator(0.f, -90.f, 0.f);
		if (TargetWall)
		{
			const FBox WallBox = TargetWall->GetComponentsBoundingBox(true);
			const FVector Center = WallBox.GetCenter();
			const float MountZ = FMath::Clamp(WallBox.Min.Z + 115.f, WallBox.Min.Z + 40.f, WallBox.Max.Z - 40.f);
			BreakerLoc = FVector(Center.X, WallBox.Min.Y - 10.f, MountZ);
			BreakerRot = FRotator(0.f, -90.f, 0.f);
		}

		if (APowerBreakerActor* Breaker = World->SpawnActor<APowerBreakerActor>(BreakerLoc, BreakerRot, SpawnParams))
		{
			SpawnedBreaker = Breaker;
		}
	}

	const FVector ZoneCenters[] = {
		FVector( 1110.f,  -193.f, 120.f), // 01 분실물 보관소
		FVector( 2098.f,    64.f, 120.f), // 02 정비·설비 복도
		FVector(  -47.f,   198.f, 120.f), // 05 직원 연결 복도
		FVector(-1877.f,   781.f, 160.f), // 06 수하물 분류장
		FVector(  -73.f,  1115.f, 120.f), // 07 직원 전용 복도
		FVector(-1936.f,   -31.f, 160.f), // 08 수하물 수취장
		FVector( -612.f, -1366.f, 180.f), // 09 출국장 중앙 홀
		FVector(  953.f,  -739.f, 120.f), // 10 보안검색대
		FVector( 2101.f, -1238.f, 120.f), // 11 G01 탑승 대합실
		FVector(-2276.f, -1009.f, 120.f), // 12 터미널 진입부
		FVector( 1549.f,   996.f, 120.f), // 13 전기실
		FVector( 1590.f,  1470.f, 160.f), // 13 전기실 후면 점검 공간
		FVector( 2399.f,  1071.f, 120.f), // 14 비상 서비스 출구
		FVector( 1782.f,  -342.f, 120.f), // 15 사무실·관찰실
	};
	FCollisionQueryParams CeilParams(SCENE_QUERY_STAT(CeilingLightPlace), false);
	for (const FVector& ZoneBase : ZoneCenters)
	{
		FVector LightPos = ZoneBase + FVector(0.f, 0.f, 190.f);
		FHitResult CeilHit;
		if (World->LineTraceSingleByChannel(CeilHit, ZoneBase, ZoneBase + FVector(0.f, 0.f, 520.f), ECC_Visibility, CeilParams))
		{
			LightPos = CeilHit.ImpactPoint - FVector(0.f, 0.f, 28.f);
		}
		if (APointLight* Light = World->SpawnActor<APointLight>(LightPos, FRotator::ZeroRotator, SpawnParams))
		{
			if (UPointLightComponent* Comp = Light->PointLightComponent)
			{
				Comp->SetMobility(EComponentMobility::Movable);
				Comp->SetIntensityUnits(ELightUnits::Candelas);
				Comp->SetIntensity(95.f);
				Comp->SetLightColor(FLinearColor(0.84f, 0.94f, 0.96f));
				Comp->SetAttenuationRadius(1250.f);
				Comp->SetCastShadows(false);
				Comp->SetVisibility(bPowerGridOn);
			}
			PowerGridLights.Add(Light);
		}
	}
}

void UAirportPsychologySubsystem::UpdatePowerLights(float DeltaSeconds)
{
	if (ActiveAnomaly == EAirportAnomalyType::LightFlicker)
	{
		const float Time = GetWorld()->GetTimeSeconds();
		const float Wave = FMath::Sin(Time * 42.f) * FMath::Sin(Time * 17.f);
		FlickerIntensityAlpha = Wave > 0.1f ? 1.55f : 0.12f;
	}
	else
	{
		FlickerIntensityAlpha = 1.f;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	for (int32 Idx = 0; Idx < PowerGridLights.Num(); ++Idx)
	{
		if (APointLight* Light = PowerGridLights[Idx].Get())
		{
			if (UPointLightComponent* Comp = Light->PointLightComponent)
			{
				if (bPowerGridOn)
				{
					if (ActiveAnomaly == EAirportAnomalyType::LightFlicker)
					{
						const float Phase = Now * (32.f + (Idx % 4) * 5.f) + Idx * 1.7f;
						const float ZoneAlpha = (FMath::Sin(Phase) * FMath::Sin(Phase * 0.37f)) > 0.05f ? 1.45f : 0.05f;
						Comp->SetIntensity(95.f * ZoneAlpha);
					}
					else
					{
						Comp->SetIntensity(95.f);
					}
				}
			}
		}
	}
}

void UAirportPsychologySubsystem::TickStatusAndDebuffs(float DeltaSeconds)
{
	if (AirportDebug::GInvincible)
	{
		Sanity = 100.f;
		Radiation = 0.f;
	}

	if (!bRunStarted || bRunFinished) return;

	if (!AirportDebug::GFreezeClock && !AirportDebug::GInvincible)
	{
		RemainingTimeSeconds = FMath::Max(0.f, RemainingTimeSeconds - DeltaSeconds);
	}
	if (RemainingTimeSeconds <= 0.f)
	{
		TriggerEnding(EPsychologicalEndingType::TimeExpired);
		return;
	}

	if (bPlayerInsideBuilding)
	{
		if (!GLockRadiation)
		{
			float RadRate = bPlayerNearCursedItem ? 1.45f : 0.35f;
			if (bWearingHazmatSuit)
			{
				RadRate *= 0.35f;
			}
			Radiation = FMath::Clamp(Radiation + RadRate * DeltaSeconds, 0.f, 100.f);
		}

		if (!GLockSanity)
		{
			float SanityDrain = 0.f;
			if (!bPowerGridOn && !bPlayerAnyLightOn)
			{
				SanityDrain += 0.45f;
			}
			if (bPlayerNearCursedItem)
			{
				SanityDrain += 0.65f;
				bLastFatalWasSpiritual = true;
			}
			if (SanityDrain > 0.f)
			{
				Sanity = FMath::Clamp(Sanity - SanityDrain * DeltaSeconds, 0.f, 100.f);
			}
		}
	}
	else
	{
		if (!GLockSanity && Sanity < 100.f)
		{
			Sanity = FMath::Clamp(Sanity + 2.8f * DeltaSeconds, 0.f, 100.f);
		}
	}

	if (Radiation >= 100.f)
	{
		TriggerEnding(EPsychologicalEndingType::RadiationBlindness);
		return;
	}
	if (Sanity <= 0.f)
	{
		TriggerEnding(bLastFatalWasSpiritual ? EPsychologicalEndingType::SpiritualAssimilation : EPsychologicalEndingType::MadnessBleeding);
		return;
	}

	if (AirportDebug::GRollAnomalyNow)
	{
		AirportDebug::GRollAnomalyNow = false;
		AnomalyGraceTimer = 0.f;
		NextRandomAnomalyTimer = 0.f;
	}
	if (AnomalyGraceTimer > 0.f)
	{
		AnomalyGraceTimer = FMath::Max(0.f, AnomalyGraceTimer - DeltaSeconds);
	}
	else if (bPlayerInsideBuilding && !AirportDebug::GBlockAutoAnomalies && ActiveAnomaly == EAirportAnomalyType::None)
	{
		NextRandomAnomalyTimer -= DeltaSeconds;
		if (NextRandomAnomalyTimer <= 0.f)
		{
			const float Pressure = FMath::Clamp(.6f * (1.f - Sanity / 100.f) + .6f * GetElapsedSeconds() / TotalRunDuration, 0.f, 1.f);
			NextRandomAnomalyTimer = FMath::Lerp(FMath::FRandRange(62.f, 92.f), FMath::FRandRange(38.f, 60.f), Pressure);
			const EAirportAnomalyType First = bPowerGridOn ? EAirportAnomalyType::LightFlicker : EAirportAnomalyType::DarkWhisper;
			const EAirportAnomalyType Second = bPowerGridOn ? EAirportAnomalyType::LightBroadcast : EAirportAnomalyType::DarkDoorSlam;
			const float FirstChance = LastAnomaly == First ? .22f : LastAnomaly == Second ? .78f : .5f;
			TriggerAnomaly(FMath::FRand() < FirstChance ? First : Second, false);
		}
	}
}

void UAirportPsychologySubsystem::TickActiveAnomaly(float DeltaSeconds)
{
	if (ActiveAnomaly == EAirportAnomalyType::None) return;

	AnomalyElapsed += DeltaSeconds;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!PC || !Pawn) return;

	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);

	switch (ActiveAnomaly)
	{
	case EAirportAnomalyType::DarkWhisper:
		AirportStalker::Follow(Eye, View.Vector(), AnomalyInitialForward, AnomalyElapsed);
		if (!bAnomalyPenaltyApplied && !bPlayerHiding && AnomalyElapsed > 1.6f)
		{
			const FVector FlatFwd = FRotator(0.f, View.Yaw, 0.f).Vector();
			const float Dot = FVector::DotProduct(FlatFwd, AnomalyInitialForward);
			if (Dot < -0.55f)
			{
				bAnomalyPenaltyApplied = true;
				bLastFatalWasSpiritual = true;
				Sanity = FMath::Clamp(Sanity - 28.f, 0.f, 100.f);
				ScreenFlashColor = FLinearColor(0.85f, 0.12f, 0.12f);
				ScreenFlashAlpha = 0.72f;
				AirportNotice::Clear(this, SubtitleKey);
				AirportStalker::Vanish();
				AirportAudio::Play(this, TEXT("Sting"), .9f);
				ShowScrawl(GetWorld(), ScrawlLookedBack);
			}
			else if (Dot > 0.25f && Pawn->GetVelocity().Size2D() > 50.f)
			{
				AnomalyInitialForward = FMath::VInterpTo(AnomalyInitialForward, FlatFwd, DeltaSeconds, 0.85f).GetSafeNormal2D();
			}
		}
		break;

	case EAirportAnomalyType::DarkDoorSlam:
		if (!bAnomalyPenaltyApplied && !bPlayerHiding && AnomalyElapsed > 1.8f)
		{
			const float Speed = Pawn->GetVelocity().Size2D();
			if (bPlayerAnyLightOn && Speed > 60.f)
			{
				bAnomalyPenaltyApplied = true;
				bLastFatalWasSpiritual = false;
				Sanity = FMath::Clamp(Sanity - 22.f, 0.f, 100.f);
				ScreenFlashColor = FLinearColor(0.85f, 0.22f, 0.10f);
				ScreenFlashAlpha = 0.60f;
				AirportNotice::Clear(this, SubtitleKey);
				AirportAudio::Play(this, TEXT("Sting"), .9f);
				ShowScrawl(GetWorld(), ScrawlMoved);
			}
		}
		break;

	case EAirportAnomalyType::LightFlicker:
		if (AnomalyElapsed > 1.2f && !bPlayerHiding)
		{
			const float NormalizedPitch = FRotator::NormalizeAxis(View.Pitch);
			if (NormalizedPitch > -22.f)
			{
				bLastFatalWasSpiritual = false;
				Sanity = FMath::Clamp(Sanity - 8.5f * DeltaSeconds, 0.f, 100.f);
				ScreenFlashColor = FLinearColor(0.98f, 0.96f, 0.78f);
				ScreenFlashAlpha = FMath::Max(ScreenFlashAlpha, 0.22f * FlickerIntensityAlpha);
			}
		}
		break;

	case EAirportAnomalyType::LightBroadcast:
	{
		const FVector CurLoc = Pawn->GetActorLocation();
		bool bCrossedDoorway = false;
		for (const FBroadcastDoorSide& Entry : GBroadcastDoorSides)
		{
			if (!Entry.Door.IsValid()) continue;
			if (FVector::DistSquared2D(CurLoc, Entry.Center) < FMath::Square(155.f))
			{
				const bool bNowPos = FVector::DotProduct(CurLoc - Entry.Center, Entry.Normal) >= 0.f;
				if (bNowPos != Entry.bInitialPositiveSide)
				{
					bCrossedDoorway = true;
					break;
				}
			}
		}
		const float DistMoved = FVector::Dist2D(CurLoc, AnomalyTriggerLocation);
		if (bCrossedDoorway || DistMoved > 1350.f)
		{
			ActiveAnomaly = EAirportAnomalyType::None;
			GBroadcastDoorSides.Reset();
			ShowAnomalyBanner(TEXT("방송 소리가 등 뒤로 멀어진다."), 2.8f, HintColor);
			return;
		}
		if (AnomalyElapsed > 1.0f)
		{
			bLastFatalWasSpiritual = true;
			Sanity = FMath::Clamp(Sanity - 6.8f * DeltaSeconds, 0.f, 100.f);
		}
		break;
	}

	default:
		break;
	}

	if (AnomalyElapsed >= AnomalyDuration)
	{
		if (!bAnomalyPenaltyApplied)
		{
			ShowAnomalyBanner(TEXT("다시 조용해졌다."), 2.6f, HintColor);
		}
		ActiveAnomaly = EAirportAnomalyType::None;
		AnomalyElapsed = 0.f;
	}
}

void UAirportPsychologySubsystem::ApplyCameraPostProcessAndSway(UCameraComponent& Camera, float DeltaSeconds)
{
	FPostProcessSettings& PP = Camera.PostProcessSettings;

	const float SanityLoss = 1.f - FMath::Clamp(Sanity / 100.f, 0.f, 1.f);
	const float RadRatio = FMath::Clamp(Radiation / 100.f, 0.f, 1.f);

	const float Vignette = FMath::Clamp(0.4f + SanityLoss * 0.78f + RadRatio * 0.16f, 0.4f, 1.25f);
	PP.bOverride_VignetteIntensity = Sanity < MadnessThresholdMild || Radiation > RadThresholdMid;
	PP.VignetteIntensity = Vignette;

	const float Chromatic = Sanity < MadnessThresholdMid
		? FMath::GetMappedRangeValueClamped(FVector2D(MadnessThresholdMid, 0.f), FVector2D(0.35f, 2.2f), Sanity)
		: (Radiation > RadThresholdMid ? FMath::GetMappedRangeValueClamped(FVector2D(70.f, 99.f), FVector2D(0.08f, 0.42f), Radiation) : 0.f);
	PP.bOverride_SceneFringeIntensity = Chromatic > 0.05f;
	PP.SceneFringeIntensity = Chromatic;

	float Grain = 0.f;
	if (Radiation >= 70.f)
	{
		Grain = Radiation < 90.f
			? FMath::GetMappedRangeValueClamped(FVector2D(70.f, 90.f), FVector2D(0.10f, 0.34f), Radiation)
			: FMath::GetMappedRangeValueClamped(FVector2D(90.f, 99.f), FVector2D(0.34f, 0.48f), Radiation);
	}
	PP.bOverride_FilmGrainIntensity = Grain > 0.01f;
	PP.FilmGrainIntensity = Grain;

	const float Sat = FMath::Clamp(1.f - FMath::Max(SanityLoss * 0.40f, RadRatio * 0.22f), 0.55f, 1.f);
	PP.bOverride_ColorSaturation = Sat < 0.96f;
	PP.ColorSaturation = FVector4(Sat, Sat, Sat, 1.f);

	if (Sanity < 65.f)
	{
		const float DarkBias = FMath::GetMappedRangeValueClamped(FVector2D(65.f, 10.f), FVector2D(0.f, -0.85f), Sanity);
		PP.bOverride_AutoExposureBias = true;
		PP.AutoExposureBias = DarkBias;
	}
	else
	{
		PP.bOverride_AutoExposureBias = false;
	}

	if (CachedRadCrtMaterial)
	{
		for (FWeightedBlendable& B : PP.WeightedBlendables.Array)
		{
			if (B.Object == CachedRadCrtMaterial)
			{
				B.Weight = 0.f;
				break;
			}
		}
	}

	if (Sanity < MadnessThresholdMid && !bPlayerHiding)
	{
		const float Severity = FMath::GetMappedRangeValueClamped(FVector2D(MadnessThresholdMid, 0.f), FVector2D(0.25f, 1.f), Sanity);
		SwayPhase += DeltaSeconds * (2.4f + 2.2f * Severity);
		const float RollDeg = FMath::Sin(SwayPhase) * 3.8f * Severity;
		Camera.SetRelativeRotation(FRotator(0.f, 0.f, RollDeg));
	}
	else
	{
		Camera.SetRelativeRotation(FRotator::ZeroRotator);
	}
}

void UAirportPsychologySubsystem::TickEndingCutscene(float DeltaSeconds)
{
	if (bEndingScreenShown)
	{
		return;
	}
	EndingElapsed += DeltaSeconds;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ACharacter* Char = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	UCameraComponent* Cam = Char ? Char->FindComponentByClass<UCameraComponent>() : nullptr;

	if (Cam && PC)
	{
		FPostProcessSettings& PP = Cam->PostProcessSettings;
		const float T = EndingElapsed;

		if (ActiveEnding == EPsychologicalEndingType::MadnessBleeding)
		{
			const float Shake = T < 2.6f ? 3.5f + T * 2.5f : FMath::Max(0.f, 10.f - (T - 2.6f) * 8.f);
			const float Roll = T < 2.6f
				? FMath::Sin(T * 26.f) * Shake
				: FMath::Lerp(0.f, 76.f, FMath::Clamp((T - 2.6f) / 0.55f, 0.f, 1.f));
			const float Pitch = T < 2.6f
				? EndingStartRotation.Pitch + FMath::Cos(T * 31.f) * Shake * 0.7f
				: FMath::Lerp(EndingStartRotation.Pitch, -32.f, FMath::Clamp((T - 2.6f) / 0.55f, 0.f, 1.f));
			PC->SetControlRotation(FRotator(Pitch, EndingStartRotation.Yaw, 0.f));
			Cam->SetRelativeRotation(FRotator(0.f, 0.f, Roll));
			if (T >= 2.6f)
			{
				const float DropAlpha = FMath::Clamp((T - 2.6f) / 0.45f, 0.f, 1.f);
				Cam->SetRelativeLocation(EndingStartCamRel - FVector(0.f, 0.f, 72.f * DropAlpha * DropAlpha));
			}
			PP.bOverride_VignetteIntensity = true;
			PP.VignetteIntensity = FMath::Lerp(0.8f, 2.2f, FMath::Clamp(T / 3.0f, 0.f, 1.f));
			PP.bOverride_SceneFringeIntensity = true;
			PP.SceneFringeIntensity = 5.5f;
		}
		else if (ActiveEnding == EPsychologicalEndingType::RadiationBlindness)
		{
			if (UMaterialInterface* CrtMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Airport/Current/Materials/PP_RadiationCRT.PP_RadiationCRT")))
			{
				bool bAlreadyAdded = false;
				for (FWeightedBlendable& B : PP.WeightedBlendables.Array)
				{
					if (B.Object == CrtMat)
					{
						B.Weight = 0.55f;
						bAlreadyAdded = true;
						break;
					}
				}
				if (!bAlreadyAdded)
				{
					PP.WeightedBlendables.Array.Add(FWeightedBlendable(0.55f, CrtMat));
				}
			}
			PP.bOverride_ColorSaturation = true;
			PP.ColorSaturation = FVector4(0.f, 0.f, 0.f, 1.f);
			PP.bOverride_ColorContrast = true;
			PP.ColorContrast = FVector4(2.4f, 2.4f, 2.4f, 1.f);
			PP.bOverride_FilmGrainIntensity = true;
			PP.FilmGrainIntensity = 1.0f;
			PP.bOverride_AutoExposureBias = true;
			PP.AutoExposureBias = FMath::Lerp(1.5f, 7.5f, FMath::Clamp(T / 3.2f, 0.f, 1.f));

			const float Shudder = 1.4f + FMath::Clamp(T / 2.4f, 0.f, 1.f) * 3.2f;
			const float JitterPitch = (FMath::Sin(T * 57.f) + 0.5f * FMath::Cos(T * 89.f)) * Shudder * 0.75f;
			const float JitterYaw = (FMath::Cos(T * 63.f) + 0.5f * FMath::Sin(T * 97.f)) * Shudder * 0.75f;
			const float JitterRoll = (FMath::Sin(T * 48.f) + 0.6f * FMath::Cos(T * 73.f)) * Shudder * 1.15f;
			PC->SetControlRotation(FRotator(EndingStartRotation.Pitch + JitterPitch, EndingStartRotation.Yaw + JitterYaw, 0.f));
			Cam->SetRelativeRotation(FRotator(0.f, 0.f, JitterRoll));
			Cam->SetRelativeLocation(EndingStartCamRel + FVector(
				0.f,
				FMath::Sin(T * 71.f) * Shudder * 0.45f,
				FMath::Cos(T * 83.f) * Shudder * 0.45f));
		}
		else if (ActiveEnding == EPsychologicalEndingType::SpiritualAssimilation)
		{
			if (UMaterialInterface* OutlineMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Airport/Current/Materials/PP_SpiritualOutline.PP_SpiritualOutline")))
			{
				bool bAlreadyAdded = false;
				for (FWeightedBlendable& B : PP.WeightedBlendables.Array)
				{
					if (B.Object == OutlineMat)
					{
						B.Weight = 1.0f;
						bAlreadyAdded = true;
						break;
					}
				}
				if (!bAlreadyAdded)
				{
					PP.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, OutlineMat));
				}
			}
			PP.bOverride_ColorSaturation = false;
			PP.bOverride_ColorContrast = false;
			PP.bOverride_VignetteIntensity = false;
			PP.bOverride_AutoExposureBias = false;

			if (T < 2.6f)
			{
				const float LookDownAlpha = FMath::Clamp(T / 1.6f, 0.f, 1.f);
				const float Pitch = FMath::Lerp(EndingStartRotation.Pitch, -58.f, LookDownAlpha) + FMath::Sin(T * 28.f) * 1.6f;
				PC->SetControlRotation(FRotator(Pitch, EndingStartRotation.Yaw + FMath::Cos(T * 21.f) * 1.4f, 0.f));
			}
			else
			{
				const float SnapAlpha = FMath::Clamp((T - 2.6f) / 0.40f, 0.f, 1.f);
				const float Pitch = FMath::Lerp(-58.f, 72.f, SnapAlpha) + FMath::Sin(T * 42.f) * 2.8f;
				PC->SetControlRotation(FRotator(Pitch, EndingStartRotation.Yaw, 0.f));
			}
		}
	}

	const float CutsceneEndTime = (ActiveEnding == EPsychologicalEndingType::SpiritualAssimilation) ? 4.5f : 3.6f;
	if (!bEndingScreenShown && EndingElapsed >= CutsceneEndTime)
	{
		bEndingScreenShown = true;
		ShowEndingScreen();
	}
}

void UAirportPsychologySubsystem::EnsureWatchWidget()
{
	if (WatchWidget || !GEngine->GameViewport) return;
	const TSharedRef<const FCompositeFont>& Font = GetPsychMenuFont();
	const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
	TWeakObjectPtr<UAirportPsychologySubsystem> WeakSelf(this);

	WatchWidget = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("NoBrush"))
		.HAlign(HAlign_Left).VAlign(VAlign_Bottom)
		.Padding(FMargin(32, 0, 0, 74))
		.Visibility_Lambda([WeakSelf]{
			const UAirportPsychologySubsystem* Self = WeakSelf.Get();
			return (Self && Self->bWatchVisible && Self->ActiveEnding == EPsychologicalEndingType::None)
				? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		[
			SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(0.32f, 0.34f, 0.30f)).Padding(3)
			[
				SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(0.05f, 0.08f, 0.06f, 0.95f)).Padding(FMargin(14, 10))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("ELEKTRONIKA-5  ·  손목시계")))
						.Font(FSlateFontInfo(Font, 10)).ColorAndOpacity(FLinearColor(0.55f, 0.72f, 0.58f))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
					[
						SNew(STextBlock).Font(FSlateFontInfo(Font, 24))
						.ColorAndOpacity_Lambda([WeakSelf]{
							const UAirportPsychologySubsystem* Self = WeakSelf.Get();
							const bool bGlitch = Self && Self->IsWatchGlitching();
							return FSlateColor(bGlitch ? FLinearColor(0.98f, 0.26f, 0.22f) : FLinearColor(0.45f, 0.98f, 0.56f));
						})
						.Text_Lambda([WeakSelf]{
							const UAirportPsychologySubsystem* Self = WeakSelf.Get();
							return Self ? FText::FromString(Self->GetWatchDisplayClock()) : FText::GetEmpty();
						})
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(FSlateFontInfo(Font, 12))
						.ColorAndOpacity_Lambda([WeakSelf]{
							const UAirportPsychologySubsystem* Self = WeakSelf.Get();
							const bool bGlitch = Self && Self->IsWatchGlitching();
							return FSlateColor(bGlitch ? FLinearColor(0.95f, 0.38f, 0.32f) : FLinearColor(0.85f, 0.88f, 0.80f));
						})
						.Text_Lambda([WeakSelf]{
							const UAirportPsychologySubsystem* Self = WeakSelf.Get();
							return Self ? FText::FromString(Self->GetWatchDisplaySubtext()) : FText::GetEmpty();
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
					[
						SNew(STextBlock).Font(FSlateFontInfo(Font, 11))
						.ColorAndOpacity_Lambda([WeakSelf]{
							const UAirportPsychologySubsystem* Self = WeakSelf.Get();
							if (!Self) return FSlateColor(FLinearColor::White);
							const bool bDanger = Self->Sanity < 45.f || Self->Radiation > 65.f;
							return FSlateColor(bDanger ? FLinearColor(0.98f, 0.35f, 0.25f) : FLinearColor(0.70f, 0.84f, 0.72f));
						})
						.Text_Lambda([WeakSelf]{
							const UAirportPsychologySubsystem* Self = WeakSelf.Get();
							if (!Self) return FText::GetEmpty();
							return FText::FromString(FString::Printf(
								TEXT("정신력 %.0f%%   ·   피폭 %.0f%%%s"),
								Self->Sanity, Self->Radiation,
								Self->bWearingHazmatSuit ? TEXT("   [방호복]") : TEXT("")));
						})
					]
				]
			]
		];

	GEngine->GameViewport->AddViewportWidgetContent(WatchWidget.ToSharedRef(), 35);
}

void UAirportPsychologySubsystem::EnsureOverlayWidgets()
{
	if (StatusOverlayWidget || !GEngine->GameViewport) return;
	const TSharedRef<const FCompositeFont>& Font = GetPsychMenuFont();
	const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
	TWeakObjectPtr<UAirportPsychologySubsystem> WeakSelf(this);

	StatusOverlayWidget = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SColorBlock)
			.Color_Lambda([WeakSelf]{
				const UAirportPsychologySubsystem* Self = WeakSelf.Get();
				if (!Self) return FLinearColor(0, 0, 0, 0);

				if (Self->ActiveEnding == EPsychologicalEndingType::MadnessBleeding)
				{
					const float A = FMath::Clamp(Self->EndingElapsed / 3.2f, 0.f, 0.88f);
					return FLinearColor(0.42f, 0.01f, 0.01f, A);
				}
				if (Self->ActiveEnding == EPsychologicalEndingType::RadiationBlindness)
				{
					const float InvertFlash = FMath::Fmod(Self->EndingElapsed * 6.f, 1.f) < 0.5f ? 0.22f : 0.f;
					const float Whiteout = FMath::Clamp(Self->EndingElapsed / 3.4f, 0.f, 0.90f);
					return FLinearColor(0.95f - InvertFlash, 0.98f, 0.96f, Whiteout);
				}
				if (Self->ActiveEnding == EPsychologicalEndingType::SpiritualAssimilation)
				{
					return FLinearColor(0, 0, 0, 0);
				}
				if (Self->ScreenFlashAlpha > 0.01f)
				{
					return FLinearColor(Self->ScreenFlashColor.R, Self->ScreenFlashColor.G, Self->ScreenFlashColor.B, Self->ScreenFlashAlpha);
				}
				if (Self->Sanity < MadnessThresholdSevere)
				{
					const float Pulse = 0.06f + 0.08f * FMath::Abs(FMath::Sin((Self->GetWorld() ? Self->GetWorld()->GetTimeSeconds() : 0.f) * 3.5f));
					return FLinearColor(0.45f, 0.02f, 0.02f, Pulse);
				}
				return FLinearColor(0, 0, 0, 0);
			})
		]
		+ SOverlay::Slot()
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBrush"))
			.Visibility(EVisibility::Collapsed)
		]
		+ SOverlay::Slot()
		[
			SNew(SColorBlock)
			.Color_Lambda([WeakSelf]{
				const UAirportPsychologySubsystem* Self = WeakSelf.Get();
				if (!Self || Self->ActiveEnding != EPsychologicalEndingType::None || Self->Radiation < 70.f)
				{
					return FLinearColor(0.f, 0.f, 0.f, 0.f);
				}
				const float Time = Self->GetWorld() ? Self->GetWorld()->GetTimeSeconds() : 0.f;
				const float BaseAlpha = Self->Radiation < 90.f
					? FMath::GetMappedRangeValueClamped(FVector2D(70.f, 90.f), FVector2D(0.015f, 0.055f), Self->Radiation)
					: FMath::GetMappedRangeValueClamped(FVector2D(90.f, 99.f), FVector2D(0.055f, 0.085f), Self->Radiation);
				const float FrameStep = FMath::FloorToFloat(Time * 24.f);
				const float Jitter = 0.65f + 0.35f * FMath::Abs(FMath::Sin(FrameStep * 12.9898f));
				return FLinearColor(0.78f, 0.80f, 0.76f, BaseAlpha * Jitter);
			})
		];

	StatusOverlayWidget->SetVisibility(EVisibility::HitTestInvisible);
	GEngine->GameViewport->AddViewportWidgetContent(StatusOverlayWidget.ToSharedRef(), 40);
}

void UAirportPsychologySubsystem::ShowAnomalyBanner(const FString& Text, float Duration, FLinearColor Color)
{
	AirportNotice::Show(this, SubtitleKey, Duration, Color.ToFColor(true), Text);
}

void UAirportPsychologySubsystem::ShowEndingScreen()
{
	if (EndingOverlayWidget || !GEngine->GameViewport) return;
	const TSharedRef<const FCompositeFont>& Font = GetPsychMenuFont();
	const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");

	FString Headline;
	FString Detail;
	FLinearColor Accent(0.92f, 0.25f, 0.20f);

	switch (ActiveEnding)
	{
	case EPsychologicalEndingType::MadnessBleeding:
		Headline = TEXT("정신력 붕괴 : 급성 착란 및 과다출혈");
		Detail = TEXT("극심한 공포와 환각에 무너진 주인공은 온몸을 긁어대다 과다출혈로 바닥에 쓰러졌습니다.");
		Accent = FLinearColor(0.92f, 0.22f, 0.18f);
		break;
	case EPsychologicalEndingType::RadiationBlindness:
		Headline = TEXT("방사능 치사 피폭 : 급성 방사선 증후군");
		Detail = TEXT("치사량의 방사선에 장시간 노출되어 피부가 검게 짓무르고 피를 토하며, 세포가 붕괴해 장기가 멈춰 섰습니다.");
		Accent = FLinearColor(0.90f, 0.94f, 0.45f);
		break;
	case EPsychologicalEndingType::SpiritualAssimilation:
		Headline = TEXT("영적 침식 : 자아 붕괴 및 동화");
		Detail = TEXT("자아를 완전히 상실하고 공항의 새로운 이상현상으로 동화되었습니다.");
		Accent = FLinearColor(0.88f, 0.94f, 1.0f);
		break;
	case EPsychologicalEndingType::TimeExpired:
		Headline = TEXT("제한시간 초과 : 동이 텄습니다");
		Detail = TEXT("약속된 새벽 시간을 넘겨 발각 위험에 노출되었습니다. 의뢰 보수가 차감되고 철수합니다.");
		Accent = FLinearColor(0.95f, 0.68f, 0.28f);
		break;
	default:
		break;
	}

	TWeakObjectPtr<UAirportPsychologySubsystem> WeakSelf(this);
	EndingOverlayWidget = SNew(SBorder)
		.BorderImage(Solid)
		.BorderBackgroundColor(FLinearColor(0.01f, 0.01f, 0.015f, 1.0f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 14)
			[
				SNew(STextBlock).Text(FText::FromString(Headline))
				.Font(FSlateFontInfo(Font, 28)).ColorAndOpacity(Accent)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 28)
			[
				SNew(STextBlock).Text(FText::FromString(Detail))
				.Font(FSlateFontInfo(Font, 15)).ColorAndOpacity(FLinearColor(0.88f, 0.88f, 0.86f))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)
				[
					SNew(SButton).ContentPadding(FMargin(20, 10))
					.OnClicked_Lambda([WeakSelf]{
						if (UAirportPsychologySubsystem* Self = WeakSelf.Get(); Self && Self->GetWorld())
						{
							if (APlayerController* PC = Self->GetWorld()->GetFirstPlayerController())
							{
								PC->SetShowMouseCursor(false);
								PC->SetIgnoreMoveInput(false);
								PC->SetIgnoreLookInput(false);
								PC->SetInputMode(FInputModeGameOnly());
							}
							const FString CleanLevel = UGameplayStatics::GetCurrentLevelName(Self->GetWorld(), true);
							Self->ClearAllWidgets();
							UGameplayStatics::OpenLevel(Self->GetWorld(), FName(*CleanLevel));
						}
						return FReply::Handled();
					})
					[SNew(STextBlock).Text(FText::FromString(TEXT("다시 시도"))).Font(FSlateFontInfo(Font, 15))]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)
				[
					SNew(SButton).ContentPadding(FMargin(20, 10))
					.OnClicked_Lambda([WeakSelf]{
						if (UAirportPsychologySubsystem* Self = WeakSelf.Get(); Self && Self->GetWorld())
						{
							if (APlayerController* PC = Self->GetWorld()->GetFirstPlayerController())
							{
								PC->SetIgnoreMoveInput(false);
								PC->SetIgnoreLookInput(false);
							}
							Self->ClearAllWidgets();
							UGameplayStatics::OpenLevel(Self->GetWorld(), TEXT("/Game/Maps/Airport_MainMenu"));
						}
						return FReply::Handled();
					})
					[SNew(STextBlock).Text(FText::FromString(TEXT("메인 메뉴"))).Font(FSlateFontInfo(Font, 15))]
				]
			]
		];

	GEngine->GameViewport->AddViewportWidgetContent(EndingOverlayWidget.ToSharedRef(), 200);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetShowMouseCursor(true);
		PC->SetInputMode(FInputModeUIOnly());
	}
}

void UAirportPsychologySubsystem::ClearAllWidgets()
{
	if (GEngine->GameViewport)
	{
		RemoveScrawl();
		if (WatchWidget) GEngine->GameViewport->RemoveViewportWidgetContent(WatchWidget.ToSharedRef());
		if (StatusOverlayWidget) GEngine->GameViewport->RemoveViewportWidgetContent(StatusOverlayWidget.ToSharedRef());
		if (EndingOverlayWidget) GEngine->GameViewport->RemoveViewportWidgetContent(EndingOverlayWidget.ToSharedRef());
	}
	WatchWidget.Reset();
	StatusOverlayWidget.Reset();
	EndingOverlayWidget.Reset();
}
