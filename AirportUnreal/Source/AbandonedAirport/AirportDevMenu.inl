namespace AirportStalker { void Preview(UWorld* World); }

namespace AirportDev
{
struct FItem
{
    enum class EKind : uint8 { Button, Toggle, Slider };
    EKind Kind = EKind::Button;
    int32 Category = 0;
    FString Section, Label, Note;
    bool bCloseMenu = false;
    bool bDanger = false;
    TFunction<void()> Run;
    TFunction<bool()> IsOn;
    float Min = 0.f, Max = 1.f;
    TFunction<float()> Get;
    TFunction<void(float)> Set;
    TFunction<FString(float)> Format;
};

TArray<FString> GRecent;
FString GLastAction;
bool GNoClip = false;
bool GFastPlayer = false;

const FLinearColor Panel(.012f, .014f, .016f, .97f);
const FLinearColor Side(.020f, .023f, .026f, 1.f);
const FLinearColor Tile(.034f, .038f, .043f, 1.f);
const FLinearColor TileHover(.062f, .069f, .077f, 1.f);
const FLinearColor Line(.085f, .095f, .105f, 1.f);
const FLinearColor TextMain(.80f, .82f, .80f);
const FLinearColor TextDim(.36f, .39f, .40f);
const FLinearColor Accent(.78f, .47f, .12f);
const FLinearColor On(.16f, .52f, .30f);
const FLinearColor Danger(.62f, .13f, .09f);

const FButtonStyle* TileStyle(bool bDanger)
{
    auto Make = [](const FLinearColor& Edge)
    {
        FButtonStyle Style;
        Style.SetNormal(FSlateRoundedBoxBrush(Tile, 4.f, Edge, 1.f));
        Style.SetHovered(FSlateRoundedBoxBrush(TileHover, 4.f, Accent, 1.f));
        Style.SetPressed(FSlateRoundedBoxBrush(FLinearColor(.12f, .075f, .022f), 4.f, Accent, 1.f));
        Style.SetNormalPadding(FMargin(0.f));
        Style.SetPressedPadding(FMargin(0.f));
        return Style;
    };
    static const FButtonStyle Normal = Make(Line);
    static const FButtonStyle Red = Make(FLinearColor(.30f, .07f, .05f));
    return bDanger ? &Red : &Normal;
}
}

void UAirportDoorInput::ToggleDevMenu()
{
    if (bMainSystemGameEnded) return;
    if (DevMenuPanel)
    {
        CloseDevMenu();
        return;
    }
    if (!Controller.IsValid() || !GEngine->GameViewport) return;

    CloseInventory();
    CancelSkillCheckTask(false);

    bPreviousDevMenuCursor = Controller->bShowMouseCursor;
    Controller->SetShowMouseCursor(true);
    Controller->SetIgnoreMoveInput(true);
    Controller->SetIgnoreLookInput(true);
    Controller->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));

    RebuildDevMenu();
}

void UAirportDoorInput::CloseDevMenu()
{
    if (!DevMenuPanel) return;
    if (GEngine->GameViewport)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(DevMenuPanel.ToSharedRef());
    }
    DevMenuPanel.Reset();
    const UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>();
    if (Controller.IsValid() && !InventoryPanel && !bMainSystemGameEnded && (!Psych || !Psych->IsEndingActive()))
    {
        Controller->SetShowMouseCursor(bPreviousDevMenuCursor);
        Controller->SetIgnoreMoveInput(false);
        Controller->SetIgnoreLookInput(false);
        Controller->SetInputMode(FInputModeGameOnly());
    }
}

void UAirportDoorInput::RebuildDevMenu()
{
    if (!GEngine->GameViewport) return;
    if (DevMenuPanel)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(DevMenuPanel.ToSharedRef());
        DevMenuPanel.Reset();
    }

    namespace UI = AirportUI;
    namespace Dev = AirportDev;
    using EKind = Dev::FItem::EKind;
    TWeakObjectPtr<UAirportDoorInput> WeakSelf(this);

    TArray<FString> Categories;
    TSharedRef<TArray<Dev::FItem>> Items = MakeShared<TArray<Dev::FItem>>();
    FString CurrentSection;
    auto Category = [&](const TCHAR* Name) { Categories.Add(Name); CurrentSection.Reset(); };
    auto Section = [&](const TCHAR* Name) { CurrentSection = Name; };
    auto AddItem = [&](EKind Kind, const TCHAR* Label, const TCHAR* Note) -> Dev::FItem&
    {
        Dev::FItem& Item = Items->AddDefaulted_GetRef();
        Item.Kind = Kind;
        Item.Category = Categories.Num() - 1;
        Item.Section = CurrentSection;
        Item.Label = Label;
        Item.Note = Note;
        return Item;
    };
    using FRun = TFunction<void(UAirportDoorInput&)>;
    auto Bind = [WeakSelf](FRun Run) -> TFunction<void()> { return [WeakSelf, Run]{ if (UAirportDoorInput* Self = WeakSelf.Get()) Run(*Self); }; };
    auto Button = [&](const TCHAR* Label, const TCHAR* Note, FRun Run) { AddItem(EKind::Button, Label, Note).Run = Bind(Run); };
    auto Scene = [&](const TCHAR* Label, const TCHAR* Note, FRun Run, bool bDanger = false)
    {
        Dev::FItem& Item = AddItem(EKind::Button, Label, Note);
        Item.Run = Bind(Run);
        Item.bCloseMenu = true;
        Item.bDanger = bDanger;
    };
    auto Toggle = [&](const TCHAR* Label, const TCHAR* Note, TFunction<bool(const UAirportDoorInput&)> IsOn, FRun Run)
    {
        Dev::FItem& Item = AddItem(EKind::Toggle, Label, Note);
        Item.IsOn = [WeakSelf, IsOn]{ return WeakSelf.IsValid() && IsOn(*WeakSelf); };
        Item.Run = Bind(Run);
    };
    auto Flag = [&](const TCHAR* Label, const TCHAR* Note, bool* Value)
    {
        Toggle(Label, Note, [Value](const UAirportDoorInput&){ return *Value; }, [Value](UAirportDoorInput&){ *Value = !*Value; });
    };
    auto Slider = [&](const TCHAR* Label, const TCHAR* Note, float Min, float Max,
        TFunction<float(const UAirportDoorInput&)> Get, TFunction<void(UAirportDoorInput&, float)> Set, TFunction<FString(float)> Format)
    {
        Dev::FItem& Item = AddItem(EKind::Slider, Label, Note);
        Item.Min = Min;
        Item.Max = Max;
        Item.Get = [WeakSelf, Get]{ return WeakSelf.IsValid() ? Get(*WeakSelf) : 0.f; };
        Item.Set = [WeakSelf, Set](float Value){ if (UAirportDoorInput* Self = WeakSelf.Get()) Set(*Self, Value); };
        Item.Format = Format;
    };

    auto Psy = [](const UAirportDoorInput& S) { return S.GetWorld()->GetSubsystem<UAirportPsychologySubsystem>(); };
    auto Console = [](UAirportDoorInput& S, const TCHAR* Command) { if (S.Controller.IsValid()) S.Controller->ConsoleCommand(Command); };
    auto Percent = [](float Value) { return FString::Printf(TEXT("%.0f%%"), Value); };
    auto FindPortal = [](const UAirportDoorInput& S) -> AAirportDoor*
    {
        for (const TWeakObjectPtr<AAirportDoor>& Door : S.InteractionDoors)
            if (Door.IsValid() && Door->bTransitionsBetweenSpaces) return Door.Get();
        return nullptr;
    };
    auto Teleport = [Psy, FindPortal](UAirportDoorInput& S, const FVector& Target, float Yaw, bool bInside)
    {
        ACharacter* Character = S.Controller.IsValid() ? Cast<ACharacter>(S.Controller->GetPawn()) : nullptr;
        if (!Character) return;
        S.LeaveHiding(true);
        const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
        const float Radius = Capsule->GetScaledCapsuleRadius();
        const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(DevTeleport), false, Character);
        FVector Spot = Target;
        bool bFits = false;
        for (int32 Try = 0; Try <= 32; ++Try)
        {
            const float Ring = Try == 0 ? 0.f : 45.f * (1 + (Try - 1) / 8);
            const FVector Offset = FRotator(0.f, 45.f * Try, 0.f).Vector() * Ring;
            FHitResult Floor;
            if (!S.GetWorld()->LineTraceSingleByChannel(Floor, Target + Offset + FVector(0, 0, 60), Target + Offset - FVector(0, 0, 260), ECC_Visibility, Query)) continue;
            const FVector Candidate = Floor.ImpactPoint + FVector(0.f, 0.f, HalfHeight + 2.f);
            if (bFits && Candidate.Z > Spot.Z - 20.f) continue;
            if (S.GetWorld()->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, HalfHeight), Query)) continue;
            Spot = Candidate;
            bFits = true;
        }
        if (!bFits)
        {
            Dev::GLastAction = TEXT("이동 실패: 설 자리를 찾지 못했습니다");
            return;
        }
        Character->GetCharacterMovement()->StopMovementImmediately();
        Character->SetActorLocationAndRotation(Spot, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
        S.Controller->SetControlRotation(FRotator(0.f, Yaw, 0.f));
        S.CameraSmoothZOffset = 0.f;
        S.bHasLastPawnZ = false;
        UAirportPsychologySubsystem* P = Psy(S);
        if (P && P->IsPlayerInsideBuilding() != bInside)
        {
            FVector Arrival = Spot;
            FRotator Facing(0.f, Yaw, 0.f);
            if (const AAirportDoor* Portal = FindPortal(S))
            {
                Arrival = Portal->InteriorArrival;
                Facing = FRotator(0.f, (Portal->InteriorArrival - Portal->ExteriorArrival).Rotation().Yaw, 0.f);
            }
            if (bInside) S.SpawnBuildingFlashlight(Arrival, Facing);
            P->SetPlayerInsideBuilding(bInside, Arrival, Facing);
        }
    };
    auto TeleportToDoor = [Teleport](UAirportDoorInput& S, const AAirportDoor* Door)
    {
        if (!Door || Door->Leaves.IsEmpty()) { Dev::GLastAction = TEXT("이동 실패: 대상이 없습니다"); return; }
        const FAirportDoorLeaf& Leaf = Door->Leaves[0];
        const FVector Closed = Leaf.Motion(0.f).TransformPosition(Leaf.BoxCenter);
        FVector Out = (Leaf.Motion(1.f).TransformPosition(Leaf.BoxCenter) - Closed).GetSafeNormal2D();
        if (Out.IsNearlyZero()) Out = FVector::ForwardVector;
        Teleport(S, Closed + Out * 105.f, (-Out).Rotation().Yaw, true);
    };
    auto TakeOrder = [](UAirportDoorInput& S) -> bool
    {
        if (S.bOrderTaken) return true;
        S.StartRecovery();
        if (S.RecoveryItems.Num() < 1) { Dev::GLastAction = TEXT("의뢰 수령 실패: 유실물을 놓을 수납장이 없습니다"); return false; }
        S.bOrderTaken = true;
        if (S.OrderSheet.IsValid()) S.OrderSheet->SetVisibility(false);
        return true;
    };
    auto Purify = [TakeOrder](UAirportDoorInput& S) -> bool
    {
        if (!TakeOrder(S)) return false;
        S.bInspected = true;
        if (!S.bPurified)
        {
            S.bPurified = true;
            if (ALostAndFoundGameState* State = S.GetWorld()->GetGameState<ALostAndFoundGameState>())
                State->NotifyItemPurified(S.RecoveryItems[0].Actor.Get());
        }
        return true;
    };
    auto CarrySealed = [Purify](UAirportDoorInput& S) -> bool
    {
        if (S.bDeparted || !Purify(S)) return false;
        if (!S.CarriedHazardBox.IsValid())
        {
            S.DebugSummonHazardBox();
            S.PickUpHazardBox(S.TruckHazardBox.Get());
        }
        if (!S.CarriedHazardBox.IsValid()) return false;
        if (!S.CarriedHazardBox->IsSealed())
        {
            AStaticMeshActor* Relic = S.RecoveryItems[0].Actor.Get();
            if (Relic) Relic->SetActorHiddenInGame(true);
            S.CarriedHazardBox->SealItem(0, S.RecoveryItems[0].Name, Relic);
            S.RecoveryItems[0].State = ERecoveryState::Held;
            S.SyncUMGHUD();
        }
        return true;
    };

    Category(TEXT("상태"));
    Section(TEXT("정신력"));
    Slider(TEXT("정신력"), TEXT("100% 미만은 그 값에 고정, 100%는 고정 해제"), 1.f, 100.f,
        [Psy](const UAirportDoorInput& S){ return Psy(S)->GetSanity(); }, [Psy](UAirportDoorInput& S, float V){ Psy(S)->SetSanityDirect(V); }, Percent);
    Button(TEXT("정신력 -25%"), TEXT("고정하지 않고 깎기"), [Psy](UAirportDoorInput& S){ Psy(S)->AdjustSanity(-25.f); });
    Button(TEXT("정신력 15% 고정"), TEXT("매뉴얼과 계기가 거짓말하는 구간"), [Psy](UAirportDoorInput& S){ Psy(S)->SetSanityDirect(15.f); });
    Section(TEXT("방사능"));
    Slider(TEXT("방사능 피폭"), TEXT("0% 초과는 그 값에 고정, 0%는 고정 해제"), 0.f, 99.f,
        [Psy](const UAirportDoorInput& S){ return Psy(S)->GetRadiation(); }, [Psy](UAirportDoorInput& S, float V){ Psy(S)->SetRadiationDirect(V); }, Percent);
    Button(TEXT("방사능 +25%"), TEXT("고정하지 않고 올리기"), [Psy](UAirportDoorInput& S){ Psy(S)->AdjustRadiation(25.f); });
    Button(TEXT("방사능 85% 고정"), TEXT("시야 탈색 구간"), [Psy](UAirportDoorInput& S){ Psy(S)->SetRadiationDirect(85.f); });
    Section(TEXT("묶음"));
    Button(TEXT("모두 회복"), TEXT("정신력 100%, 방사능 0%, 고정 해제"), [Psy](UAirportDoorInput& S){ Psy(S)->SetRadiationDirect(0.f); Psy(S)->SetSanityDirect(100.f); });
    Button(TEXT("복합 스트레스"), TEXT("정신력 -35%, 방사능 +35%  ·  Num 6"), [Psy](UAirportDoorInput& S){ Psy(S)->ApplyDebugStress(); });
    Flag(TEXT("무적"), TEXT("수치가 변하지 않고 시간 초과도 없음"), &AirportDebug::GInvincible);

    Category(TEXT("시간 · 전력"));
    Section(TEXT("작전 시간"));
    Slider(TEXT("남은 시간"), TEXT("동트기까지 남은 시간"), 5.f, 600.f,
        [Psy](const UAirportDoorInput& S){ return Psy(S)->GetRemainingTimeSeconds(); },
        [Psy](UAirportDoorInput& S, float V){ Psy(S)->AdjustRemainingTime(V - Psy(S)->GetRemainingTimeSeconds()); },
        [](float V){ return FString::Printf(TEXT("%d:%02d"), static_cast<int32>(V) / 60, static_cast<int32>(V) % 60); });
    Button(TEXT("1분 보내기"), TEXT("동트기가 가까워짐"), [Psy](UAirportDoorInput& S){ Psy(S)->AdjustRemainingTime(-60.f); });
    Button(TEXT("처음으로"), TEXT("02:00 AM, 10분 남음"), [Psy](UAirportDoorInput& S){ Psy(S)->ResetRunTimer(); });
    Flag(TEXT("시계 멈춤"), TEXT("남은 시간이 줄지 않음"), &AirportDebug::GFreezeClock);
    Section(TEXT("게임 속도"));
    Slider(TEXT("전체 배속"), TEXT("연출 확인은 느리게, 대기 시간은 빠르게"), .1f, 4.f,
        [](const UAirportDoorInput& S){ return UGameplayStatics::GetGlobalTimeDilation(&S); },
        [](UAirportDoorInput& S, float V){ UGameplayStatics::SetGlobalTimeDilation(&S, V); },
        [](float V){ return FString::Printf(TEXT("%.2f배"), V); });
    Button(TEXT("1배속으로"), TEXT("배속 되돌리기"), [](UAirportDoorInput& S){ UGameplayStatics::SetGlobalTimeDilation(&S, 1.f); });
    Section(TEXT("발전실"));
    Toggle(TEXT("공항 전력"), TEXT("어둠 / 밝음 이상현상이 갈림  ·  Num 5"), [Psy](const UAirportDoorInput& S){ return Psy(S)->IsPowerGridOn(); },
        [Psy](UAirportDoorInput& S){ Psy(S)->SetPowerGridOn(!Psy(S)->IsPowerGridOn()); });

    Category(TEXT("이상현상"));
    Section(TEXT("어둠"));
    Scene(TEXT("등 뒤 속삭임"), TEXT("뒤돌아보면 피해  ·  Num 1"), [Psy](UAirportDoorInput& S){ Psy(S)->TriggerAnomaly(EAirportAnomalyType::DarkWhisper, true); });
    Scene(TEXT("속삭임 소리만"), TEXT("피해 · 발소리 없이 6초, 어디서든"), [](UAirportDoorInput& S){ AirportStalker::Preview(S.GetWorld()); });
    Scene(TEXT("문 · 사물함 개폐"), TEXT("불 켜고 움직이면 피해  ·  Num 2"), [Psy](UAirportDoorInput& S){ Psy(S)->TriggerAnomaly(EAirportAnomalyType::DarkDoorSlam, true); });
    Section(TEXT("밝음"));
    Scene(TEXT("형광등 점멸"), TEXT("빛을 바라보면 피해  ·  Num 3"), [Psy](UAirportDoorInput& S){ Psy(S)->TriggerAnomaly(EAirportAnomalyType::LightFlicker, true); });
    Scene(TEXT("안내방송 환청"), TEXT("구역에 머물면 피해  ·  Num 4"), [Psy](UAirportDoorInput& S){ Psy(S)->TriggerAnomaly(EAirportAnomalyType::LightBroadcast, true); });
    Section(TEXT("목조르기 · 귀신"));
    Scene(TEXT("목조르기"), TEXT("공중 부양, SPACE 연타로 탈출"), [](UAirportDoorInput& S)
    {
        S.CancelSkillCheckTask(false);
        GChokeQTEActive = true;
        GChokeElapsed = 0.f;
        GChokeStruggle = 0.08f;
        GChokeLiftZ = 0.f;
        if (S.Controller.IsValid())
        {
            S.Controller->SetIgnoreMoveInput(true);
            if (const APawn* Pawn = S.Controller->GetPawn()) GChokeOriginLoc = Pawn->GetActorLocation();
        }
        ShowChokeOverlay(GetSharedAirportMenuFont());
    });
    Scene(TEXT("목조르기 귀신만 보기"), TEXT("실루엣을 8초 동안 진하게"), [](UAirportDoorInput& S){ GChokeApparitionPreviewUntil = S.GetWorld()->GetTimeSeconds() + 8.0; });
    Scene(TEXT("천 귀신 추격 30초"), TEXT("정화 뒤에 나오는 추격"), [](UAirportDoorInput& S){ S.SpawnClothGhostNearPlayer(30.f); });
    Button(TEXT("천 귀신 없애기"), TEXT("소환된 귀신 모두"), [](UAirportDoorInput& S){ S.ClearActiveClothGhosts(); });
    Scene(TEXT("실패 글씨 보기"), TEXT("돌아봤을 때와 움직였을 때 문구를 번갈아"), [](UAirportDoorInput& S){ AirportDebug::PreviewFailureScrawl(S.GetWorld()); });
    Section(TEXT("전조 (피해 없음)"));
    static const TCHAR* const Omens[][2] = {
        { TEXT("먼 곳의 쿵 소리"), TEXT("옆이나 뒤에서") }, { TEXT("금속 울음"), TEXT("천장 쪽") }, { TEXT("다른 방의 발소리"), TEXT("가까운 소리는 아님") },
        { TEXT("노크"), TEXT("가까운 닫힌 문") }, { TEXT("사물함 열림"), TEXT("등 뒤의 빈 사물함") }, { TEXT("손전등 깜박임"), TEXT("손전등을 켠 상태에서") },
        { TEXT("귓가의 숨소리"), TEXT("바로 뒤") }, { TEXT("끄는 소리"), TEXT("멀리서") }, { TEXT("멀리 선 실루엣"), TEXT("앞이 6m 넘게 트인 곳에서") } };
    for (int32 I = 0; I < UE_ARRAY_COUNT(Omens); ++I)
        Scene(Omens[I][0], Omens[I][1], [I](UAirportDoorInput& S)
        {
            UAirportAtmosphere* Atmosphere = S.GetWorld()->GetSubsystem<UAirportAtmosphere>();
            if (Atmosphere && !Atmosphere->PlayOmen(static_cast<UAirportAtmosphere::EOmen>(I)))
                AirportNotice::Show(&S, 420, 2.2f, FColor(245, 160, 80), TEXT("[디버그] 지금 자리에서는 일어날 수 없는 전조입니다."));
        });
    Section(TEXT("제어"));
    Button(TEXT("진행 중인 이상현상 해제"), TEXT("즉시 종료"), [Psy](UAirportDoorInput& S){ Psy(S)->ClearActiveAnomaly(); });
    Scene(TEXT("자동 이상현상 바로 굴리기"), TEXT("유예 시간 무시, 건물 안에서만"), [](UAirportDoorInput&){ AirportDebug::GRollAnomalyNow = true; });
    Flag(TEXT("자동 이상현상 막기"), TEXT("직접 발동은 그대로 됨"), &AirportDebug::GBlockAutoAnomalies);
    Toggle(TEXT("거짓 정보 강제"), TEXT("매뉴얼 · 시계 · 검사기 왜곡"), [Psy](const UAirportDoorInput& S){ return Psy(S)->IsForceGaslighting(); },
        [Psy](UAirportDoorInput& S){ Psy(S)->SetForceGaslighting(!Psy(S)->IsForceGaslighting()); });

    Category(TEXT("의뢰 진행"));
    Section(TEXT("단계 건너뛰기"));
    Button(TEXT("1. 의뢰 받기"), TEXT("유실물과 미끼 배치"), [TakeOrder](UAirportDoorInput& S){ TakeOrder(S); });
    Button(TEXT("2. 검사 끝내기"), TEXT("저주 확인 상태로"), [TakeOrder](UAirportDoorInput& S){ if (TakeOrder(S)) S.bInspected = true; });
    Button(TEXT("3. 정화 끝내기"), TEXT("추격 없이 정화만"), [Purify](UAirportDoorInput& S){ Purify(S); });
    Scene(TEXT("4. 봉인 박스 들기"), TEXT("유실물을 담은 박스를 든 상태로"), [CarrySealed](UAirportDoorInput& S){ CarrySealed(S); });
    Scene(TEXT("5. 인계 직전"), TEXT("박스를 들고 트럭 뒤로 이동, [F]로 마무리"), [CarrySealed, Teleport](UAirportDoorInput& S)
    {
        const AActor* Truck = S.OrderSheet.IsValid() ? S.OrderSheet->GetOwner() : nullptr;
        if (!Truck || !CarrySealed(S)) return;
        const FTransform Frame = Truck->GetActorTransform();
        Teleport(S, Frame.TransformPosition(FVector(-530.f, 0.f, 80.f)), Truck->GetActorForwardVector().Rotation().Yaw, false);
    });
    Section(TEXT("유실물"));
    Button(TEXT("선택 유실물 모두 줍기"), TEXT("필수 목표는 제외"), [TakeOrder](UAirportDoorInput& S)
    {
        if (!TakeOrder(S)) return;
        for (int32 I = 1; I < S.RecoveryItems.Num(); ++I)
        {
            if (S.RecoveryItems[I].State != ERecoveryState::Missing) continue;
            if (AStaticMeshActor* Actor = S.RecoveryItems[I].Actor.Get()) Actor->SetActorHiddenInGame(true);
            S.RecoveryItems[I].State = ERecoveryState::Held;
        }
    });
    Flag(TEXT("유실물 · 장비 투시"), TEXT("유실물 초록, 미끼 빨강, 장비 노랑"), &GDebugXRayESP);
    Section(TEXT("작업 판정"));
    Scene(TEXT("스킬 체크 연습"), TEXT("정화 작업과 같은 판정"), [](UAirportDoorInput& S){ S.StartSkillCheckTask(ESkillCheckTaskType::DebugTest, TEXT("유실물 영적 정화 (테스트)")); });

    Category(TEXT("이동"));
    Section(TEXT("주요 장소"));
    Scene(TEXT("트럭 옆"), TEXT("출발 지점, 서류판 앞"), [Teleport](UAirportDoorInput& S)
    {
        if (!S.OrderSheet.IsValid()) return;
        const FVector Sheet = S.OrderSheet->GetComponentLocation();
        const AActor* Truck = S.OrderSheet->GetOwner();
        const FVector Away = Truck ? (Sheet - Truck->GetActorLocation()).GetSafeNormal2D() : FVector::ForwardVector;
        Teleport(S, Sheet + Away * 150.f, (-Away).Rotation().Yaw, false);
    });
    Scene(TEXT("건물 입구 안쪽"), TEXT("처음 들어갔을 때 자리"), [Teleport, FindPortal](UAirportDoorInput& S)
    {
        if (const AAirportDoor* Portal = FindPortal(S))
            Teleport(S, Portal->InteriorArrival, (Portal->InteriorArrival - Portal->ExteriorArrival).Rotation().Yaw, true);
    });
    struct FPlace { const TCHAR* Name; const TCHAR* Note; FVector Location; };
    static const FPlace Places[] = {
        { TEXT("분실물 보관소"), TEXT("01번 방"), FVector(1110.f, -193.f, 120.f) },
        { TEXT("정비 · 설비 복도"), TEXT("02번 방"), FVector(2098.f, 64.f, 120.f) },
        { TEXT("전기실"), TEXT("13번 방, 전력 레버"), FVector(1549.f, 996.f, 120.f) },
        { TEXT("사무실 · 관찰실"), TEXT("15번 방"), FVector(1782.f, -342.f, 120.f) } };
    for (const FPlace& Spot : Places)
        Scene(Spot.Name, Spot.Note, [Teleport, Location = Spot.Location](UAirportDoorInput& S){ Teleport(S, Location, S.Controller->GetControlRotation().Yaw, true); });
    Section(TEXT("찾아가기"));
    Scene(TEXT("필수 유실물 앞"), TEXT("의뢰가 없으면 받고 이동"), [TakeOrder, TeleportToDoor](UAirportDoorInput& S){ if (TakeOrder(S)) TeleportToDoor(S, S.RecoveryItems[0].Container.Get()); });
    Scene(TEXT("미끼 앞"), TEXT("건드리면 함정, 누를 때마다 다음 미끼"), [TakeOrder, TeleportToDoor](UAirportDoorInput& S)
    {
        static int32 Next = 0;
        if (!TakeOrder(S) || GDecoyTraps.IsEmpty()) return;
        TeleportToDoor(S, GDecoyTraps[Next++ % GDecoyTraps.Num()].Container.Get());
    });
    Section(TEXT("움직임"));
    Toggle(TEXT("벽 통과"), TEXT("같은 높이로 날며 벽을 지남"), [](const UAirportDoorInput&){ return Dev::GNoClip; }, [](UAirportDoorInput& S)
    {
        ACharacter* Character = S.Controller.IsValid() ? Cast<ACharacter>(S.Controller->GetPawn()) : nullptr;
        if (!Character) return;
        Dev::GNoClip = !Dev::GNoClip;
        Character->SetActorEnableCollision(!Dev::GNoClip);
        Character->GetCharacterMovement()->SetMovementMode(Dev::GNoClip ? MOVE_Flying : MOVE_Falling);
    });
    Toggle(TEXT("빠른 이동"), TEXT("플레이어만 2.5배속"), [](const UAirportDoorInput&){ return Dev::GFastPlayer; }, [](UAirportDoorInput& S)
    {
        Dev::GFastPlayer = !Dev::GFastPlayer;
        if (S.Controller.IsValid() && S.Controller->GetPawn()) S.Controller->GetPawn()->CustomTimeDilation = Dev::GFastPlayer ? 2.5f : 1.f;
    });

    Category(TEXT("장비"));
    Section(TEXT("지급"));
    const TCHAR* const Gear[][3] = {
        { TEXT("Flashlight"), TEXT("손전등"), TEXT("[좌클릭] 전원") },
        { TEXT("Detector"), TEXT("검사기"), TEXT("[좌클릭 길게] 탐지 · 검사") },
        { TEXT("Purifier"), TEXT("정화 도구"), TEXT("저주 정화, 안내방송 진정") },
        { TEXT("Medicine"), TEXT("향정신성 약물"), TEXT("한 칸에 2개까지") },
        { TEXT("RadDeconKit"), TEXT("방사능 제독 키트"), TEXT("한 칸에 2개까지") } };
    for (const auto& Entry : Gear)
        Button(Entry[1], Entry[2], [Id = FName(Entry[0])](UAirportDoorInput& S){ S.DebugGiveItemToInventory(Id); });
    Button(TEXT("기본 장비 한 벌"), TEXT("손전등 · 검사기 · 정화 도구 · 약물"), [](UAirportDoorInput& S)
    {
        for (const TCHAR* Id : { TEXT("Flashlight"), TEXT("Detector"), TEXT("Purifier"), TEXT("Medicine") })
            if (!S.PlayerInventory || S.PlayerInventory->FindFirstSlotByItemId(Id) == INDEX_NONE) S.DebugGiveItemToInventory(Id);
    });
    Button(TEXT("슬롯 비우기"), TEXT("바닥에 떨어뜨리지 않고 삭제"), [](UAirportDoorInput& S)
    {
        if (!S.PlayerInventory) return;
        for (int32 I = 0; I < S.PlayerInventory->GetSlots().Num(); ++I)
            if (!S.PlayerInventory->GetSlots()[I].IsEmpty()) S.PlayerInventory->RemoveItemFromSlot(I, S.PlayerInventory->GetSlots()[I].Quantity);
        S.RefreshEquippedVisuals();
        S.SyncUMGHUD();
    });
    Button(TEXT("장비 다시 배치"), TEXT("트럭과 공항 안에 새로 흩어 놓기"), [](UAirportDoorInput& S)
    {
        if (S.CarriedHazardBox.IsValid() || (S.RecoveryItems.Num() && S.RecoveryItems[0].State != ERecoveryState::Missing)) return;
        S.ClearWorldGearAndBox();
        S.SpawnTruckGearAndHazardBox();
    });
    Section(TEXT("착용 · 운반"));
    Button(TEXT("방호복 입기"), TEXT("벗으려면 엔딩 · 재시작 > 처음부터 다시"), [Psy](UAirportDoorInput& S){ Psy(S)->ToggleHazmatSuit(); });
    Toggle(TEXT("헤드램프"), TEXT("[T]"), [](const UAirportDoorInput& S){ return S.bHeadlampOn; }, [](UAirportDoorInput& S)
    {
        TSharedPtr<SWidget> Menu = MoveTemp(S.DevMenuPanel);
        S.DevMenuPanel.Reset();
        S.ToggleHeadlamp();
        S.DevMenuPanel = Menu;
    });
    Button(TEXT("봉인 박스 소환"), TEXT("바로 앞 바닥"), [](UAirportDoorInput& S){ S.DebugSummonHazardBox(); });
    Scene(TEXT("손목시계"), TEXT("[V]"), [](UAirportDoorInput& S){ S.ToggleWristwatch(); });
    Button(TEXT("트럭 정화 장치 충전"), TEXT("2회로 되돌리기"), [Psy](UAirportDoorInput& S){ Psy(S)->RefillTruckPurifierCharges(); });

    Category(TEXT("엔딩 · 재시작"));
    Section(TEXT("엔딩 연출 (되돌릴 수 없음)"));
    auto Ending = [&](const TCHAR* Label, const TCHAR* Note, EPsychologicalEndingType Type)
    {
        Scene(Label, Note, [Psy, Type](UAirportDoorInput& S){ Psy(S)->TriggerEnding(Type); }, true);
    };
    Ending(TEXT("정신력 붕괴"), TEXT("급성 착란 · 과다출혈  ·  Num 7"), EPsychologicalEndingType::MadnessBleeding);
    Ending(TEXT("영적 침식"), TEXT("음향 파동 윤곽선  ·  Num 8"), EPsychologicalEndingType::SpiritualAssimilation);
    Ending(TEXT("방사능 피폭"), TEXT("CRT 노이즈 · 백화  ·  Num 9"), EPsychologicalEndingType::RadiationBlindness);
    Ending(TEXT("시간 초과"), TEXT("동이 틈"), EPsychologicalEndingType::TimeExpired);
    Section(TEXT("맵"));
    Scene(TEXT("처음부터 다시"), TEXT("현재 맵 다시 열기"), [](UAirportDoorInput& S){ UGameplayStatics::OpenLevel(&S, FName(*UGameplayStatics::GetCurrentLevelName(&S, true))); }, true);
    Scene(TEXT("메인 메뉴로"), TEXT("Airport_MainMenu"), [](UAirportDoorInput& S){ UGameplayStatics::OpenLevel(&S, TEXT("/Game/Maps/Airport_MainMenu")); }, true);

    Category(TEXT("화면 · 성능"));
    Section(TEXT("보기"));
    Toggle(TEXT("조명 없이 보기"), TEXT("어두운 곳의 모델과 배치 확인"),
        [](const UAirportDoorInput&){ return GEngine->GameViewport && GEngine->GameViewport->ViewModeIndex == VMI_Unlit; },
        [Console](UAirportDoorInput& S){ Console(S, GEngine->GameViewport->ViewModeIndex == VMI_Unlit ? TEXT("viewmode lit") : TEXT("viewmode unlit")); });
    Toggle(TEXT("충돌 보기"), TEXT("충돌 메시 선 표시"),
        [](const UAirportDoorInput&){ return GEngine->GameViewport && GEngine->GameViewport->EngineShowFlags.Collision; },
        [Console](UAirportDoorInput& S){ Console(S, TEXT("show collision")); });
    Flag(TEXT("하단 UI 숨기기"), TEXT("화면 캡처용"), &UI::GHideHud);
    Scene(TEXT("화면 저장"), TEXT("UI 포함, Saved/Screenshots"), [Console](UAirportDoorInput& S){ Console(S, TEXT("Shot showui")); });
    Section(TEXT("성능 수치"));
    auto Stat = [&](const TCHAR* Label, const TCHAR* Note, const TCHAR* Name)
    {
        Toggle(Label, Note, [Name](const UAirportDoorInput&){ return GEngine->GameViewport && GEngine->GameViewport->IsStatEnabled(Name); },
            [Console, Name](UAirportDoorInput& S){ Console(S, *FString::Printf(TEXT("stat %s"), Name)); });
    };
    Stat(TEXT("FPS"), TEXT("stat fps"), TEXT("FPS"));
    Stat(TEXT("프레임 시간"), TEXT("stat unit: 게임 · 렌더 · GPU"), TEXT("Unit"));
    Stat(TEXT("장면 렌더링"), TEXT("stat scenerendering: 드로우콜"), TEXT("SceneRendering"));
    Stat(TEXT("메모리"), TEXT("stat memory"), TEXT("Memory"));

    DevMenuPage = ((DevMenuPage % Categories.Num()) + Categories.Num()) % Categories.Num();

    auto Execute = [WeakSelf, Items](int32 Index)
    {
        UAirportDoorInput* Self = WeakSelf.Get();
        if (!Self || !Self->GetWorld() || !Items->IsValidIndex(Index)) return;
        const Dev::FItem Item = (*Items)[Index];
        Dev::GLastAction = Item.Label;
        Dev::GRecent.Remove(Item.Label);
        Dev::GRecent.Insert(Item.Label, 0);
        if (Dev::GRecent.Num() > 5) Dev::GRecent.SetNum(5);
        if (Item.bCloseMenu) Self->CloseDevMenu();
        Item.Run();
    };

    auto ItemWidget = [&](int32 Index) -> TSharedRef<SWidget>
    {
        const Dev::FItem& Item = (*Items)[Index];
        TSharedRef<SWidget> Words = SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()[UI::Text(Item.Label, 14, Item.bDanger ? FLinearColor(.88f, .42f, .34f) : Dev::TextMain, true)]
            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)[UI::Text(Item.Note, 11, Dev::TextDim, true)];
        if (Item.Kind == EKind::Slider)
        {
            TSharedRef<TOptional<float>> Dragged = MakeShared<TOptional<float>>();
            auto Shown = [Dragged, Get = Item.Get]{ return Dragged->IsSet() ? Dragged->GetValue() : Get(); };
            const float Min = Item.Min, Max = Item.Max;
            return SNew(SBorder).BorderImage(UI::Box(Dev::Tile, 4.f, Dev::Line, 1.f)).Padding(FMargin(12.f, 7.f))
                [SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Words]
                    + SHorizontalBox::Slot().FillWidth(1.15f).VAlign(VAlign_Center).Padding(14.f, 0.f)
                    [SNew(SSlider).IsFocusable(false).MinValue(Min).MaxValue(Max)
                        .SliderBarColor(FLinearColor(.16f, .18f, .20f)).SliderHandleColor(Dev::Accent)
                        .Value_Lambda(Shown)
                        .OnValueChanged_Lambda([Dragged](float Value){ *Dragged = Value; })
                        .OnMouseCaptureEnd_Lambda([Dragged, Set = Item.Set, Label = Item.Label]{
                            if (!Dragged->IsSet()) return;
                            Set(Dragged->GetValue());
                            Dev::GLastAction = Label;
                            Dragged->Reset();
                        })]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                    [SNew(SBox).WidthOverride(58.f).HAlign(HAlign_Right)
                        [SNew(STextBlock).Font(UI::Sans(13)).ColorAndOpacity(Dev::Accent)
                            .Text_Lambda([Shown, Format = Item.Format]{ return FText::FromString(Format(Shown())); })]]];
        }
        TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Words];
        if (Item.Kind == EKind::Toggle)
        {
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
            [SNew(SBorder).Padding(FMargin(8.f, 1.f))
                .BorderImage_Lambda([IsOn = Item.IsOn]{ return IsOn() ? UI::Box(Dev::On, 8.f) : UI::Box(FLinearColor(.075f, .083f, .092f), 8.f); })
                [SNew(STextBlock).Font(UI::Sans(10))
                    .ColorAndOpacity_Lambda([IsOn = Item.IsOn]{ return FSlateColor(IsOn() ? FLinearColor::White : Dev::TextDim); })
                    .Text_Lambda([IsOn = Item.IsOn]{ return FText::FromString(IsOn() ? TEXT("ON") : TEXT("OFF")); })]];
        }
        return SNew(SButton).ButtonStyle(Dev::TileStyle(Item.bDanger)).IsFocusable(false).ContentPadding(FMargin(12.f, 7.f))
            .HAlign(HAlign_Fill).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand)
            .OnClicked_Lambda([Execute, Index]{ Execute(Index); return FReply::Handled(); })[Row];
    };

    TSharedRef<SScrollBox> Content = SNew(SScrollBox).ScrollBarThickness(FVector2D(5.f, 5.f));
    TSharedPtr<SHorizontalBox> OpenRow;
    FString ShownSection;
    auto CloseRow = [&]
    {
        if (OpenRow && OpenRow->NumSlots() == 1) OpenRow->AddSlot().FillWidth(1.f).Padding(4.f, 0.f, 0.f, 0.f)[SNew(SSpacer)];
        OpenRow.Reset();
    };
    for (int32 Index = 0; Index < Items->Num(); ++Index)
    {
        const Dev::FItem& Item = (*Items)[Index];
        if (Item.Category != DevMenuPage) continue;
        if (Item.Section != ShownSection)
        {
            CloseRow();
            Content->AddSlot().Padding(0.f, ShownSection.IsEmpty() ? 0.f : 12.f, 8.f, 5.f)[UI::Text(Item.Section, 12, Dev::Accent)];
            ShownSection = Item.Section;
        }
        if (Item.Kind == EKind::Slider)
        {
            CloseRow();
            Content->AddSlot().Padding(0.f, 3.f, 8.f, 3.f)[ItemWidget(Index)];
            continue;
        }
        if (!OpenRow) Content->AddSlot().Padding(0.f, 3.f, 8.f, 3.f)[SAssignNew(OpenRow, SHorizontalBox)];
        const bool bSecond = OpenRow->NumSlots() == 1;
        OpenRow->AddSlot().FillWidth(1.f).Padding(bSecond ? 4.f : 0.f, 0.f, bSecond ? 0.f : 4.f, 0.f)[ItemWidget(Index)];
        if (bSecond) OpenRow.Reset();
    }
    CloseRow();

    const FButtonStyle* NoBorderBtn = &FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder");
    TSharedRef<SVerticalBox> Sidebar = SNew(SVerticalBox);
    for (int32 Index = 0; Index < Categories.Num(); ++Index)
    {
        const bool bActive = Index == DevMenuPage;
        Sidebar->AddSlot().AutoHeight().Padding(0.f, 1.f)
        [SNew(SButton).ButtonStyle(NoBorderBtn).IsFocusable(false).ContentPadding(0.f).HAlign(HAlign_Fill).Cursor(EMouseCursor::Hand)
            .OnClicked_Lambda([WeakSelf, Index]{
                if (UAirportDoorInput* Self = WeakSelf.Get()) { Self->DevMenuPage = Index; Self->RebuildDevMenu(); }
                return FReply::Handled();
            })
            [SNew(SBorder).BorderImage(bActive ? UI::Box(FLinearColor(.10f, .063f, .020f), 4.f) : UI::Box(UI::Clear, 4.f)).Padding(FMargin(10.f, 7.f))
                [UI::Text(Categories[Index], 14, bActive ? FLinearColor(.95f, .66f, .28f) : FLinearColor(.56f, .59f, .59f))]]];
    }
    Sidebar->AddSlot().FillHeight(1.f)[SNew(SSpacer)];
    if (!Dev::GRecent.IsEmpty())
    {
        Sidebar->AddSlot().AutoHeight().Padding(10.f, 0.f, 0.f, 4.f)[UI::Text(TEXT("최근 실행"), 10, Dev::TextDim)];
        for (const FString& Label : Dev::GRecent)
        {
            const int32 Index = Items->IndexOfByPredicate([&](const Dev::FItem& Item){ return Item.Label == Label; });
            if (Index == INDEX_NONE) continue;
            Sidebar->AddSlot().AutoHeight()
            [SNew(SButton).ButtonStyle(NoBorderBtn).IsFocusable(false).ContentPadding(FMargin(10.f, 3.f)).HAlign(HAlign_Left).Cursor(EMouseCursor::Hand)
                .OnClicked_Lambda([Execute, Index]{ Execute(Index); return FReply::Handled(); })
                [UI::Text(Label, 11, FLinearColor(.50f, .53f, .53f))]];
        }
    }

    auto Chip = [WeakSelf](const TCHAR* Name, TFunction<FString(const UAirportDoorInput&, const UAirportPsychologySubsystem&)> Value) -> TSharedRef<SWidget>
    {
        return SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()[UI::Text(Name, 11, Dev::TextDim)]
            + SVerticalBox::Slot().AutoHeight()
            [SNew(STextBlock).Font(UI::Sans(12)).ColorAndOpacity(Dev::TextMain)
                .Text_Lambda([WeakSelf, Value]{
                    const UAirportDoorInput* Self = WeakSelf.Get();
                    const UAirportPsychologySubsystem* P = Self && Self->GetWorld() ? Self->GetWorld()->GetSubsystem<UAirportPsychologySubsystem>() : nullptr;
                    return P ? FText::FromString(Value(*Self, *P)) : FText::GetEmpty();
                })];
    };
    using FSelf = const UAirportDoorInput&;
    using FPsych = const UAirportPsychologySubsystem&;
    TSharedRef<SHorizontalBox> Status = SNew(SHorizontalBox);
    auto AddChip = [&](float Width, TSharedRef<SWidget> Widget) { Status->AddSlot().FillWidth(Width)[Widget]; };
    AddChip(.8f, Chip(TEXT("정신력"), [](FSelf, FPsych P){ return FString::Printf(TEXT("%.0f%%"), P.GetSanity()); }));
    AddChip(.8f, Chip(TEXT("방사능"), [](FSelf, FPsych P){ return FString::Printf(TEXT("%.0f%%"), P.GetRadiation()); }));
    AddChip(1.5f, Chip(TEXT("시각 (남은 시간)"), [](FSelf, FPsych P){ return FString::Printf(TEXT("%s (%s)"), *P.GetFormattedInGameClock(), *P.GetFormattedRemainingTime()); }));
    AddChip(.7f, Chip(TEXT("전력"), [](FSelf, FPsych P){ return FString(P.IsPowerGridOn() ? TEXT("켜짐") : TEXT("꺼짐")); }));
    AddChip(1.2f, Chip(TEXT("이상현상"), [](FSelf, FPsych P)
    {
        switch (P.GetActiveAnomaly())
        {
        case EAirportAnomalyType::DarkWhisper: return FString(TEXT("등 뒤 속삭임"));
        case EAirportAnomalyType::DarkDoorSlam: return FString(TEXT("문 개폐"));
        case EAirportAnomalyType::LightFlicker: return FString(TEXT("형광등 점멸"));
        case EAirportAnomalyType::LightBroadcast: return FString(TEXT("안내방송"));
        default: return FString(TEXT("없음"));
        }
    }));
    AddChip(1.9f, Chip(TEXT("위치"), [](FSelf S, FPsych P)
    {
        const APawn* Pawn = S.Controller.IsValid() ? S.Controller->GetPawn() : nullptr;
        const FVector At = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
        return FString::Printf(TEXT("%s  %.0f, %.0f, %.0f"), P.IsPlayerInsideBuilding() ? TEXT("실내") : TEXT("야외"), At.X, At.Y, At.Z);
    }));

    DevMenuPanel = SNew(SBorder)
        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, .35f)).Padding(24.f)
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            [SNew(SBox).WidthOverride(1040.f).HeightOverride(720.f)
                [SNew(SBorder).BorderImage(UI::Box(Dev::Panel, 8.f, Dev::Line, 1.f)).Padding(0.f)
                    [SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth()
                        [SNew(SBox).WidthOverride(196.f)
                            [SNew(SBorder).BorderImage(UI::Box(Dev::Side, 8.f)).Padding(FMargin(12.f, 16.f))
                                [SNew(SVerticalBox)
                                    + SVerticalBox::Slot().AutoHeight().Padding(10.f, 0.f, 0.f, 12.f)[UI::Text(TEXT("디버그"), 18, UI::Bone)]
                                    + SVerticalBox::Slot().FillHeight(1.f)[Sidebar]]]]
                        + SHorizontalBox::Slot().FillWidth(1.f).Padding(20.f, 16.f, 14.f, 12.f)
                        [SNew(SVerticalBox)
                            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 8.f, 0.f)[Status]
                            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 8.f, 12.f)[SNew(SBox).HeightOverride(1.f)[SNew(SColorBlock).Color(Dev::Line)]]
                            + SVerticalBox::Slot().FillHeight(1.f)[Content]
                            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 8.f, 0.f)
                            [SNew(SHorizontalBox)
                                + SHorizontalBox::Slot().FillWidth(1.f)
                                [SNew(STextBlock).Font(UI::Sans(11)).ColorAndOpacity(Dev::Accent)
                                    .Text_Lambda([]{ return Dev::GLastAction.IsEmpty() ? FText::GetEmpty() : FText::FromString(TEXT("마지막: ") + Dev::GLastAction); })]
                                + SHorizontalBox::Slot().AutoWidth()[UI::Text(TEXT("방향키: 분류 이동   ·   [I] / Esc: 닫기"), 11, Dev::TextDim)]]]]]]];

    GEngine->GameViewport->AddViewportWidgetContent(DevMenuPanel.ToSharedRef(), 45);
}

void ResetFieldUIState()
{
    AirportUI::GHideHud = false;
    AirportUI::GNotebookFocus = INDEX_NONE;
    AirportDev::GNoClip = false;
    AirportDev::GFastPlayer = false;
    AirportDev::GLastAction.Reset();
}
