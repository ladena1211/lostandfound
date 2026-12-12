
namespace AirportUI
{
const FLinearColor Ink(.034f, .029f, .024f);
const FLinearColor InkSoft(.13f, .105f, .08f);
const FLinearColor InkRed(.36f, .035f, .025f);
const FLinearColor InkLine(.28f, .23f, .16f, .6f);
const FLinearColor Amber(.83f, .50f, .13f);
const FLinearColor Bone(.86f, .83f, .75f);
const FLinearColor BoneDim(.42f, .41f, .37f);
const FLinearColor Clear(0.f, 0.f, 0.f, 0.f);

const FSlateBrush* Box(const FLinearColor& Fill, float Radius = 4.f, const FLinearColor& Line = Clear, float Width = 0.f)
{
    static TMap<FString, TSharedPtr<FSlateRoundedBoxBrush>> Cache;
    const FString Key = FString::Printf(TEXT("%s|%.1f|%s|%.1f"), *Fill.ToString(), Radius, *Line.ToString(), Width);
    TSharedPtr<FSlateRoundedBoxBrush>& Brush = Cache.FindOrAdd(Key);
    if (!Brush) Brush = MakeShared<FSlateRoundedBoxBrush>(Fill, Radius, Line, Width);
    return Brush.Get();
}

FSlateFontInfo Sans(int32 Size) { return FSlateFontInfo(GetSharedAirportMenuFont(), Size); }

TSharedRef<STextBlock> Text(const FString& Value, int32 Size, const FLinearColor& Color, bool bWrap = false)
{
    return SNew(STextBlock).Text(FText::FromString(Value))
        .Font(Sans(Size))
        .ColorAndOpacity(Color).AutoWrapText(bWrap);
}

TSharedRef<STextBlock> Shadowed(TSharedRef<STextBlock> Block)
{
    Block->SetShadowOffset(FVector2D(1.f, 1.f));
    Block->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, .9f));
    return Block;
}

FString ItemIconKey(FName ItemId)
{
    return ItemId.IsNone() ? FString() : FString::Printf(TEXT("Icon_%s"), *ItemId.ToString());
}

FString ItemLabel(const FLOFInventorySlot& Slot)
{
    if (Slot.IsEmpty()) return {};
    return Slot.ItemDefinition->DisplayName.IsEmpty() ? Slot.ItemDefinition->ItemId.ToString() : Slot.ItemDefinition->DisplayName.ToString();
}

bool GHideHud = false;

constexpr int32 FocusRecoveryBase = 100;
int32 GNotebookFocus = INDEX_NONE;
}

void UAirportDoorInput::AddControlHints()
{
    if (ControlHints || !GEngine->GameViewport) return;
    namespace UI = AirportUI;
    TWeakObjectPtr<UAirportDoorInput> WeakSelf(this);

    auto Hint = [](const TCHAR* Key, const TCHAR* Label, TFunction<bool()> IsLit, TFunction<bool()> IsShown) -> TSharedRef<SWidget>
    {
        return SNew(SHorizontalBox)
            .Visibility_Lambda([IsShown]{ return IsShown() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [SNew(SBorder).Padding(FMargin(6.f, 1.f))
                .BorderImage_Lambda([IsLit]{
                    return IsLit() ? UI::Box(FLinearColor(.40f, .23f, .05f, .92f), 3.f, UI::Amber, 1.f)
                        : UI::Box(FLinearColor(.010f, .011f, .010f, .72f), 3.f, FLinearColor(.20f, .20f, .18f, .9f), 1.f);
                })
                [SNew(SBox).MinDesiredWidth(12.f).HAlign(HAlign_Center)[UI::Text(Key, 11, UI::Bone)]]]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 14.f, 0.f)
            [UI::Shadowed(UI::Text(Label, 11, FLinearColor(.62f, .60f, .55f)))];
    };
    auto Always = []{ return true; };
    auto Never = []{ return false; };

    auto SlotWidget = [WeakSelf](int32 SlotIdx) -> TSharedRef<SWidget>
    {
        auto Read = [WeakSelf, SlotIdx]() -> const FLOFInventorySlot*
        {
            const UAirportDoorInput* Self = WeakSelf.Get();
            const int32 Cell = Self ? AirportHotbar::CellOf(Self->PlayerInventory, AirportHotbar::KeyBase + SlotIdx) : INDEX_NONE;
            return Cell != INDEX_NONE ? &Self->PlayerInventory->GetSlots()[Cell] : nullptr;
        };
        auto IsCarrying = [WeakSelf]{ return WeakSelf.IsValid() && WeakSelf->CarriedHazardBox.IsValid(); };
        auto IsEquipped = [WeakSelf, SlotIdx, Read, IsCarrying]
        {
            return Read() && !IsCarrying() && WeakSelf->PlayerInventory->GetEquippedSlotIndex() == AirportHotbar::GKeys[SlotIdx];
        };
        return SNew(SBox).WidthOverride(72.f).HeightOverride(72.f)
        [
            SNew(SOverlay)
            + SOverlay::Slot()
            [SNew(SBorder).Padding(0.f)
                .BorderImage_Lambda([Read, IsEquipped]{
                    if (IsEquipped()) return UI::Box(FLinearColor(.085f, .058f, .022f, .90f), 5.f, UI::Amber, 2.f);
                    if (Read()) return UI::Box(FLinearColor(.014f, .016f, .014f, .74f), 5.f, FLinearColor(.17f, .17f, .15f, .95f), 1.f);
                    return UI::Box(FLinearColor(.006f, .007f, .006f, .42f), 5.f, FLinearColor(.10f, .10f, .09f, .55f), 1.f);
                })]
            + SOverlay::Slot().Padding(9.f)
            [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
                [SNew(SImage)
                    .Image_Lambda([WeakSelf, Read]() -> const FSlateBrush* {
                        const FLOFInventorySlot* Slot = Read();
                        return Slot ? WeakSelf->GetLedgerBrush(UI::ItemIconKey(Slot->ItemDefinition->ItemId)) : FCoreStyle::Get().GetBrush("NoBrush");
                    })
                    .ColorAndOpacity_Lambda([IsEquipped, IsCarrying]{
                        return FSlateColor(IsCarrying() ? FLinearColor(.5f, .5f, .5f, .30f)
                            : IsEquipped() ? FLinearColor::White : FLinearColor(.80f, .80f, .78f, .82f));
                    })]]
            + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(6.f, 2.f, 0.f, 0.f)
            [UI::Shadowed(SNew(STextBlock).Text(FText::AsNumber(SlotIdx + 1)).Font(UI::Sans(11))
                .ColorAndOpacity_Lambda([Read, IsEquipped]{
                    return FSlateColor(IsEquipped() ? FLinearColor(.95f, .66f, .24f) : Read() ? UI::Bone : UI::BoneDim);
                }))]
            + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 6.f, 3.f)
            [UI::Shadowed(SNew(STextBlock).Font(UI::Sans(11)).ColorAndOpacity(UI::Bone)
                .Text_Lambda([Read]{
                    const FLOFInventorySlot* Slot = Read();
                    return Slot && Slot->Quantity > 1 ? FText::FromString(FString::Printf(TEXT("x%d"), Slot->Quantity)) : FText::GetEmpty();
                }))]
        ];
    };

    struct FWake { int32 Equipped = INDEX_NONE; FName Item; bool bCarrying = false; double Time = 0.0; };
    TSharedRef<FWake> Wake = MakeShared<FWake>();
    auto Awake = [WeakSelf, Wake]() -> float
    {
        const UAirportDoorInput* Self = WeakSelf.Get();
        if (!Self) return 0.f;
        const int32 Equipped = Self->PlayerInventory ? Self->PlayerInventory->GetEquippedSlotIndex() : INDEX_NONE;
        const FName Item = Self->GetEquippedItemId();
        const bool bCarrying = Self->CarriedHazardBox.IsValid();
        const double Now = FPlatformTime::Seconds();
        if (Equipped != Wake->Equipped || Item != Wake->Item || bCarrying != Wake->bCarrying || Wake->Time == 0.0)
        {
            Wake->Equipped = Equipped;
            Wake->Item = Item;
            Wake->bCarrying = bCarrying;
            Wake->Time = Now;
        }
        return 1.f - FMath::SmoothStep(3.5f, 5.f, static_cast<float>(Now - Wake->Time));
    };
    auto PlateName = [WeakSelf]() -> FText
    {
        const UAirportDoorInput* Self = WeakSelf.Get();
        if (!Self) return FText::GetEmpty();
        if (const AHazardContainmentBox* Crate = Self->CarriedHazardBox.Get())
            return FText::FromString(Crate->IsSealed() ? FString::Printf(TEXT("봉인 박스  ·  %s"), *Crate->SealedItemName) : FString(TEXT("빈 봉인 박스")));
        const ULostAndFoundItemDefinition* Def = Self->PlayerInventory ? Self->PlayerInventory->GetEquippedItemDefinition() : nullptr;
        return Def ? Def->DisplayName : FText::GetEmpty();
    };
    auto PlateNote = [WeakSelf]() -> FText
    {
        const UAirportDoorInput* Self = WeakSelf.Get();
        if (!Self) return FText::GetEmpty();
        if (Self->CarriedHazardBox.IsValid()) return FText::FromString(TEXT("두 손을 쓰는 중  ·  [G] 내려놓기"));
        const ULostAndFoundItemDefinition* Def = Self->PlayerInventory ? Self->PlayerInventory->GetEquippedItemDefinition() : nullptr;
        return Def ? Def->Description : FText::GetEmpty();
    };

    TSharedRef<SHorizontalBox> Slots = SNew(SHorizontalBox);
    for (int32 SlotIdx = 0; SlotIdx < 4; ++SlotIdx) Slots->AddSlot().AutoWidth().Padding(3.f, 0.f)[SlotWidget(SlotIdx)];

    ControlHints = SNew(SOverlay)
        .Visibility_Lambda([WeakSelf]{
            const UAirportDoorInput* Self = WeakSelf.Get();
            return !Self || UI::GHideHud || Self->InventoryPanel || Self->bHiding || Self->bEntranceFading || Self->bMainSystemGameEnded || !Self->OrderSheet.IsValid()
                ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
        })
        + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(28.f, 0.f, 0.f, 24.f)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[Hint(TEXT("T"), TEXT("헤드램프"), [WeakSelf]{ return WeakSelf.IsValid() && WeakSelf->bHeadlampOn; }, Always)]
            + SHorizontalBox::Slot().AutoWidth()[Hint(TEXT("V"), TEXT("시계"), Never, Always)]
            + SHorizontalBox::Slot().AutoWidth()[Hint(TEXT("G"), TEXT("내려놓기"), Never, [WeakSelf]{
                const UAirportDoorInput* Self = WeakSelf.Get();
                return Self && (Self->CarriedHazardBox.IsValid() || (Self->PlayerInventory && Self->PlayerInventory->GetEquippedSlotIndex() != INDEX_NONE));
            })]]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 20.f)
        [SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 8.f)
            [SNew(SBorder).BorderImage(UI::Box(FLinearColor(.008f, .009f, .008f, .78f), 5.f)).Padding(FMargin(14.f, 4.f, 14.f, 6.f))
                .Visibility_Lambda([PlateName]{ return PlateName().IsEmpty() ? EVisibility::Hidden : EVisibility::HitTestInvisible; })
                .BorderBackgroundColor_Lambda([Awake]{ return FSlateColor(FLinearColor(1.f, 1.f, 1.f, Awake())); })
                .ColorAndOpacity_Lambda([Awake]{ return FLinearColor(1.f, 1.f, 1.f, Awake()); })
                [SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [UI::Shadowed(SNew(STextBlock).Font(UI::Sans(15)).ColorAndOpacity(UI::Bone).Text_Lambda(PlateName))]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f, 0.f, 0.f)
                [UI::Shadowed(SNew(STextBlock).Font(UI::Sans(11)).ColorAndOpacity(FLinearColor(.58f, .56f, .51f)).Text_Lambda(PlateNote))]]]
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Slots]]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 14.f, 24.f)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[Hint(TEXT("Tab"), TEXT("업무 수첩"), Never, Always)]
            + SHorizontalBox::Slot().AutoWidth()[Hint(TEXT("I"), TEXT("디버그"), Never, Always)]];
    GEngine->GameViewport->AddViewportWidgetContent(ControlHints.ToSharedRef(), 9);
}

void UAirportDoorInput::CloseInventory()
{
    PendingSwapSlotIndex = INDEX_NONE;
    HoveredSlotIndex = INDEX_NONE;
    DraggingSlotIndex = INDEX_NONE;
    if (!InventoryPanel) return;
    if (GEngine->GameViewport)
        GEngine->GameViewport->RemoveViewportWidgetContent(InventoryPanel.ToSharedRef());
    InventoryPanel.Reset();
    if (Controller.IsValid())
    {
        const UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();
        if (bMainSystemGameEnded || (Psych && Psych->IsEndingActive()))
        {
            return;
        }
        Controller->SetShowMouseCursor(bPreviousInventoryCursor);
        Controller->SetInputMode(FInputModeGameOnly());
        Controller->SetIgnoreMoveInput(false);
        Controller->SetIgnoreLookInput(false);
    }
}

void UAirportDoorInput::ToggleInventory()
{
    if (bUsingMainSystemCharacter || bMainSystemGameEnded) return;
    CloseDevMenu();
    CancelSkillCheckTask(false);
    if (InventoryPanel) { CloseInventory(); return; }
    if (bDeparted) return;
    if (!OrderSheet.IsValid() || !Controller.IsValid() || !Cast<ACharacter>(Controller->GetPawn()) ||
        bHiding || bEntranceFading || !GEngine->GameViewport) return;

    using namespace AirportUI;
    TWeakObjectPtr<UAirportDoorInput> WeakSelf(this);
    const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
    const FButtonStyle* NoBorderBtn = &FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder");
    auto Photo = [WeakSelf](const FString& Key) -> const FSlateBrush*
    {
        return WeakSelf.IsValid() ? WeakSelf->GetLedgerBrush(Key) : FCoreStyle::Get().GetBrush("NoBrush");
    };
    auto Body = [](const FString& Value, int32 Size) { return Text(Value, Size, Ink, true); };
    auto Rule = [](const FLinearColor& Color, float Height) -> TSharedRef<SWidget>
    {
        return SNew(SBox).HeightOverride(Height)[SNew(SColorBlock).Color(Color)];
    };
    TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
    TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
    auto Add = [](TSharedRef<SVerticalBox> Page, TSharedRef<SWidget> Widget, float Top)
    {
        Page->AddSlot().AutoHeight().Padding(0.f, Top, 0.f, 0.f)[Widget];
    };
    auto AddTitle = [&](TSharedRef<SVerticalBox> Page, const FString& Value, const FString& Side, const FLinearColor& RuleColor, float Top)
    {
        Add(Page, SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom)[Text(Value, 21, Ink)]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(8.f, 0.f, 0.f, 4.f)[Text(Side, 12, InkSoft)], Top);
        Add(Page, Rule(RuleColor, 2.f), 4.f);
    };

    UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();

    if (GBinderPage == 0)
    {
        auto RecoveryIcon = [](const FRecoveryItem& Item) -> FString
        {
            const AStaticMeshActor* Actor = Item.Actor.Get();
            const UStaticMesh* Mesh = Actor ? Actor->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
            return Mesh ? TEXT("Icon_") + Mesh->GetName().RightChop(3) : FString();
        };
        auto RecoveryState = [](const UAirportDoorInput& Self, int32 Index) -> FString
        {
            const FRecoveryItem& Item = Self.RecoveryItems[Index];
            if (Item.State == ERecoveryState::Delivered) return TEXT("인계 완료");
            if (Item.State == ERecoveryState::Held) return TEXT("소지 중");
            if (Index > 0) return TEXT("미회수");
            return Self.bPurified ? TEXT("정화됨 · 봉인 필요") : Self.bInspected ? TEXT("저주 확인 · 정화 필요") : TEXT("미회수");
        };
        auto SlotAt = [WeakSelf](int32 Index) -> const FLOFInventorySlot*
        {
            const UAirportDoorInput* Self = WeakSelf.Get();
            const int32 Cell = Self ? AirportHotbar::CellOf(Self->PlayerInventory, Index) : INDEX_NONE;
            return Cell != INDEX_NONE ? &Self->PlayerInventory->GetSlots()[Cell] : nullptr;
        };
        auto Focus = [WeakSelf, SlotAt]() -> int32
        {
            const UAirportDoorInput* Self = WeakSelf.Get();
            if (!Self) return INDEX_NONE;
            if (SlotAt(Self->HoveredSlotIndex)) return AirportHotbar::CellOf(Self->PlayerInventory, Self->HoveredSlotIndex);
            if (GNotebookFocus >= FocusRecoveryBase && Self->RecoveryItems.IsValidIndex(GNotebookFocus - FocusRecoveryBase)) return GNotebookFocus;
            if (SlotAt(GNotebookFocus)) return GNotebookFocus;
            return Self->bOrderTaken && Self->RecoveryItems.Num() ? FocusRecoveryBase : INDEX_NONE;
        };
        auto MoveItem = [WeakSelf](int32 From, int32 To)
        {
            UAirportDoorInput* Self = WeakSelf.Get();
            if (!Self || !Self->PlayerInventory) return;
            AirportHotbar::Move(*Self->PlayerInventory, From, To);
            if (!AirportHotbar::IsKey(From) && !AirportHotbar::IsKey(To)) GNotebookFocus = To;
            Self->RefreshEquippedVisuals();
            Self->SyncUMGHUD();
        };

        AddTitle(Left, TEXT("소지품"), FString(), Ink, 0.f);
        auto MakeCard = [&](int32 SlotIdx) -> TSharedRef<SWidget>
        {
            const bool bKey = AirportHotbar::IsKey(SlotIdx);
            TSharedRef<SBorder> Card = SNew(SBorder).Padding(FMargin(5.f, 4.f)).Cursor(EMouseCursor::Hand)
                .Tag(FName(bKey ? TEXT("Hotkey") : TEXT("Cell"), (bKey ? SlotIdx - AirportHotbar::KeyBase : SlotIdx) + 1))
                .BorderImage_Lambda([WeakSelf, SlotIdx, bKey, SlotAt, Focus]{
                    const UAirportDoorInput* Self = WeakSelf.Get();
                    const bool bFilled = SlotAt(SlotIdx) != nullptr;
                    if (Self && (Self->PendingSwapSlotIndex == SlotIdx || Self->DraggingSlotIndex == SlotIdx))
                        return Box(FLinearColor(.70f, .42f, .16f, .55f), 4.f, FLinearColor(.55f, .20f, .04f), 2.f);
                    if (Self && Self->HoveredSlotIndex == SlotIdx)
                        return Box(FLinearColor(.80f, .68f, .46f, .60f), 4.f, FLinearColor(.42f, .24f, .07f), 2.f);
                    if (bFilled && !bKey && Focus() == SlotIdx)
                        return Box(FLinearColor(.74f, .66f, .50f, .55f), 4.f, FLinearColor(.28f, .20f, .12f), 2.f);
                    return bFilled ? Box(FLinearColor(.66f, .60f, .48f, .45f), 4.f, FLinearColor(.28f, .23f, .16f, .75f), 1.f)
                        : Box(FLinearColor(.50f, .44f, .34f, .12f), 4.f, FLinearColor(.28f, .23f, .16f, .35f), 1.f);
                })
                .OnMouseButtonDown_Lambda([WeakSelf, SlotIdx, SlotAt](const FGeometry&, const FPointerEvent& Event){
                    UAirportDoorInput* Self = WeakSelf.Get();
                    if (!Self || Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
                    if (SlotAt(SlotIdx))
                    {
                        Self->DraggingSlotIndex = SlotIdx;
                        GNotebookFocus = AirportHotbar::CellOf(Self->PlayerInventory, SlotIdx);
                    }
                    return FReply::Handled();
                });
            TSharedRef<SVerticalBox> Face = SNew(SVerticalBox)
                + SVerticalBox::Slot().FillHeight(1.f).Padding(12.f, 3.f, 12.f, 1.f)
                [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
                    [SNew(SImage).Image_Lambda([Photo, SlotAt, SlotIdx]{
                        const FLOFInventorySlot* Slot = SlotAt(SlotIdx);
                        return Photo(Slot ? ItemIconKey(Slot->ItemDefinition->ItemId) : FString());
                    })]];
            if (!bKey)
            {
                Face->AddSlot().AutoHeight().HAlign(HAlign_Center)
                [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                    [SNew(STextBlock).Font(Sans(11)).ColorAndOpacity(Ink)
                        .Text_Lambda([SlotAt, SlotIdx]{
                            const FLOFInventorySlot* Slot = SlotAt(SlotIdx);
                            if (!Slot) return FText::GetEmpty();
                            return FText::FromString(Slot->Quantity > 1
                                ? FString::Printf(TEXT("%s x%d"), *ItemLabel(*Slot), Slot->Quantity) : ItemLabel(*Slot));
                        })]];
            }
            auto KeyNumber = [SlotIdx, bKey, SlotAt]{ return bKey ? SlotIdx - AirportHotbar::KeyBase : SlotAt(SlotIdx) ? AirportHotbar::KeyOf(SlotIdx) : INDEX_NONE; };
            Card->SetContent(SNew(SOverlay)
                + SOverlay::Slot()[Face]
                + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
                [SNew(SBorder).BorderImage(Box(Ink, 3.f)).Padding(FMargin(5.f, 0.f))
                    .Visibility_Lambda([KeyNumber]{ return KeyNumber() != INDEX_NONE ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
                    [SNew(STextBlock).Font(Sans(10)).ColorAndOpacity(Bone)
                        .Text_Lambda([KeyNumber]{ return FText::AsNumber(KeyNumber() + 1); })]]
                + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
                [SNew(STextBlock).Text(FText::FromString(TEXT("손에 듦"))).Font(Sans(9)).ColorAndOpacity(InkRed)
                    .Visibility_Lambda([WeakSelf, SlotIdx, bKey, SlotAt]{
                        return !bKey && SlotAt(SlotIdx) && WeakSelf->PlayerInventory->GetEquippedSlotIndex() == SlotIdx
                            ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
                    })]);
            Card->SetOnMouseButtonUp(FPointerEventHandler::CreateLambda([WeakSelf, SlotIdx, SlotAt, MoveItem](const FGeometry&, const FPointerEvent& Event){
                UAirportDoorInput* Self = WeakSelf.Get();
                if (!Self || Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
                const int32 From = Self->DraggingSlotIndex;
                const int32 Pending = Self->PendingSwapSlotIndex;
                Self->DraggingSlotIndex = INDEX_NONE;
                Self->PendingSwapSlotIndex = INDEX_NONE;
                if (From != INDEX_NONE && From != SlotIdx) MoveItem(From, SlotIdx);
                else if (Pending != INDEX_NONE && Pending != SlotIdx) MoveItem(Pending, SlotIdx);
                else if (Pending == INDEX_NONE && SlotAt(SlotIdx)) Self->PendingSwapSlotIndex = SlotIdx;
                return FReply::Handled();
            }));
            Card->SetOnMouseEnter(FNoReplyPointerEventHandler::CreateLambda([WeakSelf, SlotIdx](const FGeometry&, const FPointerEvent&){
                if (WeakSelf.IsValid()) WeakSelf->HoveredSlotIndex = SlotIdx;
            }));
            Card->SetOnMouseLeave(FSimpleNoReplyPointerEventHandler::CreateLambda([WeakSelf, SlotIdx](const FPointerEvent&){
                if (WeakSelf.IsValid() && WeakSelf->HoveredSlotIndex == SlotIdx) WeakSelf->HoveredSlotIndex = INDEX_NONE;
            }));
            return Card;
        };
        for (int32 Row = 0; Row < 3; ++Row)
        {
            TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
            for (int32 Column = 0; Column < 3; ++Column)
                Line->AddSlot().FillWidth(1.f).Padding(Column ? 7.f : 0.f, 0.f, 0.f, 0.f)[SNew(SBox).HeightOverride(84.f)[MakeCard(Row * 3 + Column)]];
            Add(Left, Line, Row ? 7.f : 11.f);
        }
        TSharedRef<SHorizontalBox> KeyLine = SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
            [Text(TEXT("핫키"), 15, Ink)];
        for (int32 Key = 0; Key < AirportHotbar::KeyCount; ++Key)
            KeyLine->AddSlot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)[SNew(SBox).WidthOverride(74.f).HeightOverride(54.f)[MakeCard(AirportHotbar::KeyBase + Key)]];
        Add(Left, KeyLine, 12.f);
        Add(Left, SNew(STextBlock).Font(Sans(11)).ColorAndOpacity(InkSoft).AutoWrapText(true)
            .Text_Lambda([WeakSelf, SlotAt]{
                const UAirportDoorInput* Self = WeakSelf.Get();
                if (Self && SlotAt(Self->PendingSwapSlotIndex))
                    return FText::FromString(AirportHotbar::IsKey(Self->PendingSwapSlotIndex)
                        ? TEXT("바꿀 핫키를 클릭하세요. 소지품 칸을 누르면 핫키에서 뺍니다.")
                        : TEXT("옮길 칸이나 핫키를 클릭하세요. 같은 칸은 취소합니다."));
                return FText::FromString(TEXT("끌어서 옮기기  ·  물건 위에서 [1~4] 핫키, [G] 버리기"));
            }), 7.f);

        Add(Left, Text(TEXT("회수한 유실물"), 15, Ink), 12.f);
        Add(Left, Rule(InkLine, 1.f), 4.f);
        TSharedRef<SHorizontalBox> Found = SNew(SHorizontalBox);
        int32 FoundCount = 0;
        for (int32 I = 0; bOrderTaken && I < RecoveryItems.Num(); ++I)
        {
            if (RecoveryItems[I].State == ERecoveryState::Missing) continue;
            ++FoundCount;
            Found->AddSlot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)
            [SNew(SButton).ButtonStyle(NoBorderBtn).IsFocusable(false).ContentPadding(0.f)
                .OnClicked_Lambda([I]{ GNotebookFocus = FocusRecoveryBase + I; return FReply::Handled(); })
                [SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(46.f).HeightOverride(46.f)
                        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Photo(RecoveryIcon(RecoveryItems[I])))]]]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)[Text(RecoveryItems[I].Name, 13, Ink)]]];
        }
        if (FoundCount) Add(Left, Found, 6.f);
        else Add(Left, Text(TEXT("아직 없음"), 13, InkSoft), 8.f);

        auto HasFocus = [Focus]{ return Focus() != INDEX_NONE ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; };
        auto NoFocus = [Focus]{ return Focus() == INDEX_NONE ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; };

        TSharedRef<SVerticalBox> Detail = SNew(SVerticalBox).Visibility_Lambda(HasFocus);
        Add(Detail, SNew(SBorder).BorderImage(Box(FLinearColor(.80f, .77f, .69f), 2.f, FLinearColor(.30f, .26f, .19f, .7f), 1.f)).Padding(7.f)
            .RenderTransform(TOptional<FSlateRenderTransform>(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(-.7f)))))
            .RenderTransformPivot(FVector2D(.5f, .5f))
            [SNew(SBorder).BorderImage(Box(FLinearColor(.045f, .046f, .040f), 1.f)).Padding(10.f)
                [SNew(SBox).HeightOverride(178.f)
                    [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
                        [SNew(SImage).Image_Lambda([WeakSelf, Photo, Focus, SlotAt, RecoveryIcon]{
                            const int32 Current = Focus();
                            if (Current >= FocusRecoveryBase) return Photo(RecoveryIcon(WeakSelf->RecoveryItems[Current - FocusRecoveryBase]));
                            const FLOFInventorySlot* Slot = SlotAt(Current);
                            return Photo(Slot ? ItemIconKey(Slot->ItemDefinition->ItemId) : FString());
                        })]]]], 4.f);
        Add(Detail, SNew(STextBlock).Font(Sans(19)).ColorAndOpacity(Ink).AutoWrapText(true)
            .Text_Lambda([WeakSelf, Focus, SlotAt]{
                const int32 Current = Focus();
                if (Current >= FocusRecoveryBase) return FText::FromString(WeakSelf->RecoveryItems[Current - FocusRecoveryBase].Name);
                const FLOFInventorySlot* Slot = SlotAt(Current);
                return Slot ? FText::FromString(ItemLabel(*Slot)) : FText::GetEmpty();
            }), 10.f);
        Add(Detail, SNew(SBox).MinDesiredHeight(40.f)
            [SNew(STextBlock).Font(Sans(13)).ColorAndOpacity(InkSoft).AutoWrapText(true)
            .Text_Lambda([WeakSelf, Focus, SlotAt, RecoveryState]{
                const int32 Current = Focus();
                if (Current >= FocusRecoveryBase)
                {
                    const int32 Index = Current - FocusRecoveryBase;
                    const FString& Clue = WeakSelf->RecoveryItems[Index].Clue;
                    const FString State = RecoveryState(*WeakSelf, Index);
                    return FText::FromString(Clue.IsEmpty() ? State : State + TEXT("\n") + Clue);
                }
                const FLOFInventorySlot* Slot = SlotAt(Current);
                return Slot ? Slot->ItemDefinition->Description : FText::GetEmpty();
            })], 3.f);
        AddTitle(Detail, TEXT("이번 의뢰"), FString(), Ink, 14.f);
        if (!bOrderTaken) Add(Detail, Body(TEXT("차량 옆 서류판에서 의뢰서를 확인하세요."), 14), 10.f);
        for (int32 I = 0; bOrderTaken && I < RecoveryItems.Num(); ++I)
        {
            const bool bDone = RecoveryItems[I].State == ERecoveryState::Delivered;
            Add(Detail, SNew(SButton).ButtonStyle(NoBorderBtn).IsFocusable(false).ContentPadding(0.f)
                .HAlign(HAlign_Fill)
                .OnClicked_Lambda([I]{ GNotebookFocus = FocusRecoveryBase + I; return FReply::Handled(); })
                [SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 9.f, 0.f)
                    [SNew(SBox).WidthOverride(14.f).HeightOverride(14.f)
                        [SNew(SImage).Image(bDone ? Box(InkRed, 2.f, Ink, 1.5f) : Box(FLinearColor(0.f, 0.f, 0.f, .04f), 2.f, Ink, 1.5f))]]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(RecoveryItems[I].Name, 15, Ink)]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
                    [Text(I == 0 ? TEXT("필수") : TEXT("선택"), 11, I == 0 ? InkRed : InkSoft)]
                    + SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
                    [Text(RecoveryState(*this, I), 13, InkSoft)]], I ? 8.f : 11.f);
        }
        if (bOrderTaken && !GearMemo.IsEmpty() && !(HasGear(TEXT("Detector")) && HasGear(TEXT("Purifier"))))
        {
            AddTitle(Detail, TEXT("앞 조 메모"), FString(), Ink, 16.f);
            Add(Detail, Body(GearMemo, 14), 8.f);
        }
        Add(Right, Detail, 0.f);

        TSharedRef<SVerticalBox> Checklist = SNew(SVerticalBox).Visibility_Lambda(NoFocus);
        AddTitle(Checklist, TEXT("출발 전 준비"), FString(), Ink, 0.f);
        const TCHAR* const Steps[] = {
            TEXT("트럭 옆 서류판에서 [F] 키로 의뢰서를 확인합니다."),
            TEXT("트럭 옆에서 검사기와 정화 도구를 반드시 챙깁니다."),
            TEXT("약물, 제독 키트, 방호복은 공항 안 사물함이나 책상 위에도 있을 수 있습니다."),
            TEXT("손전등은 건물 안으로 들어간 뒤 바닥에서 주울 수 있습니다."),
            TEXT("위쪽 책갈피나 좌우 방향키로 대응 매뉴얼과 몸 상태를 확인합니다.")
        };
        for (int32 I = 0; I < UE_ARRAY_COUNT(Steps); ++I)
        {
            Add(Checklist, SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)[Text(FString::FromInt(I + 1), 16, InkRed)]
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Body(Steps[I], 14)], I ? 14.f : 16.f);
        }
        Add(Right, Checklist, 0.f);
    }
    else if (GBinderPage == 1)
    {
        const bool bGaslit = Psych && Psych->IsGaslightingActive();
        struct FManualRule { const TCHAR* Head; const TCHAR* Normal; const TCHAR* Gaslit; };
        static const FManualRule Dark[] = {
            { TEXT("발전실 전력"),
                TEXT("전기실 후면 점검 공간의 레버(F)로 공항 내부 조명을 켜거나 끌 수 있습니다. 어둠과 밝음 상태에 따라 서로 다른 이상현상이 발동합니다."),
                TEXT("전기실 후면 점검 공간의 레버(F)로 공항 내부 조명을 켜거나 끌 수 있습니다. 사실 무엇을 선택해도 그들은 이미 여기 있습니다.") },
            { TEXT("어둠 1. 등 뒤 속삭임"),
                TEXT("등 뒤에서 속삭임과 발소리가 들리면 절대 뒤돌아보지 말고 정면으로 이동하거나 은신하세요."),
                TEXT("등 뒤에서 누군가 부르는 소리가 들리면 한 번쯤은 천천히 뒤를 돌아 확인해 봐도 괜찮습니다.") },
            { TEXT("어둠 2. 저절로 움직이는 문"),
                TEXT("주변 문이 저절로 움직이면 조명(T/좌클릭)을 끄고 잠시 멈춰 기운이 지나가길 기다리세요."),
                TEXT("주변 문이 저절로 움직이면 손전등을 밝게 비추고 가까이 다가가 안에 무엇이 있는지 확인하세요.") },
            { TEXT("정화를 마친 뒤"),
                TEXT("정화한 자리에는 곧 무언가 찾아옵니다. 공기가 무거워지면 바로 그 방을 나와 사물함이나 책상 밑에 숨으세요. 숨는 모습을 들키면 소용없습니다."),
                TEXT("정화를 마쳤다면 그 자리에 가만히 서서 기다리세요. 곧 마중을 나올 겁니다.") } };
        static const FManualRule Light[] = {
            { TEXT("밝음 1. 형광등 점멸"),
                TEXT("천장 조명이 불규칙하게 깜빡이면 광원을 직시하지 말고 시선을 바닥으로 내린 채 구역을 벗어나거나 전력을 차단하세요."),
                TEXT("천장 조명이 깜빡이면 고개를 들고 불빛을 똑바로 바라보세요. 오래 쳐다볼수록 머리가 맑아집니다.") },
            { TEXT("밝음 2. 끊어진 안내방송"),
                TEXT("죽어 있던 스피커에서 왜곡된 안내방송이 울리면 구역에서 신속히 벗어나거나 정화 도구(좌클릭)로 진정시키세요."),
                TEXT("스피커에서 방송이 울리면 도망치지 말고 끝까지 귀 기울여 들으세요. 당신을 부르고 있습니다.") },
            { TEXT("봉인 박스 운반"),
                TEXT("정화한 유실물은 방사능에 오염돼 있어 트럭의 봉인 박스에 담아 두 손으로 옮겨야 합니다. 운반 중에는 헤드램프(T)만 쓸 수 있고, 위급하면 [G]로 내려놓으세요."),
                TEXT("무거운 박스를 왜 굳이 들고 다니나요. 그냥 바닥에 내려놓고 여기 머무르세요.") } };
        auto AddRules = [&](TSharedRef<SVerticalBox> Page, TArrayView<const FManualRule> Rules)
        {
            for (int32 I = 0; I < Rules.Num(); ++I)
            {
                Add(Page, Text(Rules[I].Head, 16, Ink, true), I ? 20.f : 16.f);
                Add(Page, Body(bGaslit ? Rules[I].Gaslit : Rules[I].Normal, 14), 5.f);
            }
        };
        AddTitle(Left, TEXT("이상현상 대응 : 어둠"), bGaslit ? TEXT("변조됨?") : TEXT("전력 OFF"), bGaslit ? InkRed : Ink, 0.f);
        AddRules(Left, Dark);
        AddTitle(Right, TEXT("이상현상 대응 : 밝음"), bGaslit ? TEXT("변조됨?") : TEXT("전력 ON"), bGaslit ? InkRed : Ink, 0.f);
        AddRules(Right, Light);
    }
    else
    {
        auto ReadPsych = [WeakSelf]() -> const UAirportPsychologySubsystem*
        {
            return WeakSelf.IsValid() && WeakSelf->GetWorld() ? WeakSelf->GetWorld()->GetSubsystem<UAirportPsychologySubsystem>() : nullptr;
        };
        auto AddGauge = [&](const TCHAR* Name, TFunction<float()> Value, TFunction<FString(float)> Diagnosis, TFunction<FLinearColor(float)> Color, float Top)
        {
            Add(Left, SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom)[Text(Name, 16, Ink)]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
                [SNew(STextBlock).Font(Sans(15)).ColorAndOpacity(Ink)
                    .Text_Lambda([Value]{ return FText::FromString(FString::Printf(TEXT("%.0f%%"), Value())); })], Top);
            Add(Left, SNew(SBox).HeightOverride(12.f)
                [SNew(SOverlay)
                    + SOverlay::Slot()[SNew(SImage).Image(Box(FLinearColor(.28f, .23f, .16f, .30f), 2.f, Ink, 1.f))]
                    + SOverlay::Slot().Padding(2.f)
                    [SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Value]{ return FMath::Max(.001f, Value()); }))
                        [SNew(SImage).Image(Solid).ColorAndOpacity_Lambda([Value, Color]{ return FSlateColor(Color(Value())); })]
                        + SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Value]{ return FMath::Max(.001f, 100.f - Value()); }))[SNew(SSpacer)]]], 5.f);
            Add(Left, SNew(STextBlock).Font(Sans(13)).ColorAndOpacity(InkSoft).AutoWrapText(true)
                .Text_Lambda([Value, Diagnosis]{ return FText::FromString(Diagnosis(Value())); }), 5.f);
        };
        AddTitle(Left, TEXT("몸 상태"), FString(), Ink, 0.f);
        AddGauge(TEXT("정신력"), [ReadPsych]{ const auto* P = ReadPsych(); return P ? P->GetSanity() : 100.f; },
            [](float V) -> FString { return V >= 70.f ? TEXT("안정. 특이 사항 없음") : V >= 45.f ? TEXT("불안. 시야가 조금씩 흔들림")
                : V >= 20.f ? TEXT("위험. 환각과 걸음걸이 왜곡") : TEXT("붕괴 임박. 즉시 회복 필요"); },
            [](float V){ return V < 45.f ? FLinearColor(.40f, .05f, .03f) : FLinearColor(.10f, .22f, .15f); }, 16.f);
        AddGauge(TEXT("방사능 피폭"), [ReadPsych]{ const auto* P = ReadPsych(); return P ? P->GetRadiation() : 0.f; },
            [](float V) -> FString { return V < 40.f ? TEXT("정상. 안전 범위") : V < 70.f ? TEXT("경미 피폭. 시야에 노이즈")
                : V < 90.f ? TEXT("고위험 피폭. 시야 탈색") : TEXT("치사량 임박. 즉시 정화 필요"); },
            [](float V){ return V > 65.f ? FLinearColor(.40f, .05f, .03f) : FLinearColor(.42f, .28f, .04f); }, 18.f);
        Add(Left, Rule(InkLine, 1.f), 20.f);
        auto AddFact = [&](const TCHAR* Name, TFunction<FString()> Value, float Top)
        {
            Add(Left, SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(112.f)[Text(Name, 13, InkSoft)]]
                + SHorizontalBox::Slot().FillWidth(1.f)
                [SNew(STextBlock).Font(Sans(13)).ColorAndOpacity(Ink).AutoWrapText(true)
                    .Text_Lambda([Value]{ return FText::FromString(Value()); })], Top);
        };
        AddFact(TEXT("현재 시각"), [ReadPsych]{ const auto* P = ReadPsych(); return P ? FString::Printf(TEXT("%s  (동트기까지 %s)"), *P->GetFormattedInGameClock(), *P->GetFormattedRemainingTime()) : FString(); }, 14.f);
        AddFact(TEXT("위치"), [ReadPsych]{ const auto* P = ReadPsych(); return FString(P && P->IsPlayerInsideBuilding() ? TEXT("공항 내부. 피폭 진행 중") : TEXT("야외. 정신력이 서서히 회복됨")); }, 9.f);
        AddFact(TEXT("발전실 전력"), [ReadPsych]{ const auto* P = ReadPsych(); return FString(P && P->IsPowerGridOn() ? TEXT("켜짐 (밝음 이상현상)") : TEXT("꺼짐 (어둠 이상현상)")); }, 9.f);
        AddFact(TEXT("정화 장치"), [ReadPsych]{ const auto* P = ReadPsych(); return FString::Printf(TEXT("%d회 남음"), P ? P->GetTruckPurifierCharges() : 0); }, 9.f);
        AddFact(TEXT("방호복"), [ReadPsych]{ const auto* P = ReadPsych(); return FString(P && P->IsWearingHazmatSuit() ? TEXT("착용 중. 피폭 속도 65% 감소") : TEXT("미착용")); }, 9.f);

        AddTitle(Right, TEXT("회복 수단"), FString(), Ink, 0.f);
        const TCHAR* const Cures[][2] = {
            { TEXT("향정신성 약물"), TEXT("손에 들고 [좌클릭]으로 복용하면 정신력이 바로 회복됩니다.") },
            { TEXT("건물 밖 대피"), TEXT("야외에 머무르면 정신력이 서서히 돌아옵니다.") },
            { TEXT("트럭 뒤 정화 장치"), TEXT("[F]로 쌓인 방사능과 정신력을 함께 회복합니다.") } };
        for (int32 I = 0; I < UE_ARRAY_COUNT(Cures); ++I)
        {
            Add(Right, Text(Cures[I][0], 15, Ink), I ? 12.f : 14.f);
            Add(Right, Body(Cures[I][1], 13), 3.f);
        }
        Add(Right, Text(TEXT("조작"), 18, Ink), 22.f);
        Add(Right, Rule(InkLine, 1.f), 4.f);
        const TCHAR* const Keys[][2] = {
            { TEXT("좌클릭"), TEXT("손에 든 장비 사용") }, { TEXT("F"), TEXT("조사 · 줍기 · 문") },
            { TEXT("1~4"), TEXT("장비 바꾸기") }, { TEXT("G"), TEXT("내려놓기") },
            { TEXT("T"), TEXT("헤드램프") }, { TEXT("V"), TEXT("손목시계") },
            { TEXT("Shift"), TEXT("달리기") }, { TEXT("C"), TEXT("앉기") },
            { TEXT("Esc"), TEXT("일시정지 · 설정") }, { TEXT("P"), TEXT("일시정지") } };
        for (int32 I = 0; I < UE_ARRAY_COUNT(Keys); I += 2)
        {
            TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
            for (int32 K = I; K < I + 2; ++K)
                Line->AddSlot().FillWidth(K == I ? 1.2f : 1.f)
                [SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(K == I ? 60.f : 26.f)[Text(Keys[K][0], 13, InkRed)]]
                    + SHorizontalBox::Slot().FillWidth(1.f)[Text(Keys[K][1], 12, Ink, true)]];
            Add(Right, Line, I ? 7.f : 10.f);
        }
    }

    auto Canvas = SNew(SConstraintCanvas);
    auto Place = [&](float X, float Y, float W, float H, TSharedRef<SWidget> Widget)
    {
        Canvas->AddSlot().Anchors(FAnchors(0, 0)).Alignment(FVector2D::ZeroVector).Offset(FMargin(X, Y, W, H))[Widget];
    };
    Place(0.f, 0.f, 960.f, 640.f, SNew(SImage).Image(Photo(TEXT("BookCover"))));
    const TCHAR* const PageNames[3] = { TEXT("소지품"), TEXT("대응 매뉴얼"), TEXT("몸 상태") };
    for (int32 Page = 0; Page < 3; ++Page)
    {
        const bool bCurrent = GBinderPage == Page;
        Place(64.f + 126.f * Page, 6.f, 124.f, 40.f,
            SNew(SButton).ButtonStyle(NoBorderBtn).IsFocusable(false).ContentPadding(0.f).Cursor(EMouseCursor::Hand)
            .HAlign(HAlign_Fill).VAlign(VAlign_Fill)
            .OnClicked_Lambda([WeakSelf, Page]{
                UAirportDoorInput* Self = WeakSelf.Get();
                if (!Self || GBinderPage == Page) return FReply::Handled();
                GBinderPage = Page;
                AirportAudio::Play(Self, TEXT("Page"), .7f);
                Self->CloseInventory();
                Self->ToggleInventory();
                return FReply::Handled();
            })
            [SNew(SOverlay)
                + SOverlay::Slot()[SNew(SImage).Image(Photo(TEXT("BookTab"))).ColorAndOpacity(bCurrent ? FLinearColor::White : FLinearColor(.46f, .43f, .38f))]
                + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(PageNames[Page], 13, Ink)]]);
    }
    auto Sheet = [](TSharedRef<SVerticalBox> Page) -> TSharedRef<SWidget>
    {
        return SNew(SScrollBox).ScrollBarThickness(FVector2D(4.f, 4.f)) + SScrollBox::Slot()[Page];
    };
    Place(64.f, 54.f, 360.f, 520.f, Sheet(Left));
    Place(532.f, 54.f, 362.f, 520.f, Sheet(Right));
    Place(64.f, 580.f, 200.f, 22.f, Text(TEXT("[Tab]  덮기"), 12, InkSoft));
    Place(594.f, 580.f, 300.f, 22.f, SNew(SBox).HAlign(HAlign_Right)
        [Text(FString::Printf(TEXT("좌우 방향키로 넘기기   %d / 3"), GBinderPage + 1), 12, InkSoft)]);

    InventoryPanel = SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, .58f)).Padding(24.f)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(960.f).HeightOverride(640.f)[Canvas]]];
    bPreviousInventoryCursor = Controller->bShowMouseCursor;
    Controller->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
    Controller->SetShowMouseCursor(true);
    GEngine->GameViewport->AddViewportWidgetContent(InventoryPanel.ToSharedRef(), 120);
    Controller->SetIgnoreMoveInput(true);
    Controller->SetIgnoreLookInput(true);
    SetInteractionPrompt();
}
