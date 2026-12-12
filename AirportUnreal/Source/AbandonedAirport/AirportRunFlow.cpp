#include "AirportRunFlow.h"
#include "AirportAtmosphere.h"
#include "AirportDoor.h"
#include "AirportDoorInternal.h"
#include "AirportMainMenu.h"
#include "AudioDevice.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace AirportFlowUI
{
const TCHAR* const MainMenuLevel = TEXT("/Game/Maps/Airport_MainMenu");
const TCHAR* const ProfileSlot = TEXT("AirportProfile");
const FLinearColor Paper(.86f, .82f, .72f);
const FLinearColor PaperSoft(.50f, .48f, .42f);
const FLinearColor Amber(.92f, .62f, .24f);
constexpr int32 NoticeRows = 3;

FSlateFontInfo Sans(int32 Size) { return FSlateFontInfo(GetSharedAirportMenuFont(), Size); }

TSharedRef<STextBlock> Line(const FString& Value, int32 Size, const FLinearColor& Color)
{
    return SNew(STextBlock).Text(FText::FromString(Value)).Font(Sans(Size)).ColorAndOpacity(Color);
}

const FButtonStyle* MenuButton()
{
    static const FButtonStyle Style = FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(FLinearColor(.050f, .050f, .046f), 3.f, FLinearColor(.18f, .17f, .14f), 1.f))
        .SetHovered(FSlateRoundedBoxBrush(FLinearColor(.16f, .11f, .045f), 3.f, Amber, 1.f))
        .SetPressed(FSlateRoundedBoxBrush(FLinearColor(.09f, .06f, .03f), 3.f, Amber, 1.f))
        .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
    return &Style;
}

TSharedRef<SWidget> MenuRow(const FString& Label, TFunction<void()> Run)
{
    return SNew(SButton).ButtonStyle(MenuButton()).HAlign(HAlign_Center).ContentPadding(FMargin(18.f, 9.f)).IsFocusable(false)
        .OnClicked_Lambda([Run]{ Run(); return FReply::Handled(); })[Line(Label, 15, Paper)];
}

const FSlateBrush* Card()
{
    static const FSlateRoundedBoxBrush Brush(FLinearColor(.022f, .022f, .020f, .96f), 5.f, FLinearColor(.20f, .18f, .14f), 1.f);
    return &Brush;
}

TSharedRef<SWidget> SliderRow(const FString& Label, TFunction<float()> Get, TFunction<void(float)> Set, TFunction<void()> Done, TFunction<FString(float)> Format)
{
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f)[Line(Label, 13, Paper)]
            + SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Font(Sans(13)).ColorAndOpacity(Amber)
                .Text_Lambda([Get, Format]{ return FText::FromString(Format(Get())); })]]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
        [SNew(SSlider).IsFocusable(false).Value_Lambda([Get]{ return Get(); })
            .SliderBarColor(PaperSoft).SliderHandleColor(Amber)
            .OnValueChanged_Lambda([Set](float Value){ Set(Value); })
            .OnMouseCaptureEnd_Lambda([Done]{ Done(); })];
}

FString Clock(float Seconds)
{
    const int32 Whole = FMath::Max(0, FMath::RoundToInt(Seconds));
    return FString::Printf(TEXT("%d분 %02d초"), Whole / 60, Whole % 60);
}

FString Money(int32 Value) { return FText::AsNumber(Value).ToString() + TEXT("원"); }

TSharedRef<SWidget> MakeWindow(TSharedRef<SWidget> Content, float Width, const FMargin& Padding, float Dim)
{
    return SNew(SOverlay)
        + SOverlay::Slot()[SNew(SColorBlock).Color(FLinearColor(0.f, 0.f, 0.f, Dim))]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SBorder).BorderImage(Card()).Padding(Padding)[SNew(SBox).WidthOverride(Width)[Content]]];
}

int32 GraphicsQuality()
{
    const int32 Level = GEngine->GetGameUserSettings()->GetOverallScalabilityLevel();
    return Level < 0 ? 2 : FMath::Min(Level, 4);
}

void NextGraphicsQuality()
{
    UGameUserSettings* Settings = GEngine->GetGameUserSettings();
    Settings->SetOverallScalabilityLevel((GraphicsQuality() + 1) % 5);
    Settings->ApplyNonResolutionSettings();
    Settings->SaveSettings();
}

TSharedRef<SWidget> QualityRow()
{
    return SNew(SButton).ButtonStyle(MenuButton()).HAlign(HAlign_Center).ContentPadding(FMargin(18.f, 9.f)).IsFocusable(false)
        .OnClicked_Lambda([]{ NextGraphicsQuality(); return FReply::Handled(); })
        [SNew(STextBlock).Font(Sans(15)).ColorAndOpacity(Paper).Text_Lambda([]
        {
            static const TCHAR* const Names[] = { TEXT("낮음"), TEXT("보통"), TEXT("높음"), TEXT("매우 높음"), TEXT("시네마틱") };
            return FText::FromString(FString(TEXT("그래픽 품질  ·  ")) + Names[GraphicsQuality()]);
        })];
}

const TCHAR* GradeRun(const FAirportRunSummary& Summary)
{
    float OptionalRate = 1.f;
    if (Summary.OptionalTotal > 0) OptionalRate = static_cast<float>(Summary.OptionalFound) / Summary.OptionalTotal;

    float Score = .40f;
    Score += .20f * OptionalRate;
    Score += .15f * FMath::Clamp(Summary.SecondsLeft / 300.f, 0.f, 1.f);
    Score += .15f * Summary.Sanity / 100.f;
    Score += .10f * (1.f - Summary.Radiation / 100.f);

    if (Score >= .88f) return TEXT("S");
    if (Score >= .75f) return TEXT("A");
    if (Score >= .62f) return TEXT("B");
    return TEXT("C");
}
}

using namespace AirportFlowUI;

UAirportProfile& UAirportProfile::Get()
{
    static UAirportProfile* Profile = nullptr;
    if (!Profile)
    {
        Profile = Cast<UAirportProfile>(UGameplayStatics::LoadGameFromSlot(ProfileSlot, 0));
        if (!Profile) Profile = NewObject<UAirportProfile>();
        Profile->AddToRoot();
        Profile->Volume = FMath::Clamp(Profile->Volume, 0.f, 1.f);
        Profile->MouseSensitivity = FMath::Clamp(Profile->MouseSensitivity, .2f, 3.f);
    }
    return *Profile;
}

void UAirportProfile::Store()
{
    UGameplayStatics::SaveGameToSlot(this, ProfileSlot, 0);
}

void UAirportProfile::Apply(UWorld* World) const
{
    if (!World) return;
    if (FAudioDevice* Device = World->GetAudioDeviceRaw()) Device->SetTransientPrimaryVolume(Volume);
    if (APlayerController* Controller = World->GetFirstPlayerController())
    {
        PRAGMA_DISABLE_DEPRECATION_WARNINGS
        const APlayerController* Defaults = Controller->GetClass()->GetDefaultObject<APlayerController>();
        Controller->SetDeprecatedInputYawScale(Defaults->GetDeprecatedInputYawScale() * MouseSensitivity);
        Controller->SetDeprecatedInputPitchScale(Defaults->GetDeprecatedInputPitchScale() * MouseSensitivity);
        PRAGMA_ENABLE_DEPRECATION_WARNINGS
    }
}

void AirportNotice::Show(const UObject* Context, int32 Key, float Duration, const FColor& Color, const FString& Text)
{
    if (UAirportRunFlow* Flow = Context->GetWorld()->GetSubsystem<UAirportRunFlow>()) Flow->AddNotice(Key, Duration, Color, Text);
}

void AirportNotice::Clear(const UObject* Context, int32 Key)
{
    if (UAirportRunFlow* Flow = Context->GetWorld()->GetSubsystem<UAirportRunFlow>()) Flow->ClearNotice(Key);
}

void UAirportRunFlow::ClearNotice(int32 Key)
{
    Notices.RemoveAll([Key](const FNotice& Notice) { return Notice.Key == Key; });
}

bool UAirportRunFlow::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UAirportRunFlow::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UAirportRunFlow, STATGROUP_Tickables);
}

void UAirportRunFlow::Deinitialize()
{
    Remove(HudWidget);
    Remove(PauseWidget);
    Remove(ResultWidget);
    Super::Deinitialize();
}

void UAirportRunFlow::Remove(TSharedPtr<SWidget>& Widget)
{
    if (Widget && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
    Widget.Reset();
}

void UAirportRunFlow::FreeCursor(bool bFree)
{
    APlayerController* Controller = GetWorld()->GetFirstPlayerController();
    if (!Controller) return;
    Controller->SetShowMouseCursor(bFree);
    if (bFree) Controller->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
    else Controller->SetInputMode(FInputModeGameOnly());
}

void UAirportRunFlow::Travel(const FName& Level)
{
    UGameplayStatics::SetGamePaused(this, false);
    Remove(PauseWidget);
    Remove(ResultWidget);
    FreeCursor(false);
    UGameplayStatics::OpenLevel(this, Level);
}

void UAirportRunFlow::Restart()
{
    Travel(FName(*UGameplayStatics::GetCurrentLevelName(this, true)));
}

void UAirportRunFlow::AddNotice(int32 Key, float Duration, const FColor& Color, const FString& Text)
{
    EnsureHud();
    const double Now = FPlatformTime::Seconds();
    FNotice NewNotice = { Key, Text, FLinearColor(Color), Now + Duration, Now };

    FNotice* Existing = Key < 0 ? nullptr : Notices.FindByPredicate([Key](const FNotice& Notice) { return Notice.Key == Key; });
    if (Existing)
    {
        if (Existing->Text == Text) NewNotice.Since = Existing->Since;
        *Existing = NewNotice;
        return;
    }

    Notices.Add(NewNotice);
    if (Notices.Num() > NoticeRows) Notices.RemoveAt(0);
}

void UAirportRunFlow::Tick(float DeltaSeconds)
{
    UWorld* World = GetWorld();
    APlayerController* Controller = World->GetFirstPlayerController();
    if (!Controller) return;
    if (!bProfileApplied)
    {
        bProfileApplied = true;
        UAirportProfile::Get().Apply(World);
    }
    if (World->GetAuthGameMode<AAirportMenuMode>()) return;

    if (IsPauseOpen())
    {
        const bool bClosePressed = Controller->WasInputKeyJustPressed(EKeys::Escape) || Controller->WasInputKeyJustPressed(EKeys::P);
        if (bClosePressed && PauseFrame != GFrameCounter) ClosePause();
        return;
    }

    EnsureHud();
    const double Now = FPlatformTime::Seconds();
    Notices.RemoveAll([Now](const FNotice& Notice) { return Notice.Until <= Now; });

    const UAirportDoorInput* Input = World->GetSubsystem<UAirportDoorInput>();
    const FString Current = Input->DescribeObjective();
    if (Current != Objective)
    {
        Objective = Current;
        ObjectiveSince = Now;
    }
    if (!bCountedRun && Input->HasOrder())
    {
        bCountedRun = true;
        ++UAirportProfile::Get().RunsStarted;
        UAirportProfile::Get().Store();
    }
}

EVisibility UAirportRunFlow::GetHudVisibility() const
{
    const UAirportDoorInput* Input = GetWorld()->GetSubsystem<UAirportDoorInput>();
    const bool bVisible = !IsPauseOpen() && !IsResultOpen() && Input->ShouldShowHud();
    return bVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
}

EVisibility UAirportRunFlow::GetSubtitleVisibility() const
{
    const UAirportDoorInput* Input = GetWorld()->GetSubsystem<UAirportDoorInput>();
    const bool bVisible = !IsPauseOpen() && !IsResultOpen() && Input->ShouldShowSubtitles();
    return bVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
}

FMargin UAirportRunFlow::GetSubtitlePadding() const
{
    const bool bSkillCheckOpen = GetWorld()->GetSubsystem<UAirportDoorInput>()->IsSkillCheckOpen();
    return FMargin(0.f, 0.f, 0.f, bSkillCheckOpen ? 314.f : 164.f);
}

FLinearColor UAirportRunFlow::FadeObjective(const FLinearColor& Color) const
{
    if (Objective.IsEmpty()) return FLinearColor::Transparent;
    const float Age = static_cast<float>(FPlatformTime::Seconds() - ObjectiveSince);
    const float FadeIn = FMath::Clamp(Age / .6f, 0.f, 1.f);
    const float FadeOut = FMath::Clamp((9.f - Age) / 1.2f, 0.f, 1.f);
    return Color.CopyWithNewOpacity(FadeIn * FadeOut);
}

FLinearColor UAirportRunFlow::FadeNotice(const FNotice& Notice) const
{
    const double Now = FPlatformTime::Seconds();
    const double FadeIn = FMath::Clamp((Now - Notice.Since) / .2, 0., 1.);
    const double FadeOut = FMath::Clamp((Notice.Until - Now) / .45, 0., 1.);
    return FLinearColor(1.f, 1.f, 1.f, static_cast<float>(FadeIn * FadeOut));
}

TSharedRef<SWidget> UAirportRunFlow::MakeSubtitleRow(int32 Row)
{
    const TWeakObjectPtr<UAirportRunFlow> WeakSelf(this);
    const auto GetNotice = [WeakSelf, Row]() -> FNotice
    {
        return WeakSelf.IsValid() && WeakSelf->Notices.IsValidIndex(Row) ? WeakSelf->Notices[Row] : FNotice();
    };
    FSlateFontInfo Font = Sans(17);
    Font.OutlineSettings = FFontOutlineSettings(1, FLinearColor(0.f, 0.f, 0.f, .75f));

    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBrush")).Padding(0.f)
        .Visibility_Lambda([GetNotice]{ return GetNotice().Text.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
        .ColorAndOpacity_Lambda([WeakSelf, GetNotice]{ return WeakSelf.IsValid() ? WeakSelf->FadeNotice(GetNotice()) : FLinearColor::Transparent; })
        [
            SNew(STextBlock).Font(Font).Justification(ETextJustify::Center)
            .ShadowOffset(FVector2D(1.f, 2.f)).ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, .8f))
            .Text_Lambda([GetNotice]{ return FText::FromString(GetNotice().Text); })
            .ColorAndOpacity_Lambda([GetNotice]{ return FSlateColor(GetNotice().Color); })
        ];
}

void UAirportRunFlow::EnsureHud()
{
    if (HudWidget || !GEngine->GameViewport) return;

    const TSharedRef<SVerticalBox> Subtitles = SNew(SVerticalBox);
    for (int32 Row = 0; Row < NoticeRows; ++Row)
    {
        Subtitles->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 3.f)[MakeSubtitleRow(Row)];
    }

    const TWeakObjectPtr<UAirportRunFlow> WeakSelf(this);
    const auto Fade = [WeakSelf](const FLinearColor& Color)
    {
        return WeakSelf.IsValid() ? WeakSelf->FadeObjective(Color) : FLinearColor::Transparent;
    };
    const auto ObjectiveBar = SNew(SColorBlock).Color_Lambda([Fade]{ return Fade(Amber); });
    const auto ObjectiveText = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(STextBlock).Font(Sans(11)).Text(FText::FromString(TEXT("지금 할 일")))
            .ColorAndOpacity_Lambda([Fade]{ return FSlateColor(Fade(Amber)); })
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
        [
            SNew(STextBlock).Font(Sans(15))
            .Text_Lambda([WeakSelf]{ return WeakSelf.IsValid() ? FText::FromString(WeakSelf->Objective) : FText::GetEmpty(); })
            .ColorAndOpacity_Lambda([Fade]{ return FSlateColor(Fade(Paper)); })
        ];

    HudWidget = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
        + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(34.f, 34.f, 0.f, 0.f)
        [
            SNew(SHorizontalBox).Visibility_UObject(this, &UAirportRunFlow::GetHudVisibility)
            + SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(3.f)[ObjectiveBar]]
            + SHorizontalBox::Slot().AutoWidth().Padding(11.f, 0.f, 0.f, 0.f)[ObjectiveText]
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom)
        [
            SNew(SBox)
            .Visibility_UObject(this, &UAirportRunFlow::GetSubtitleVisibility)
            .Padding_UObject(this, &UAirportRunFlow::GetSubtitlePadding)
            [Subtitles]
        ];
    GEngine->GameViewport->AddViewportWidgetContent(HudWidget.ToSharedRef(), 34);
}

TSharedRef<SWidget> UAirportRunFlow::MakeOptions(TWeakObjectPtr<UWorld> World)
{
    static constexpr float LowestSensitivity = .2f;
    static constexpr float SensitivityRange = 2.8f;
    UAirportProfile* Profile = &UAirportProfile::Get();
    const auto Store = [Profile]{ Profile->Store(); };

    const auto VolumeRow = SliderRow(TEXT("전체 음량"),
        [Profile]{ return Profile->Volume; },
        [Profile, World](float Value){ Profile->Volume = Value; Profile->Apply(World.Get()); },
        Store,
        [](float Value){ return FString::Printf(TEXT("%.0f%%"), Value * 100.f); });
    const auto SensitivityRow = SliderRow(TEXT("마우스 감도"),
        [Profile]{ return (Profile->MouseSensitivity - LowestSensitivity) / SensitivityRange; },
        [Profile, World](float Value){ Profile->MouseSensitivity = LowestSensitivity + SensitivityRange * Value; Profile->Apply(World.Get()); },
        Store,
        [](float Value){ return FString::Printf(TEXT("%.2f배"), LowestSensitivity + SensitivityRange * Value); });

    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[VolumeRow]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[SensitivityRow];
}

void UAirportRunFlow::OpenPause()
{
    if (PauseFrame == GFrameCounter || PauseWidget || ResultWidget || !GEngine->GameViewport) return;
    PauseFrame = GFrameCounter;

    const TSharedRef<SVerticalBox> Menu = SNew(SVerticalBox);
    const auto Add = [&](TSharedRef<SWidget> Widget, float Top)
    {
        Menu->AddSlot().AutoHeight().Padding(0.f, Top, 0.f, 0.f)[Widget];
    };
    const FString CurrentObjective = GetWorld()->GetSubsystem<UAirportDoorInput>()->DescribeObjective();

    Add(Line(TEXT("잠시 멈춤"), 24, Paper), 0.f);
    Add(SNew(STextBlock).Font(Sans(13)).ColorAndOpacity(PaperSoft).AutoWrapText(true).Text(FText::FromString(CurrentObjective)), 6.f);
    Add(MenuRow(TEXT("계속하기"), [this]{ ClosePause(); }), 20.f);
    Add(MakeOptions(GetWorld()), 22.f);
    Add(QualityRow(), 20.f);
    Add(MenuRow(TEXT("처음부터 다시"), [this]{ Restart(); }), 22.f);
    Add(MenuRow(TEXT("메인 메뉴로"), [this]{ Travel(MainMenuLevel); }), 8.f);
    Add(Line(TEXT("[Esc] 또는 [P]  계속하기"), 11, PaperSoft), 16.f);

    PauseWidget = MakeWindow(Menu, 340.f, FMargin(34.f, 28.f), .66f);
    GEngine->GameViewport->AddViewportWidgetContent(PauseWidget.ToSharedRef(), 180);
    UGameplayStatics::SetGamePaused(this, true);
    FreeCursor(true);
}

void UAirportRunFlow::ClosePause()
{
    if (!PauseWidget) return;
    PauseFrame = GFrameCounter;
    Remove(PauseWidget);
    UAirportProfile::Get().Store();
    UGameplayStatics::SetGamePaused(this, false);
    FreeCursor(false);
}

void UAirportRunFlow::ShowResult(const FAirportRunSummary& Summary)
{
    if (ResultWidget || !GEngine->GameViewport) return;
    ClosePause();

    const float TimeBonusRate = FMath::Clamp(Summary.SecondsLeft / 400.f, 0.f, 1.f);
    const float ExcessRadiation = FMath::Max(0.f, Summary.Radiation - 20.f);
    const int32 BasePay = 800000;
    const int32 OptionalPay = Summary.OptionalFound * 150000;
    const int32 TimePay = FMath::RoundToInt(TimeBonusRate * 20.f) * 10000;
    const int32 Treatment = FMath::RoundToInt(ExcessRadiation * .3f) * 10000;
    const int32 Total = BasePay + OptionalPay + TimePay - Treatment;

    UAirportProfile& Profile = UAirportProfile::Get();
    const bool bRecord = Total > Profile.BestPay;
    ++Profile.RunsFinished;
    Profile.BestPay = FMath::Max(Profile.BestPay, Total);
    if (Profile.BestSeconds <= 0.f || Summary.Seconds < Profile.BestSeconds) Profile.BestSeconds = Summary.Seconds;
    Profile.Store();

    const TSharedRef<SVerticalBox> Sheet = SNew(SVerticalBox);
    const auto Add = [&](TSharedRef<SWidget> Widget, float Top)
    {
        Sheet->AddSlot().AutoHeight().Padding(0.f, Top, 0.f, 0.f)[Widget];
    };
    const auto AddPair = [&](const FString& Label, const FString& Value, const FLinearColor& Color = Paper, float Top = 7.f)
    {
        Add(SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f)[Line(Label, 14, PaperSoft)]
            + SHorizontalBox::Slot().AutoWidth()[Line(Value, 14, Color)], Top);
    };
    const auto AddRule = [&](float Top)
    {
        Add(SNew(SBox).HeightOverride(1.f)[SNew(SColorBlock).Color(FLinearColor(.25f, .23f, .18f))], Top);
    };

    const auto Heading = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[Line(TEXT("유실물 회수 정산서"), 13, Amber)]
        + SVerticalBox::Slot().AutoHeight()[Line(TEXT("회수 완료"), 27, Paper)];
    Add(SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom)[Heading]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)[Line(GradeRun(Summary), 46, Amber)], 0.f);

    AddRule(12.f);
    AddPair(TEXT("필수 회수품"), Summary.MainItem, Paper, 14.f);
    AddPair(TEXT("선택 회수품"), FString::Printf(TEXT("%d / %d"), Summary.OptionalFound, Summary.OptionalTotal));
    AddPair(TEXT("걸린 시간"), Clock(Summary.Seconds));
    AddPair(TEXT("남은 정신력"), FString::Printf(TEXT("%.0f%%"), Summary.Sanity));
    AddPair(TEXT("피폭량"), FString::Printf(TEXT("%.0f%%"), Summary.Radiation));

    AddRule(14.f);
    AddPair(TEXT("기본 보수"), Money(BasePay), Paper, 14.f);
    if (OptionalPay) AddPair(TEXT("추가 회수 보수"), TEXT("+") + Money(OptionalPay));
    if (TimePay) AddPair(TEXT("조기 철수 수당"), TEXT("+") + Money(TimePay));
    if (Treatment) AddPair(TEXT("피폭 치료비"), TEXT("-") + Money(Treatment), FLinearColor(.75f, .22f, .16f));
    AddPair(TEXT("지급액"), Money(Total) + (bRecord ? TEXT("   최고 기록") : TEXT("")), Amber, 13.f);
    if (!bRecord) AddPair(TEXT("최고 기록"), Money(Profile.BestPay), PaperSoft);

    Add(SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 5.f, 0.f)[MenuRow(TEXT("다음 의뢰"), [this]{ Restart(); })]
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(5.f, 0.f, 0.f, 0.f)[MenuRow(TEXT("메인 메뉴로"), [this]{ Travel(MainMenuLevel); })], 26.f);

    ResultWidget = MakeWindow(Sheet, 430.f, FMargin(40.f, 32.f), .86f);
    GEngine->GameViewport->AddViewportWidgetContent(ResultWidget.ToSharedRef(), 190);
    AirportAudio::Play(this, TEXT("ResultGood"), .7f);
    if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
    {
        Controller->SetIgnoreMoveInput(true);
        Controller->SetIgnoreLookInput(true);
    }
    FreeCursor(true);
}
