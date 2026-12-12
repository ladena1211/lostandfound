#include "AirportMainMenu.h"
#include "AirportRunFlow.h"

#include "Camera/CameraActor.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Fonts/CompositeFont.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "AirportMainMenu"

namespace
{
constexpr float TravelTime = .78f;
constexpr float FadeStart = .22f;
constexpr float KeyTop[] = {152, 199, 245};
constexpr float KeyBottom[] = {197, 243, 292};
const FLinearColor OffWhite(.92f, .87f, .77f);

FSlateFontInfo MenuFont(int32 Size, bool bSerif = false)
{
    const FString Directory = FPaths::ProjectContentDir() / TEXT("AirportMenuUI");
    static const auto Sans = MakeShared<FCompositeFont>(NAME_None, Directory / TEXT("MenuSans.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    static const auto Serif = MakeShared<FCompositeFont>(NAME_None, Directory / TEXT("MenuSerif.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    return FSlateFontInfo(bSerif ? Serif : Sans, Size);
}


}

AAirportMenuMode::AAirportMenuMode()
{
    DefaultPawnClass = nullptr;
    PlayerControllerClass = AAirportMenuController::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void AAirportMenuMode::OpenMenu(APlayerController& Player)
{
    if (MenuPlayer || !Player.IsLocalController() || !GEngine->GameViewport)
    {
        return;
    }
    MenuPlayer = &Player;
    auto LoadBrush = [this](const FString& AssetName)
    {
        const FString AssetPath = FString::Printf(TEXT("/Game/AirportMenuUI/Console/%s.%s"), *AssetName, *AssetName);
        UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *AssetPath);
        ensureMsgf(Texture, TEXT("Missing CCTV menu art: %s"), *AssetPath);
        ConsoleTextures.Add(Texture);
        FSlateBrush& Brush = ConsoleBrushes.AddDefaulted_GetRef();
        Brush.SetResourceObject(Texture);
        Brush.DrawAs = ESlateBrushDrawType::Image;
    };
    LoadBrush(TEXT("Console"));
    for (int32 I = 0; I < 3; ++I) LoadBrush(FString::Printf(TEXT("Key%d"), I));
    for (int32 I = 0; I < 7; ++I) LoadBrush(FString::Printf(TEXT("Feed%d"), I));
    GEngine->GameViewport->AddViewportWidgetContent(
        SAssignNew(FallbackWidget, SOverlay).Visibility(EVisibility::HitTestInvisible)
        + SOverlay::Slot()[SNew(SColorBlock).Color(FLinearColor::Black)]
        + SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
        [SAssignNew(ConsoleSurface, SBox).WidthOverride(1280).HeightOverride(720)[MakeTag()]]], 20);
    SetActorTickEnabled(true);
    Player.bShowMouseCursor = true;
    GameplayMouseCapture = GEngine->GameViewport->GetMouseCaptureMode();
    FInputModeGameOnly Mode;
    Mode.SetConsumeCaptureMouseDown(false);
    Player.SetInputMode(Mode);
    GEngine->GameViewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
}

TSharedRef<SWidget> AAirportMenuMode::MakeTag()
{
    auto Surface = SNew(SOverlay);
    Surface->AddSlot()[SNew(SImage).Image(&ConsoleBrushes[0])];
    Surface->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(562, 80, 0, 0)
        [SNew(SBox).WidthOverride(626).HeightOverride(490)
        [SAssignNew(MonitorImage, SImage).Image(&ConsoleBrushes[4])]];
    TWeakObjectPtr<AAirportMenuMode> WeakThis(this);
    for (int32 I = 0; I < 3; ++I)
    {
        Surface->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(116, KeyTop[I]*2, 0, 0)
            [SNew(SBox).WidthOverride(338).HeightOverride((KeyBottom[I]-KeyTop[I])*2)
            [SNew(SImage).Image(&ConsoleBrushes[1+I])
                .Visibility_Lambda([WeakThis,I] { return WeakThis.IsValid() && WeakThis->Selection == I ? EVisibility::HitTestInvisible : EVisibility::Hidden; })]];
    }
    return Surface;
}

int32 AAirportMenuMode::RowUnderPointer() const
{
    if (!ConsoleSurface) return INDEX_NONE;
    const FVector2D Local = ConsoleSurface->GetCachedGeometry().AbsoluteToLocal(FSlateApplication::Get().GetCursorPos()) / 2.;
    if (Local.X >= 58 && Local.X <= 227)
    {
        for (int32 I=0; I<3; ++I)
            if (Local.Y >= KeyTop[I] && Local.Y <= KeyBottom[I]) return I;
    }
    return INDEX_NONE;
}

void AAirportMenuMode::UpdatePointer()
{
    if (Panel != EPanel::Menu || !MenuPlayer)
    {
        return;
    }
    float X, Y;
    if (!MenuPlayer->GetMousePosition(X, Y))
    {
        return;
    }
    const FVector2D Mouse(X, Y);
    if (!Mouse.Equals(LastMouse, .1))
    {
        LastMouse = Mouse;
        const int32 Row = RowUnderPointer();
        if (Row != INDEX_NONE)
        {
            Selection = Row;
        }
    }
}

void AAirportMenuMode::MoveSelection(int32 Direction)
{
    if (Panel == EPanel::Menu)
    {
        Selection = (Selection + Direction + 3) % 3;
    }
}

void AAirportMenuMode::Click()
{
    if (Panel == EPanel::Menu)
    {
        const int32 Row = RowUnderPointer();
        if (Row != INDEX_NONE)
        {
            Selection = Row;
            ActivateSelection();
        }
    }
}

void AAirportMenuMode::ActivateSelection()
{
    if (Panel != EPanel::Menu)
    {
        return;
    }
    switch (Selection)
    {
    case 0: StartDeparture(); break;
    case 1: ShowPanel(EPanel::Settings); break;
    case 2: ShowPanel(EPanel::Quit); break;
    }
}

void AAirportMenuMode::Back()
{
    if (Panel == EPanel::Settings || Panel == EPanel::Quit)
    {
        ClosePanel();
    }
}

void AAirportMenuMode::ShowPanel(EPanel NewPanel)
{
    if (!MenuPlayer || !GEngine->GameViewport)
    {
        return;
    }
    if (PanelWidget)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(PanelWidget.ToSharedRef());
    }
    Panel = NewPanel;
    const bool bSettings = Panel == EPanel::Settings;
    UE_LOG(LogTemp, Display, TEXT("Airport menu: %s"), bSettings ? TEXT("settings opened") : TEXT("quit confirmation opened"));
    UGameUserSettings* Settings = GEngine->GetGameUserSettings();
    if (bSettings && Settings)
    {
        const int32 CurrentQuality = Settings->GetOverallScalabilityLevel();
        QualityPreset = CurrentQuality < 0 ? 2 : FMath::Clamp(CurrentQuality, 0, 4);
        bFullscreen = Settings->GetFullscreenMode() != EWindowMode::Windowed;
    }

    TSharedRef<SVerticalBox> Controls = SNew(SVerticalBox);
    TSharedPtr<SButton> FirstButton;
    Controls->AddSlot().AutoHeight().Padding(0, 0, 0, 24)
    [
        SNew(STextBlock).Text(bSettings ? LOCTEXT("SettingsTitle", "설정") : LOCTEXT("QuitTitle", "게임을 종료할까요?"))
        .Font(MenuFont(26)).ColorAndOpacity(OffWhite)
    ];
    TWeakObjectPtr<AAirportMenuMode> WeakThis(this);
    if (bSettings && Settings)
    {
        TWeakObjectPtr<UGameUserSettings> WeakSettings(Settings);
        Controls->AddSlot().AutoHeight().Padding(0, 0, 0, 22)[UAirportRunFlow::MakeOptions(GetWorld())];
        Controls->AddSlot().AutoHeight().Padding(0, 0, 0, 9)
        [
            SAssignNew(FirstButton, SButton)
            .OnClicked_Lambda([WeakThis] { if (AAirportMenuMode* Self = WeakThis.Get()) Self->bFullscreen = !Self->bFullscreen; return FReply::Handled(); })
            [
                SNew(STextBlock).Font(MenuFont(17))
                .Text_Lambda([WeakThis] { return WeakThis.IsValid() && WeakThis->bFullscreen ? LOCTEXT("Fullscreen", "화면 모드  ·  전체 화면") : LOCTEXT("Windowed", "화면 모드  ·  창 모드"); })
            ]
        ];
        Controls->AddSlot().AutoHeight().Padding(0, 0, 0, 9)
        [
            SNew(SButton).OnClicked_Lambda([WeakThis] { if (AAirportMenuMode* Self = WeakThis.Get()) Self->QualityPreset = (Self->QualityPreset + 1) % 5; return FReply::Handled(); })
            [
                SNew(STextBlock).Font(MenuFont(17))
                .Text_Lambda([WeakThis]
                {
                    const FText Levels[] = { LOCTEXT("Low", "낮음"), LOCTEXT("Medium", "보통"), LOCTEXT("High", "높음"),
                        LOCTEXT("Epic", "매우 높음"), LOCTEXT("Cinematic", "시네마틱") };
                    const int32 Preset = WeakThis.IsValid() ? FMath::Clamp(WeakThis->QualityPreset, 0, 4) : 2;
                    return FText::Format(LOCTEXT("Quality", "그래픽 품질  ·  {0}"), Levels[Preset]);
                })
            ]
        ];
        Controls->AddSlot().AutoHeight().Padding(0, 0, 0, 9)
        [
            SNew(SButton).OnClicked_Lambda([WeakThis, WeakSettings]
            {
                AAirportMenuMode* Self = WeakThis.Get();
                UGameUserSettings* ValidSettings = WeakSettings.Get();
                if (Self && ValidSettings)
                {
                    ValidSettings->SetFullscreenMode(Self->bFullscreen ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
                    if (ValidSettings->GetOverallScalabilityLevel() != Self->QualityPreset)
                    {
                        ValidSettings->SetOverallScalabilityLevel(Self->QualityPreset);
                    }
                    ValidSettings->ApplySettings(false);
                    Self->ClosePanel();
                }
                return FReply::Handled();
            })
            [
                SNew(STextBlock).Text(LOCTEXT("Apply", "적용")).Font(MenuFont(17))
            ]
        ];
    }

    Controls->AddSlot().AutoHeight().Padding(0, 0, 0, 9)
    [
        SNew(SButton).OnClicked_Lambda([WeakThis] { if (AAirportMenuMode* Self = WeakThis.Get()) Self->ClosePanel(); return FReply::Handled(); })
        [
            SNew(STextBlock).Text(LOCTEXT("Back", "돌아가기")).Font(MenuFont(17))
        ]
    ];
    if (!bSettings)
    {
        Controls->AddSlot().AutoHeight()
        [
            SAssignNew(FirstButton, SButton).OnClicked_Lambda([WeakThis]
            {
                if (AAirportMenuMode* Self = WeakThis.Get())
                {
                    UKismetSystemLibrary::QuitGame(Self, Self->MenuPlayer, EQuitPreference::Quit, false);
                }
                return FReply::Handled();
            })
            [
                SNew(STextBlock).Text(LOCTEXT("ConfirmQuit", "게임 종료")).Font(MenuFont(17))
            ]
        ];
    }

    GEngine->GameViewport->AddViewportWidgetContent(
        SAssignNew(PanelWidget, SOverlay)
        + SOverlay::Slot()[SNew(SColorBlock).Color(FLinearColor(0, 0, 0, .62f))]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.052f, .050f, .043f)).Padding(32.f)
            [
                SNew(SBox).WidthOverride(365.f)[Controls]
            ]
        ], 25);
    FInputModeGameAndUI Mode;
    if (FirstButton)
    {
        Mode.SetWidgetToFocus(FirstButton);
    }
    Mode.SetHideCursorDuringCapture(false);
    MenuPlayer->SetInputMode(Mode);
}

void AAirportMenuMode::ClosePanel()
{
    if (GEngine->GameViewport && PanelWidget)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(PanelWidget.ToSharedRef());
    }
    PanelWidget.Reset();
    Panel = EPanel::Menu;
    if (MenuPlayer)
    {
        FInputModeGameOnly Mode;
        Mode.SetConsumeCaptureMouseDown(false);
        MenuPlayer->SetInputMode(Mode);
        if (GEngine->GameViewport)
        {
            GEngine->GameViewport->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
        }
    }
}

void AAirportMenuMode::StartDeparture()
{
    if (!MenuPlayer || !GEngine->GameViewport)
    {
        return;
    }
    Panel = EPanel::Departure;
    MenuPlayer->bShowMouseCursor = false;
    MenuPlayer->SetInputMode(FInputModeGameOnly());
    GEngine->GameViewport->SetMouseCaptureMode(GameplayMouseCapture);
    BurstRemaining = .45f;
    FrameRemaining = 0.f;
    TWeakObjectPtr<AAirportMenuMode> WeakThis(this);
    GEngine->GameViewport->AddViewportWidgetContent(
        SAssignNew(FadeWidget, SColorBlock)
        .Visibility(EVisibility::HitTestInvisible)
        .Color_Lambda([WeakThis]
        {
            const float Time = WeakThis.IsValid() ? WeakThis->DepartureTime : TravelTime;
            return FLinearColor(0.f, 0.f, 0.f, FMath::Clamp((Time - FadeStart) / (TravelTime - FadeStart), 0.f, 1.f));
        }),
        30);
    SetActorTickEnabled(true);
    UE_LOG(LogTemp, Display, TEXT("Airport menu: CCTV signal closing"));
}

void AAirportMenuMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    BurstRemaining -= DeltaSeconds;
    NextBurst -= DeltaSeconds;
    if (NextBurst <= 0.f)
    {
        BurstRemaining = FMath::FRandRange(.13f, .34f);
        NextBurst = FMath::FRandRange(2.6f, 6.8f);
        FrameRemaining = 0.f;
    }
    FrameRemaining -= DeltaSeconds;
    const int32 PreviousFrame = FeedFrame;
    if (BurstRemaining <= 0.f) FeedFrame = 0;
    else if (FrameRemaining <= 0.f)
    {
        FeedFrame = (FeedFrame + FMath::RandRange(0, 4)) % 6 + 1;
        FrameRemaining = .045f;
    }
    if (FeedFrame != PreviousFrame && MonitorImage)
    {
        MonitorImage->SetImage(&ConsoleBrushes[4 + FeedFrame]);
    }
    if (Panel != EPanel::Departure) return;
    DepartureTime += DeltaSeconds;
    if (DepartureTime >= TravelTime)
    {
        SetActorTickEnabled(false);
        UE_LOG(LogTemp, Display, TEXT("Airport menu: opening Airport_Current"));
        UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/Airport_Current")));
    }
}

void AAirportMenuMode::RemoveViewportWidgets()
{
    if (GEngine->GameViewport)
    {
        if (PanelWidget)
        {
            GEngine->GameViewport->RemoveViewportWidgetContent(PanelWidget.ToSharedRef());
        }
        if (FadeWidget)
        {
            GEngine->GameViewport->RemoveViewportWidgetContent(FadeWidget.ToSharedRef());
        }
        if (FallbackWidget)
        {
            GEngine->GameViewport->RemoveViewportWidgetContent(FallbackWidget.ToSharedRef());
        }
    }
    PanelWidget.Reset();
    FadeWidget.Reset();
    FallbackWidget.Reset();
    ConsoleSurface.Reset();
    MonitorImage.Reset();
}

void AAirportMenuMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (MenuPlayer && GEngine->GameViewport)
    {
        GEngine->GameViewport->SetMouseCaptureMode(GameplayMouseCapture);
    }
    RemoveViewportWidgets();
    Super::EndPlay(EndPlayReason);
}

void AAirportMenuController::BeginPlay()
{
    Super::BeginPlay();
    GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]
    {
        if (AAirportMenuMode* Menu = GetWorld()->GetAuthGameMode<AAirportMenuMode>())
        {
            Menu->OpenMenu(*this);
        }
    }));
}

void AAirportMenuController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::Up, IE_Pressed, this, &AAirportMenuController::Previous);
    InputComponent->BindKey(EKeys::Down, IE_Pressed, this, &AAirportMenuController::Next);
    InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &AAirportMenuController::Accept);
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AAirportMenuController::ClickTag);
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AAirportMenuController::GoBack);
}

void AAirportMenuController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    if (AAirportMenuMode* Menu = GetWorld()->GetAuthGameMode<AAirportMenuMode>())
    {
        Menu->UpdatePointer();
    }
}

void AAirportMenuController::Previous() { if (auto* Menu = GetWorld()->GetAuthGameMode<AAirportMenuMode>()) Menu->MoveSelection(-1); }
void AAirportMenuController::Next() { if (auto* Menu = GetWorld()->GetAuthGameMode<AAirportMenuMode>()) Menu->MoveSelection(1); }
void AAirportMenuController::Accept() { if (auto* Menu = GetWorld()->GetAuthGameMode<AAirportMenuMode>()) Menu->ActivateSelection(); }
void AAirportMenuController::ClickTag() { if (auto* Menu = GetWorld()->GetAuthGameMode<AAirportMenuMode>()) Menu->Click(); }
void AAirportMenuController::GoBack() { if (auto* Menu = GetWorld()->GetAuthGameMode<AAirportMenuMode>()) Menu->Back(); }

#undef LOCTEXT_NAMESPACE
