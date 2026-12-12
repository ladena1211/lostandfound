#include "AirportDoor.h"
#include "AirportDoorInternal.h"
#include "AirportRunFlow.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "MainSystem/AirportPsychologySubsystem.h"
#include "MainSystem/HazardContainmentBox.h"
#include "MainSystem/LostAndFoundGameState.h"
#include "MainSystem/LostAndFoundInteractable.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

void UAirportDoorInput::StartSkillCheckTask(ESkillCheckTaskType TaskType, const FString& Label, int32 RecoveryIdx, AActor* TargetActor)
{
    if (TaskType == ESkillCheckTaskType::None || !Controller.IsValid()) return;
    CloseInventory();
    CloseDevMenu();

    ActiveSkillTask = TaskType;
    SkillTaskLabel = Label;
    SkillTaskRecoveryIndex = RecoveryIdx;
    SkillTaskTargetActor = TargetActor;
    SkillTaskProgress = 0.f;
    SkillTaskBaseRate = (TaskType == ESkillCheckTaskType::TogglePowerBreaker) ? 0.30f : 0.11f;
    SkillCheckCooldown = 1.15f;
    SkillCheckWarningTimer = 0.f;
    bSkillCheckSweepActive = false;
    SkillNeedlePos = 0.f;
    SkillFeedbackTimer = 0.f;
    SkillFeedbackText.Reset();

    if (const APawn* Pawn = Controller->GetPawn())
    {
        SkillStartLocation = Pawn->GetActorLocation();
    }
    EnsureSkillCheckOverlay();
}

void UAirportDoorInput::CancelSkillCheckTask(bool bNotifyCancel)
{
    if (ActiveSkillTask == ESkillCheckTaskType::None) return;
    ActiveSkillTask = ESkillCheckTaskType::None;
    SkillTaskRecoveryIndex = INDEX_NONE;
    SkillTaskTargetActor.Reset();
    bSkillCheckSweepActive = false;
    SkillCheckWarningTimer = 0.f;
    SkillTaskProgress = 0.f;
    RemoveSkillCheckOverlay();
    GetWorld()->GetSubsystem<UAirportPsychologySubsystem>()->GrantAnomalyGrace(4.0f);

    if (bNotifyCancel) AirportNotice::Show(this, -1, 2.0f, FColor(205, 197, 180), TEXT("손을 뗐다."));
}

void UAirportDoorInput::ShowSkillFeedback(const TCHAR* Text, const FLinearColor& Color, float Seconds, float ProgressChange)
{
    SkillTaskProgress = FMath::Clamp(SkillTaskProgress + ProgressChange, 0.f, 1.f);
    SkillFeedbackText = Text;
    SkillFeedbackColor = Color;
    SkillFeedbackTimer = Seconds;
}

void UAirportDoorInput::HandleSkillCheckInput()
{
    if (ActiveSkillTask == ESkillCheckTaskType::None) return;
    UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();

    if (!bSkillCheckSweepActive)
    {
        if (SkillCheckWarningTimer <= 0.f) return;
        SkillCheckWarningTimer = 0.f;
        SkillCheckCooldown = FMath::FRandRange(0.95f, 1.45f);
        ShowSkillFeedback(TEXT("너무 빨랐다"), FLinearColor(0.96f, 0.28f, 0.22f), 1.2f, -0.14f);
        Psych->NotifySkillCheckFeedback(false, false, SkillTaskLabel);
        return;
    }

    bSkillCheckSweepActive = false;
    const bool bGreat = SkillNeedlePos >= SkillZoneStart && SkillNeedlePos <= SkillZoneStart + SkillGreatWidth;
    const bool bGood = SkillNeedlePos >= SkillZoneStart && SkillNeedlePos <= SkillZoneStart + SkillZoneWidth;

    if (bGreat) ShowSkillFeedback(TEXT("정확하다"), FLinearColor(0.30f, 0.98f, 0.68f), 1.25f, 0.25f);
    else if (bGood) ShowSkillFeedback(TEXT("좋다"), FLinearColor(0.78f, 0.94f, 0.98f), 1.1f, 0.08f);
    else ShowSkillFeedback(TEXT("손이 미끄러졌다"), FLinearColor(0.98f, 0.26f, 0.20f), 1.35f, -0.18f);
    Psych->NotifySkillCheckFeedback(bGood, bGreat, SkillTaskLabel);

    SkillCheckCooldown = FMath::FRandRange(0.95f, 1.55f);
    if (SkillTaskProgress >= 1.f) CompleteSkillCheckTask();
}

void UAirportDoorInput::TickSkillCheckTask(float DeltaSeconds)
{
    if (ActiveSkillTask == ESkillCheckTaskType::None) return;
    UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();
    Psych->GrantAnomalyGrace(5.0f);

    if (const APawn* Pawn = Controller.IsValid() ? Controller->GetPawn() : nullptr)
    {
        const float MaxMoveDistance = ActiveSkillTask == ESkillCheckTaskType::DebugTest ? 260.f : 165.f;
        if (FVector::Dist(Pawn->GetActorLocation(), SkillStartLocation) > MaxMoveDistance)
        {
            CancelSkillCheckTask(true);
            return;
        }
    }

    SkillFeedbackTimer -= DeltaSeconds;
    SkillTaskProgress = FMath::Min(1.f, SkillTaskProgress + SkillTaskBaseRate * DeltaSeconds);

    if (bSkillCheckSweepActive)
    {
        SkillNeedlePos += SkillNeedleSpeed * DeltaSeconds;
        if (SkillNeedlePos < 1.f) return;
        bSkillCheckSweepActive = false;
        SkillCheckCooldown = FMath::FRandRange(0.95f, 1.45f);
        ShowSkillFeedback(TEXT("늦었다"), FLinearColor(0.98f, 0.26f, 0.20f), 1.35f, -0.18f);
        Psych->NotifySkillCheckFeedback(false, false, SkillTaskLabel);
        return;
    }

    if (SkillTaskProgress >= 1.f)
    {
        CompleteSkillCheckTask();
        return;
    }

    if (SkillCheckWarningTimer > 0.f)
    {
        SkillCheckWarningTimer -= DeltaSeconds;
        if (SkillCheckWarningTimer <= 0.f) StartSkillSweep(Psych->GetSanity());
        return;
    }

    if (SkillTaskProgress >= 0.88f) return;
    SkillCheckCooldown -= DeltaSeconds;
    if (SkillCheckCooldown > 0.f) return;

    SkillCheckWarningTimer = 0.55f;
    if (FieldSounds.IsValidIndex(0) && FieldSounds[0])
    {
        UGameplayStatics::PlaySound2D(this, FieldSounds[0], 0.75f, 1.75f);
    }
    else
    {
        UGameplayStatics::PlaySound2D(this, CachedLatchSound, 0.55f, 1.85f);
    }
}

void UAirportDoorInput::StartSkillSweep(float Sanity)
{
    bSkillCheckSweepActive = true;
    SkillNeedlePos = 0.f;
    SkillNeedleSpeed = FMath::GetMappedRangeValueClamped(FVector2D(100.f, 15.f), FVector2D(0.92f, 1.38f), Sanity);
    SkillZoneWidth = Sanity < 40.f ? 0.14f : 0.18f;
    SkillGreatWidth = 0.045f;
    SkillZoneStart = FMath::FRandRange(0.32f, 0.72f);
}

void UAirportDoorInput::CompleteSkillCheckTask()
{
    const ESkillCheckTaskType CompletedType = ActiveSkillTask;
    const int32 ItemIndex = SkillTaskRecoveryIndex;
    AActor* TargetActor = SkillTaskTargetActor.Get();
    UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();

    ActiveSkillTask = ESkillCheckTaskType::None;
    SkillTaskRecoveryIndex = INDEX_NONE;
    SkillTaskTargetActor.Reset();
    bSkillCheckSweepActive = false;
    SkillCheckWarningTimer = 0.f;
    RemoveSkillCheckOverlay();

    switch (CompletedType)
    {
    case ESkillCheckTaskType::PurifyItem:
        FinishPurifying(ItemIndex);
        Psych->GrantAnomalyGrace(6.0f);
        SpawnClothGhostNearPlayer(30.f);
        break;
    case ESkillCheckTaskType::SealHazardBox:
        FinishSealing(ItemIndex);
        break;
    case ESkillCheckTaskType::TogglePowerBreaker:
        if (TargetActor && Controller.IsValid() && Controller->GetPawn())
        {
            ILostAndFoundInteractable::Execute_Interact(TargetActor, Controller->GetPawn());
        }
        break;
    case ESkillCheckTaskType::DebugTest:
        Psych->NotifySkillCheckFeedback(true, true, SkillTaskLabel + TEXT(" 완료"));
        break;
    default:
        break;
    }
}

void UAirportDoorInput::FinishPurifying(int32 ItemIndex)
{
    if (!RecoveryItems.IsValidIndex(ItemIndex)) return;
    bPurified = true;
    PlayFieldAction(2, FLinearColor(.18f, .65f, 1.f));
    if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
    {
        GameState->NotifyItemPurified(RecoveryItems[ItemIndex].Actor.Get());
    }
}

void UAirportDoorInput::FinishSealing(int32 ItemIndex)
{
    if (!RecoveryItems.IsValidIndex(ItemIndex) || !CarriedHazardBox.IsValid() || CarriedHazardBox->IsSealed()) return;
    auto& Item = RecoveryItems[ItemIndex];
    if (Item.Actor.IsValid()) Item.Actor->SetActorHiddenInGame(true);
    CarriedHazardBox->SealItem(ItemIndex, Item.Name, Item.Actor.Get());
    Item.State = ERecoveryState::Held;
    PlayFieldAction(2, FLinearColor(.18f, .85f, .72f));
    SyncUMGHUD();
}

FText UAirportDoorInput::GetSkillPrompt() const
{
    if (SkillFeedbackTimer > 0.f) return FText::FromString(SkillFeedbackText);
    if (bSkillCheckSweepActive) return FText::FromString(TEXT("[ SPACE ]  구간 안에서 누르기"));
    if (SkillCheckWarningTimer > 0.f) return FText::FromString(TEXT("[ SPACE ]  준비"));
    return FText::FromString(TEXT("[F] 또는 이동  멈추기"));
}

FLinearColor UAirportDoorInput::GetSkillPromptColor() const
{
    if (SkillFeedbackTimer > 0.f) return SkillFeedbackColor;
    if (bSkillCheckSweepActive) return FLinearColor(0.98f, 0.88f, 0.35f);
    if (SkillCheckWarningTimer > 0.f) return FLinearColor(0.98f, 0.38f, 0.24f);
    return FLinearColor(0.68f, 0.72f, 0.68f);
}

void UAirportDoorInput::EnsureSkillCheckOverlay()
{
    if (SkillCheckOverlay || !GEngine->GameViewport) return;

    constexpr float BarWidth = 380.f;
    constexpr float BarHeight = 24.f;
    constexpr float NeedleWidth = 5.f;
    const TSharedRef<const FCompositeFont>& Font = GetSharedAirportMenuFont();
    const TWeakObjectPtr<UAirportDoorInput> WeakSelf(this);

    const auto Box = [](const FLinearColor& Color, const FMargin& Padding, TSharedRef<SWidget> Content)
    {
        return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Color).Padding(Padding)[Content];
    };

    const auto Marker = [&](const FLinearColor& Color, float Inset, TFunction<FVector2f(const UAirportDoorInput&)> GetRange)
    {
        return SNew(SBox)
            .Visibility_Lambda([WeakSelf]
            {
                return WeakSelf.IsValid() && WeakSelf->bSkillCheckSweepActive ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
            })
            .Padding_Lambda([WeakSelf, Inset, GetRange]
            {
                if (!WeakSelf.IsValid()) return FMargin(0.f);
                const FVector2f Range = GetRange(*WeakSelf);
                return FMargin(Range.X, Inset, FMath::Max(0.f, BarWidth - Range.Y), Inset);
            })
            [Box(Color, FMargin(), SNullWidget::NullWidget)];
    };

    const auto GoodZone = Marker(FLinearColor(0.75f, 0.78f, 0.74f, 0.65f), 2.f, [](const UAirportDoorInput& Self)
    {
        return FVector2f(Self.SkillZoneStart, Self.SkillZoneStart + Self.SkillZoneWidth) * BarWidth;
    });
    const auto GreatZone = Marker(FLinearColor(0.32f, 0.98f, 0.72f, 0.95f), 1.f, [](const UAirportDoorInput& Self)
    {
        return FVector2f(Self.SkillZoneStart, Self.SkillZoneStart + Self.SkillGreatWidth) * BarWidth;
    });
    const auto Needle = Marker(FLinearColor(0.98f, 0.22f, 0.16f), 0.f, [](const UAirportDoorInput& Self)
    {
        const float Left = FMath::Clamp(Self.SkillNeedlePos * BarWidth - NeedleWidth * 0.5f, 0.f, BarWidth - NeedleWidth);
        return FVector2f(Left, Left + NeedleWidth);
    });

    const auto Title = SNew(STextBlock)
        .Font(FSlateFontInfo(Font, 15))
        .ColorAndOpacity(FLinearColor(0.95f, 0.92f, 0.82f))
        .Text_Lambda([WeakSelf]
        {
            if (!WeakSelf.IsValid()) return FText::GetEmpty();
            return FText::FromString(FString::Printf(TEXT("%s   (%.0f%%)"), *WeakSelf->SkillTaskLabel, WeakSelf->SkillTaskProgress * 100.f));
        });
    const auto Progress = SNew(SProgressBar)
        .FillColorAndOpacity(FLinearColor(0.88f, 0.66f, 0.24f))
        .Percent_Lambda([WeakSelf]{ return WeakSelf.IsValid() ? WeakSelf->SkillTaskProgress : 0.f; });
    const auto Prompt = SNew(STextBlock)
        .Font(FSlateFontInfo(Font, 13))
        .ColorAndOpacity_Lambda([WeakSelf]{ return FSlateColor(WeakSelf.IsValid() ? WeakSelf->GetSkillPromptColor() : FLinearColor::White); })
        .Text_Lambda([WeakSelf]{ return WeakSelf.IsValid() ? WeakSelf->GetSkillPrompt() : FText::GetEmpty(); });

    const auto Bar = SNew(SOverlay)
        + SOverlay::Slot()[Box(FLinearColor(0.12f, 0.13f, 0.14f, 0.95f), FMargin(), SNullWidget::NullWidget)]
        + SOverlay::Slot()[GoodZone]
        + SOverlay::Slot()[GreatZone]
        + SOverlay::Slot()[Needle];

    const auto Rows = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 6)[Title]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[SNew(SBox).WidthOverride(BarWidth).HeightOverride(10.f)[Progress]]
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 4)[Prompt]
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBox).WidthOverride(BarWidth).HeightOverride(BarHeight)[Bar]];

    const auto Panel = Box(FLinearColor(0.04f, 0.05f, 0.05f, 0.92f), FMargin(18, 12), Rows);
    SkillCheckOverlay = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0, 0, 0, 164))
        [Box(FLinearColor(0.28f, 0.30f, 0.28f, 0.95f), FMargin(2), Panel)];
    GEngine->GameViewport->AddViewportWidgetContent(SkillCheckOverlay.ToSharedRef(), 40);
}

void UAirportDoorInput::RemoveSkillCheckOverlay()
{
    if (SkillCheckOverlay && GEngine->GameViewport)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(SkillCheckOverlay.ToSharedRef());
    }
    SkillCheckOverlay.Reset();
}
