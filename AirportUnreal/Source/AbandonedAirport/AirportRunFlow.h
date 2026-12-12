#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Layout/Margin.h"
#include "Layout/Visibility.h"
#include "Subsystems/WorldSubsystem.h"
#include "AirportRunFlow.generated.h"

class SWidget;

UCLASS()
class ABANDONEDAIRPORT_API UAirportProfile : public USaveGame
{
    GENERATED_BODY()

public:
    static UAirportProfile& Get();
    void Store();
    void Apply(UWorld* World) const;

    UPROPERTY()
    float Volume = .8f;
    UPROPERTY()
    float MouseSensitivity = 1.f;
    UPROPERTY()
    int32 RunsStarted = 0;
    UPROPERTY()
    int32 RunsFinished = 0;
    UPROPERTY()
    int32 BestPay = 0;
    UPROPERTY()
    float BestSeconds = 0.f;
};

struct FAirportRunSummary
{
    FString MainItem;
    int32 OptionalFound = 0;
    int32 OptionalTotal = 0;
    float Seconds = 0.f;
    float SecondsLeft = 0.f;
    float Sanity = 0.f;
    float Radiation = 0.f;
};

namespace AirportNotice
{
void Show(const UObject* Context, int32 Key, float Duration, const FColor& Color, const FString& Text);
void Clear(const UObject* Context, int32 Key);
}

UCLASS()
class ABANDONEDAIRPORT_API UAirportRunFlow : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

    void OpenPause();
    void ClosePause();
    bool IsPauseOpen() const { return PauseWidget.IsValid(); }
    void ShowResult(const FAirportRunSummary& Summary);
    bool IsResultOpen() const { return ResultWidget.IsValid(); }
    void AddNotice(int32 Key, float Duration, const FColor& Color, const FString& Text);
    void ClearNotice(int32 Key);

    static TSharedRef<SWidget> MakeOptions(TWeakObjectPtr<UWorld> World);

private:
    struct FNotice
    {
        int32 Key = -1;
        FString Text;
        FLinearColor Color;
        double Until = 0.0;
        double Since = 0.0;
    };
    void EnsureHud();
    TSharedRef<SWidget> MakeSubtitleRow(int32 Row);
    EVisibility GetHudVisibility() const;
    EVisibility GetSubtitleVisibility() const;
    FMargin GetSubtitlePadding() const;
    FLinearColor FadeObjective(const FLinearColor& Color) const;
    FLinearColor FadeNotice(const FNotice& Notice) const;
    void Restart();
    void Travel(const FName& Level);
    void Remove(TSharedPtr<SWidget>& Widget);
    void FreeCursor(bool bFree);

    TArray<FNotice> Notices;
    FString Objective;
    double ObjectiveSince = 0.0;
    TSharedPtr<SWidget> HudWidget;
    TSharedPtr<SWidget> PauseWidget;
    TSharedPtr<SWidget> ResultWidget;
    uint64 PauseFrame = 0;
    bool bProfileApplied = false;
    bool bCountedRun = false;
};
