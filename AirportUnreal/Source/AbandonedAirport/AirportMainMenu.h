#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Styling/SlateBrush.h"
#include "AirportMainMenu.generated.h"

class UAudioComponent;
class UTexture2D;
class UWidgetComponent;
class SWidget;

UCLASS()
class ABANDONEDAIRPORT_API AAirportMenuMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    AAirportMenuMode();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void OpenMenu(APlayerController& Player);
    void MoveSelection(int32 Direction);
    void UpdatePointer();
    void Click();
    void ActivateSelection();
    void Back();

private:
    enum class EPanel : uint8 { Menu, Settings, Quit, Departure };
    TSharedRef<SWidget> MakeTag();
    void ShowPanel(EPanel NewPanel);
    void ClosePanel();
    void StartDeparture();
    int32 RowUnderPointer() const;
    void RemoveViewportWidgets();

    UPROPERTY(Transient)
    TObjectPtr<APlayerController> MenuPlayer;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UTexture2D>> ConsoleTextures;
    TArray<FSlateBrush> ConsoleBrushes;
    TSharedPtr<SWidget> ConsoleSurface;
    TSharedPtr<SWidget> PanelWidget;
    TSharedPtr<SWidget> FadeWidget;
    TSharedPtr<SWidget> FallbackWidget;
    TSharedPtr<class SImage> MonitorImage;
    float NextBurst = 1.1f;
    float BurstRemaining = 0.f;
    float FrameRemaining = 0.f;
    int32 FeedFrame = 0;
    FVector2D LastMouse = FVector2D(-1., -1.);
    EPanel Panel = EPanel::Menu;
    EMouseCaptureMode GameplayMouseCapture = EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown;
    int32 Selection = 0;
    int32 QualityPreset = 2;
    bool bFullscreen = false;
    float DepartureTime = 0.f;
};

UCLASS()
class ABANDONEDAIRPORT_API AAirportMenuController : public APlayerController
{
    GENERATED_BODY()

protected:
    virtual void BeginPlay() override;
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float DeltaSeconds) override;

private:
    void Previous();
    void Next();
    void Accept();
    void ClickTag();
    void GoBack();
};
