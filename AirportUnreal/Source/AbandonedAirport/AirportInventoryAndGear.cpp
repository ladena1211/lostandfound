#include "AirportDoor.h"
#include "AirportDoorInternal.h"
#include "AirportAtmosphere.h"
#include "AirportGameConfig.h"
#include "AirportRunFlow.h"
#include "AirportHotbar.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "MainSystem/AirportPsychologySubsystem.h"
#include "MainSystem/HazardContainmentBox.h"
#include "MainSystem/LostAndFoundGameState.h"
#include "MainSystem/LostAndFoundGameplayTypes.h"
#include "MainSystem/LostAndFoundHUDWidget.h"
#include "MainSystem/LostAndFoundInteractable.h"
#include "MainSystem/LostAndFoundInventoryComponent.h"
#include "MainSystem/LostAndFoundItemDefinition.h"
#include "MainSystem/PowerBreakerActor.h"
#include "Blueprint/WidgetBlueprintLibrary.h"

using namespace AirportConfig;

void UAirportDoorInput::SelectHotbarSlot0() { SelectHotbarSlot(0); }
void UAirportDoorInput::SelectHotbarSlot1() { SelectHotbarSlot(1); }
void UAirportDoorInput::SelectHotbarSlot2() { SelectHotbarSlot(2); }
void UAirportDoorInput::SelectHotbarSlot3() { SelectHotbarSlot(3); }

void UAirportDoorInput::SelectHotbarSlot(int32 SlotIndex)
{
    if (bUsingMainSystemCharacter || bMainSystemGameEnded || bHiding || !PlayerInventory) return;
    if (InventoryPanel)
    {
        const int32 Cell = AirportHotbar::CellOf(PlayerInventory, HoveredSlotIndex != INDEX_NONE ? HoveredSlotIndex : PendingSwapSlotIndex);
        if (Cell != INDEX_NONE)
        {
            AirportHotbar::Assign(*PlayerInventory, SlotIndex, Cell, true);
            PendingSwapSlotIndex = INDEX_NONE;
            RefreshEquippedVisuals();
            SyncUMGHUD();
        }
        return;
    }
    if (CarriedHazardBox.IsValid())
    {
        AirportNotice::Show(this, 401, 2.f, FColor(205, 197, 180), TEXT("봉인 박스 운반 중에는 장비를 사용할 수 없습니다. ([G] 내려놓기)"));
        return;
    }
    const int32 HotkeyCell = AirportHotbar::CellOf(PlayerInventory, AirportHotbar::KeyBase + SlotIndex);
    if (HotkeyCell == INDEX_NONE)
    {
        return;
    }
    PlayerInventory->EquipSlot(HotkeyCell);
    if (IsFlashlightEquipped())
    {
        bFlashlightOn = true;
    }
    RefreshEquippedVisuals();
    SyncUMGHUD();
}

void UAirportDoorInput::DropHeldOrCarried()
{
    if (bUsingMainSystemCharacter || bMainSystemGameEnded || bHiding) return;
    if (InventoryPanel)
    {
        if (!PlayerInventory) return;
        const int32 TargetSlot = AirportHotbar::CellOf(PlayerInventory, HoveredSlotIndex != INDEX_NONE ? HoveredSlotIndex : PendingSwapSlotIndex);
        if (!PlayerInventory->GetSlots().IsValidIndex(TargetSlot) || PlayerInventory->GetSlots()[TargetSlot].IsEmpty())
        {
            return;
        }
        ULostAndFoundItemDefinition* DropDef = PlayerInventory->GetSlots()[TargetSlot].ItemDefinition.Get();
        if (!DropDef) return;
        if (PlayerInventory->RemoveItemFromSlot(TargetSlot, 1))
        {
            const FVector DropLoc = ComputeGroundDropLocation(85.f);
            const FRotator DropRot(0.f, Controller.IsValid() ? Controller->GetControlRotation().Yaw : 0.f, 0.f);
            SpawnDroppedGear(DropDef, DropLoc, DropRot);
            if (WorldGearPickups.Num() > 0)
            {
                if (AStaticMeshActor* DroppedActor = WorldGearPickups.Last().Actor.Get())
                {
                    if (UPointLightComponent* Glint = DroppedActor->FindComponentByClass<UPointLightComponent>())
                    {
                        Glint->DestroyComponent();
                    }
                }
            }
            RefreshEquippedVisuals();
            SyncUMGHUD();
            CloseInventory();
            ToggleInventory();
        }
        return;
    }
    if (CarriedHazardBox.IsValid())
    {
        DropCarriedBox();
        return;
    }
    if (!PlayerInventory) return;
    const int32 SlotIdx = PlayerInventory->GetEquippedSlotIndex();
    if (SlotIdx == INDEX_NONE) return;
    ULostAndFoundItemDefinition* EquippedDef = PlayerInventory->GetEquippedItemDefinition();
    if (!EquippedDef) return;
    if (PlayerInventory->RemoveItemFromSlot(SlotIdx, 1))
    {
        const FVector DropLoc = ComputeGroundDropLocation(85.f);
        const FRotator DropRot(0.f, Controller.IsValid() ? Controller->GetControlRotation().Yaw : 0.f, 0.f);
        SpawnDroppedGear(EquippedDef, DropLoc, DropRot);
        if (WorldGearPickups.Num() > 0)
        {
            if (AStaticMeshActor* DroppedActor = WorldGearPickups.Last().Actor.Get())
            {
                if (UPointLightComponent* Glint = DroppedActor->FindComponentByClass<UPointLightComponent>())
                {
                    Glint->DestroyComponent();
                }
            }
        }
        RefreshEquippedVisuals();
        SyncUMGHUD();
    }
}

void UAirportDoorInput::EnsureRuntimeItemDefinitions()
{
    if (!RuntimeItemDefinitions.IsEmpty()) return;

    auto MakeDef = [&](FName Id, ELostAndFoundItemCategory Cat, const TCHAR* Name, const TCHAR* Desc)
    {
        ULostAndFoundItemDefinition* Def = NewObject<ULostAndFoundItemDefinition>(this);
        Def->ItemId = Id;
        Def->Category = Cat;
        Def->DisplayName = FText::FromString(Name);
        Def->Description = FText::FromString(Desc);
        Def->bCanBePickedUp = true;
        Def->MaxStackSize = 1;
        RuntimeItemDefinitions.Add(Id, Def);
    };

    MakeDef(TEXT("Flashlight"), ELostAndFoundItemCategory::Flashlight, TEXT("손전등"), TEXT("고성능 휴대용 손전등. [좌클릭] 켜기 · 끄기"));
    MakeDef(TEXT("Detector"), ELostAndFoundItemCategory::InspectionTool, TEXT("검사기"), TEXT("유실물의 반응을 찾습니다. [좌클릭 길게] 탐지 · 검사"));
    MakeDef(TEXT("Purifier"), ELostAndFoundItemCategory::PurificationTool, TEXT("정화 도구"), TEXT("확인한 저주를 정화하고 안내방송을 진정시킵니다. [좌클릭] 사용"));
    MakeDef(TEXT("Medicine"), ELostAndFoundItemCategory::Medicine, TEXT("향정신성 약물"), TEXT("복용 시 정신력을 즉시 회복합니다. [좌클릭] 복용"));
    MakeDef(TEXT("RadDeconKit"), ELostAndFoundItemCategory::Medicine, TEXT("방사능 제독 키트"), TEXT("사용 시 방사능 피폭 수치를 25% 즉시 낮춥니다. [좌클릭] 사용"));
    MakeDef(TEXT("HazmatSuit"), ELostAndFoundItemCategory::Other, TEXT("방사능 방호복"), TEXT("착용 시 방사능 피폭 속도를 65% 줄여줍니다. [좌클릭] 착용"));
    if (TObjectPtr<ULostAndFoundItemDefinition>* MedDef = RuntimeItemDefinitions.Find(TEXT("Medicine")))
    {
        if (MedDef->Get()) MedDef->Get()->MaxStackSize = 2;
    }
    if (TObjectPtr<ULostAndFoundItemDefinition>* DeconDef = RuntimeItemDefinitions.Find(TEXT("RadDeconKit")))
    {
        if (DeconDef->Get()) DeconDef->Get()->MaxStackSize = 2;
    }
}

void UAirportDoorInput::EnsurePlayerInventory(ACharacter& Character)
{
    ULostAndFoundInventoryComponent* Existing = Character.FindComponentByClass<ULostAndFoundInventoryComponent>();
    if (!Existing)
    {
        Existing = NewObject<ULostAndFoundInventoryComponent>(&Character, TEXT("AirportHotbarInventory"));
        Existing->SlotCount = AirportHotbar::CellCount;
        Existing->RegisterComponent();
    }
    else
    {
        Existing->SlotCount = AirportHotbar::CellCount;
    }
    if (Existing->Slots.Num() != AirportHotbar::CellCount)
    {
        Existing->Slots.SetNum(AirportHotbar::CellCount);
    }
    AirportHotbar::Bind(Existing);
    PlayerInventory = Existing;
}

void UAirportDoorInput::SpawnTruckGearAndHazardBox()
{
    if (bTruckGearSpawned || !OrderSheet.IsValid() || !GetWorld()) return;
    AActor* TruckOwner = OrderSheet->GetOwner();
    if (!TruckOwner) return;

    bTruckGearSpawned = true;
    PlanGear();

    const FTransform TruckXf = TruckOwner->GetActorTransform();
    auto PlaceOnSurface = [&](const FVector& LocalPos) -> FVector
    {
        const FVector Start = TruckXf.TransformPosition(LocalPos + FVector(0.f, 0.f, 90.f));
        const FVector End = TruckXf.TransformPosition(LocalPos - FVector(0.f, 0.f, 220.f));
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(TruckGearDrop), false);
        Params.AddIgnoredActor(TruckOwner);
        if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
        {
            return Hit.ImpactPoint + FVector(0.f, 0.f, 2.f);
        }
        return TruckXf.TransformPosition(LocalPos);
    };

    struct FGearSpawnSpec { FName ItemId; FVector LocalOffset; };
    const FGearSpawnSpec GearSpecs[] = {
        { TEXT("Detector"), FVector(85.f, 178.f, 10.f) },
        { TEXT("Purifier"), FVector(32.f, 178.f, 10.f) },
        { TEXT("Medicine"), FVector(138.f, 178.f, 10.f) },
        { TEXT("RadDeconKit"), FVector(188.f, 178.f, 10.f) },
        { TEXT("HazmatSuit"), FVector(-75.f, 178.f, 10.f) },
    };

    for (const FGearSpawnSpec& Spec : GearSpecs)
    {
        if (!TruckGear.Contains(Spec.ItemId)) continue;
        if (const TObjectPtr<ULostAndFoundItemDefinition>* FoundDef = RuntimeItemDefinitions.Find(Spec.ItemId))
        {
            const FVector Jitter(FMath::FRandRange(-13.f, 13.f), FMath::FRandRange(-6.f, 22.f), 0.f);
            SpawnDroppedGear(FoundDef->Get(), PlaceOnSurface(Spec.LocalOffset + Jitter),
                TruckOwner->GetActorRotation() + FRotator(0.f, FMath::FRandRange(-55.f, 55.f), 0.f));
        }
    }

    FActorSpawnParameters BoxParams;
    BoxParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (AHazardContainmentBox* Box = GetWorld()->SpawnActor<AHazardContainmentBox>(
        PlaceOnSurface(FVector(-15.f, 175.f, 10.f)), TruckOwner->GetActorRotation(), BoxParams))
    {
        if (UStaticMesh* HazardMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Airport/Current/Props/SovietGear/SM_HazardContainmentBox.SM_HazardContainmentBox")))
        {
            if (Box->BoxMesh)
            {
                Box->BoxMesh->SetStaticMesh(HazardMesh);
                Box->BoxMesh->EmptyOverrideMaterials();
                Box->BoxMesh->SetRelativeScale3D(FVector(150.f));
                Box->BoxMesh->SetRelativeLocation(FVector::ZeroVector);
            }
        }
        TruckHazardBox = Box;
    }

    if (UStaticMesh* DeconMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Airport/Current/Props/SovietGear/SM_TruckDeconUnit.SM_TruckDeconUnit")))
    {
        if (AStaticMeshActor* DeconActor = GetWorld()->SpawnActor<AStaticMeshActor>(
            PlaceOnSurface(FVector(-430.f, 75.f, 0.f)),
            TruckOwner->GetActorRotation() + FRotator(0.f, 180.f, 0.f), BoxParams))
        {
            if (UStaticMeshComponent* Comp = DeconActor->GetStaticMeshComponent())
            {
                Comp->SetMobility(EComponentMobility::Movable);
                Comp->SetStaticMesh(DeconMesh);
                Comp->SetWorldScale3D(FVector(100.f));
                Comp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            }
        }
    }
}

void UAirportDoorInput::SpawnBuildingFlashlight(const FVector& ArrivalLocation, const FRotator& ArrivalFacing)
{
    if (bBuildingFlashlightSpawned || !GetWorld()) return;
    bBuildingFlashlightSpawned = true;
    EnsureRuntimeItemDefinitions();

    const TObjectPtr<ULostAndFoundItemDefinition>* FoundDef = RuntimeItemDefinitions.Find(TEXT("Flashlight"));
    if (!FoundDef || !FoundDef->Get()) return;

    const FVector Forward = FRotator(0.f, ArrivalFacing.Yaw, 0.f).Vector();
    FVector SpawnLoc = ArrivalLocation + Forward * 115.f;
    FHitResult GroundHit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(BuildingFlashlightSpawn), true);
    if (GetWorld()->LineTraceSingleByChannel(GroundHit, SpawnLoc + FVector(0.f, 0.f, 120.f), SpawnLoc - FVector(0.f, 0.f, 240.f), ECC_Visibility, Params))
    {
        SpawnLoc = GroundHit.ImpactPoint + FVector(0.f, 0.f, 2.0f);
    }
    SpawnDroppedGear(FoundDef->Get(), SpawnLoc, FRotator(0.f, ArrivalFacing.Yaw + 35.f, 0.f));
}

void UAirportDoorInput::ClearWorldGearAndBox()
{
    for (FWorldGearPickup& Pickup : WorldGearPickups)
    {
        if (AStaticMeshActor* Actor = Pickup.Actor.Get())
        {
            Actor->Destroy();
        }
    }
    WorldGearPickups.Reset();
    if (AHazardContainmentBox* Box = TruckHazardBox.Get())
    {
        Box->Destroy();
    }
    TruckHazardBox.Reset();
    CarriedHazardBox.Reset();
    bTruckGearSpawned = false;
    bBuildingFlashlightSpawned = false;
}

int32 UAirportDoorInput::FindAimedGearPickup() const
{
    if (!Controller.IsValid() || bEntranceFading || bHiding || !GetWorld()) return INDEX_NONE;
    FVector Eye;
    FRotator View;
    Controller->GetPlayerViewPoint(Eye, View);

    const auto IsShut = [](const FWorldGearPickup& Pickup) { return Pickup.Container.IsValid() && !Pickup.Container->IsOpening(); };
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(GearPickupExact), true, Controller->GetPawn());
    if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + View.Vector() * 235.f, ECC_Visibility, Params))
    {
        AActor* HitActor = Hit.GetActor();
        for (int32 Idx = 0; Idx < WorldGearPickups.Num(); ++Idx)
        {
            if (WorldGearPickups[Idx].Actor.Get() == HitActor && !IsShut(WorldGearPickups[Idx]))
            {
                return Idx;
            }
        }
    }

    int32 BestIndex = INDEX_NONE;
    float BestPerpDist = 16.f;
    for (int32 Idx = 0; Idx < WorldGearPickups.Num(); ++Idx)
    {
        const AStaticMeshActor* Actor = WorldGearPickups[Idx].Actor.Get();
        if (!Actor || IsShut(WorldGearPickups[Idx])) continue;
        const FVector Target = Actor->GetComponentsBoundingBox(true).GetCenter();
        const FVector Delta = Target - Eye;
        if (Delta.SizeSquared() > FMath::Square(225.f)) continue;
        const float Dot = FVector::DotProduct(Delta.GetSafeNormal(), View.Vector());
        if (Dot < 0.992f) continue;
        const float PerpDist = FMath::PointDistToLine(Target, View.Vector(), Eye);
        if (PerpDist < BestPerpDist)
        {
            FHitResult Cover;
            if (GetWorld()->LineTraceSingleByChannel(Cover, Eye, Target, ECC_Visibility, Params) && Cover.GetActor() != Actor
                && Cover.Distance + 12.f < Delta.Size()) continue;
            BestPerpDist = PerpDist;
            BestIndex = Idx;
        }
    }
    return BestIndex;
}

AHazardContainmentBox* UAirportDoorInput::FindAimedHazardBox() const
{
    if (!Controller.IsValid() || bEntranceFading || bHiding || CarriedHazardBox.IsValid() || !GetWorld()) return nullptr;
    FVector Eye;
    FRotator View;
    Controller->GetPlayerViewPoint(Eye, View);

    AHazardContainmentBox* Box = TruckHazardBox.Get();
    if (!Box || !Box->CanInteract_Implementation(Controller->GetPawn()))
    {
        return nullptr;
    }

    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(HazardBoxExact), true, Controller->GetPawn());
    if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + View.Vector() * 250.f, ECC_Visibility, Params))
    {
        if (Hit.GetActor() == Box)
        {
            return Box;
        }
    }

    const FVector Target = Box->GetComponentsBoundingBox(true).GetCenter();
    const FVector Delta = Target - Eye;
    if (Delta.SizeSquared() > FMath::Square(240.f) || FVector::DotProduct(Delta.GetSafeNormal(), View.Vector()) < 0.985f)
    {
        return nullptr;
    }
    if (FMath::PointDistToLine(Target, View.Vector(), Eye) > 22.f)
    {
        return nullptr;
    }
    return Box;
}

bool UAirportDoorInput::PickUpGear(int32 GearIndex)
{
    if (!PlayerInventory || !WorldGearPickups.IsValidIndex(GearIndex)) return false;
    EnsureRuntimeItemDefinitions();
    const FName Id = WorldGearPickups[GearIndex].ItemId;

    if (Id == TEXT("HazmatSuit"))
    {
        if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
        {
            if (Psych->IsWearingHazmatSuit())
            {
                Psych->ToggleHazmatSuit();
                return false;
            }
            Psych->ToggleHazmatSuit();
            AirportAudio::Play(this, TEXT("Cloth"), .9f);
        }
        if (AStaticMeshActor* Actor = WorldGearPickups[GearIndex].Actor.Get())
        {
            Actor->Destroy();
        }
        WorldGearPickups.RemoveAtSwap(GearIndex);
        return true;
    }

    const TObjectPtr<ULostAndFoundItemDefinition>* FoundDef = RuntimeItemDefinitions.Find(Id);
    if (!FoundDef || !FoundDef->Get()) return false;

    bool bUnbound = false;
    if (!AirportHotbar::Add(*PlayerInventory, FoundDef->Get(), bUnbound))
    {
        AirportNotice::Show(this, 402, 2.f, FColor(205, 197, 180), TEXT("소지품 9칸이 가득 찼습니다. [G]로 장비를 내려놓으세요."));
        return false;
    }
    if (bUnbound)
    {
        AirportNotice::Show(this, 402, 3.f, FColor(220, 210, 185), TEXT("핫키가 가득 차 업무 수첩에만 넣었습니다. [Tab]에서 핫키를 바꿀 수 있습니다."));
    }

    if (AStaticMeshActor* Actor = WorldGearPickups[GearIndex].Actor.Get())
    {
        Actor->Destroy();
    }
    WorldGearPickups.RemoveAtSwap(GearIndex);
    AirportAudio::Play(this, TEXT("Pickup"), .8f, FMath::FRandRange(.94f, 1.06f));
    SyncUMGHUD();
    return true;
}

void UAirportDoorInput::SpawnDroppedGear(ULostAndFoundItemDefinition* ItemDef, const FVector& WorldLocation, const FRotator& WorldRotation)
{
    if (!ItemDef || !GetWorld()) return;

    const TCHAR* MeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");
    if (ItemDef->ItemId == TEXT("Flashlight"))
    {
        MeshPath = TEXT("/Game/Airport/Current/Props/SovietGear/SM_Flashlight_Pickup.SM_Flashlight_Pickup");
    }
    else if (ItemDef->ItemId == TEXT("Detector"))
    {
        MeshPath = TEXT("/Game/Airport/Current/SearchFurniture/Orders/FieldTools/SM_FieldDetector.SM_FieldDetector");
    }
    else if (ItemDef->ItemId == TEXT("Purifier"))
    {
        MeshPath = TEXT("/Game/Airport/Current/SearchFurniture/Orders/FieldTools/SM_FieldPurifier.SM_FieldPurifier");
    }
    else if (ItemDef->ItemId == TEXT("Medicine"))
    {
        MeshPath = TEXT("/Game/Airport/Current/Props/SovietGear/SM_PsychMedicine.SM_PsychMedicine");
    }
    else if (ItemDef->ItemId == TEXT("RadDeconKit"))
    {
        MeshPath = TEXT("/Game/Airport/Current/Props/SovietGear/SM_RadDeconKit.SM_RadDeconKit");
    }
    else if (ItemDef->ItemId == TEXT("HazmatSuit"))
    {
        MeshPath = TEXT("/Game/Airport/Current/Props/SovietGear/SM_HazmatSuit.SM_HazmatSuit");
    }

    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AStaticMeshActor* PickupActor = GetWorld()->SpawnActor<AStaticMeshActor>(WorldLocation, WorldRotation, SpawnParams);
    if (!PickupActor) return;
    if (UStaticMeshComponent* MeshComp = PickupActor->GetStaticMeshComponent())
    {
        MeshComp->SetMobility(EComponentMobility::Movable);
        if (UStaticMesh* LoadedMesh = LoadObject<UStaticMesh>(nullptr, MeshPath))
        {
            MeshComp->SetStaticMesh(LoadedMesh);
        }
        FVector SpawnScale(1.35f);
        if (ItemDef->ItemId == TEXT("Flashlight")) SpawnScale = FVector(1.15f);
        else if (ItemDef->ItemId == TEXT("Medicine")) SpawnScale = FVector(125.f);
        else if (ItemDef->ItemId == TEXT("RadDeconKit")) SpawnScale = FVector(115.f);
        else if (ItemDef->ItemId == TEXT("HazmatSuit")) SpawnScale = FVector(110.f);
        MeshComp->SetWorldScale3D(SpawnScale);
        if (ItemDef->ItemId == TEXT("Detector") || ItemDef->ItemId == TEXT("Purifier"))
            PickupActor->SetActorRotation(WorldRotation.Quaternion() * FQuat::FindBetweenNormals(FVector(0.f, -1.f, 0.f), FVector::UpVector));
        const FBoxSphereBounds Resting = MeshComp->CalcBounds(MeshComp->GetComponentTransform());
        PickupActor->AddActorWorldOffset(FVector(0.f, 0.f, WorldLocation.Z - (Resting.Origin.Z - Resting.BoxExtent.Z)));
        MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        MeshComp->SetCollisionResponseToAllChannels(ECR_Ignore);
        MeshComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

        UPointLightComponent* Glint = NewObject<UPointLightComponent>(PickupActor);
        Glint->SetupAttachment(MeshComp);
        Glint->SetAbsolute(false, false, true);
        Glint->SetWorldLocation(WorldLocation + FVector(0.f, 0.f, 20.f));
        Glint->SetIntensityUnits(ELightUnits::Candelas);
        Glint->SetIntensity(2.4f);
        Glint->SetAttenuationRadius(90.f);
        Glint->SetCastShadows(false);
        Glint->SetIndirectLightingIntensity(0.f);
        if (ItemDef->ItemId == TEXT("Flashlight"))
        {
            Glint->SetLightColor(FLinearColor(0.85f, 0.94f, 1.f));
        }
        else if (ItemDef->ItemId == TEXT("Detector"))
        {
            Glint->SetLightColor(FLinearColor(0.95f, 0.68f, 0.22f));
        }
        else if (ItemDef->ItemId == TEXT("Medicine"))
        {
            Glint->SetLightColor(FLinearColor(0.28f, 0.95f, 0.48f));
        }
        else if (ItemDef->ItemId == TEXT("RadDeconKit"))
        {
            Glint->SetLightColor(FLinearColor(0.22f, 0.95f, 0.92f));
        }
        else if (ItemDef->ItemId == TEXT("HazmatSuit"))
        {
            Glint->SetLightColor(FLinearColor(0.95f, 0.85f, 0.22f));
        }
        else
        {
            Glint->SetLightColor(FLinearColor(0.28f, 0.78f, 1.f));
        }
        Glint->RegisterComponent();
    }

    FWorldGearPickup Entry;
    Entry.ItemId = ItemDef->ItemId;
    Entry.DisplayName = ItemDef->DisplayName.IsEmpty() ? ItemDef->ItemId.ToString() : ItemDef->DisplayName.ToString();
    Entry.Actor = PickupActor;
    WorldGearPickups.Add(Entry);
}

void UAirportDoorInput::PickUpHazardBox(AHazardContainmentBox* Box)
{
    if (!Box || !PlayerCamera.IsValid() || CarriedHazardBox.IsValid()) return;
    if (PlayerInventory)
    {
        PlayerInventory->Unequip();
    }
    CarriedHazardBox = Box;
    AirportAudio::Play(this, TEXT("Pickup"), .9f, .6f);
    Box->PickUpBox(PlayerCamera.Get(), HazardCrateCarryOffset, HazardBoxCarryTilt);
    RefreshEquippedVisuals();
    SyncUMGHUD();
}

void UAirportDoorInput::DropCarriedBox()
{
    AHazardContainmentBox* Box = CarriedHazardBox.Get();
    if (!Box) return;
    const FVector DropLoc = ComputeGroundDropLocation(95.f);
    const FRotator DropRot(0.f, Controller.IsValid() ? Controller->GetControlRotation().Yaw : 0.f, 0.f);
    Box->DropBox(DropLoc, DropRot);
    AirportAudio::Play(this, TEXT("Pickup"), 1.f, .5f);
    CarriedHazardBox.Reset();
    RefreshEquippedVisuals();
    SyncUMGHUD();
}

FVector UAirportDoorInput::ComputeGroundDropLocation(float ForwardDistance) const
{
    if (!Controller.IsValid() || !Controller->GetPawn() || !GetWorld())
    {
        return FVector::ZeroVector;
    }
    const APawn* Pawn = Controller->GetPawn();
    FVector Eye;
    FRotator View;
    Controller->GetPlayerViewPoint(Eye, View);
    const FVector FlatForward = FRotator(0.f, View.Yaw, 0.f).Vector();
    FVector Candidate = Pawn->GetActorLocation() + FlatForward * ForwardDistance;

    FHitResult WallHit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(DropTrace), false, Pawn);
    if (GetWorld()->LineTraceSingleByChannel(WallHit, Eye, Eye + FlatForward * ForwardDistance, ECC_Visibility, Params))
    {
        Candidate = WallHit.ImpactPoint - FlatForward * 24.f;
    }
    FHitResult GroundHit;
    if (GetWorld()->LineTraceSingleByChannel(GroundHit, Candidate + FVector(0.f, 0.f, 60.f), Candidate - FVector(0.f, 0.f, 240.f), ECC_Visibility, Params))
    {
        return GroundHit.ImpactPoint + FVector(0.f, 0.f, 2.f);
    }
    return Candidate;
}

FName UAirportDoorInput::GetEquippedItemId() const
{
    if (!PlayerInventory || CarriedHazardBox.IsValid()) return NAME_None;
    const ULostAndFoundItemDefinition* Def = PlayerInventory->GetEquippedItemDefinition();
    return Def ? Def->ItemId : NAME_None;
}

bool UAirportDoorInput::IsFlashlightEquipped() const
{
    return GetEquippedItemId() == TEXT("Flashlight");
}

bool UAirportDoorInput::IsDetectorEquipped() const
{
    return GetEquippedItemId() == TEXT("Detector");
}

bool UAirportDoorInput::IsPurifierEquipped() const
{
    return GetEquippedItemId() == TEXT("Purifier");
}

bool UAirportDoorInput::IsMedicineEquipped() const
{
    return GetEquippedItemId() == TEXT("Medicine");
}

void UAirportDoorInput::RefreshEquippedVisuals()
{
    int32 NewToolSlot = 0;
    if (!CarriedHazardBox.IsValid())
    {
        if (IsDetectorEquipped()) NewToolSlot = 1;
        else if (IsPurifierEquipped()) NewToolSlot = 2;
    }
    ToolSlot = NewToolSlot;
    if (UStaticMeshComponent* View = FieldView.Get())
    {
        View->SetStaticMesh((ToolSlot && FieldMeshes.IsValidIndex(ToolSlot - 1)) ? FieldMeshes[ToolSlot - 1].Get() : nullptr);
    }
    FieldDraw = 1.f;
    FieldPulse = 0.f;
    if (auto* Needle = DetectorNeedle.Get())
    {
        DetectorNeedleYaw = DetectorNeedleRest;
        Needle->SetRelativeRotation(FRotator(0.f, DetectorNeedleYaw, 0.f));
    }
    if (auto* Light = FieldLamp.Get()) Light->SetIntensity(0.f);
    UpdateFlashlightVisibility();
}

void UAirportDoorInput::SyncUMGHUD()
{
    AirportHotbar::Prune(PlayerInventory);
    if (!ActiveUMGHUD.IsValid() && GetWorld())
    {
        TArray<UUserWidget*> FoundWidgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), FoundWidgets, ULostAndFoundHUDWidget::StaticClass(), false);
        if (FoundWidgets.Num() > 0)
        {
            ActiveUMGHUD = Cast<ULostAndFoundHUDWidget>(FoundWidgets[0]);
        }
    }
    ULostAndFoundHUDWidget* HUD = ActiveUMGHUD.Get();
    if (!HUD) return;
    if (PlayerInventory)
    {
        TArray<FLOFInventorySlot> Hotkeys;
        for (int32 Key = 0; Key < AirportHotbar::KeyCount; ++Key)
        {
            const int32 Cell = AirportHotbar::CellOf(PlayerInventory, AirportHotbar::KeyBase + Key);
            Hotkeys.Add(Cell != INDEX_NONE ? PlayerInventory->GetSlots()[Cell] : FLOFInventorySlot());
        }
        HUD->RefreshInventory(Hotkeys, AirportHotbar::KeyOf(PlayerInventory->GetEquippedSlotIndex()));
    }
    const bool bCarrying = CarriedHazardBox.IsValid();
    const bool bSealed = bCarrying && CarriedHazardBox->IsSealed();
    HUD->SetCarriedBoxState(bCarrying, bSealed, bSealed ? FText::FromString(CarriedHazardBox->SealedItemName) : FText::GetEmpty());
    HUD->SetHeadlampState(bHeadlampOn);
    HUD->SetFlashlightState(IsFlashlightEquipped(), IsFlashlightEquipped() && bFlashlightOn);
}

void UAirportDoorInput::UseRecovery(int32 I)
{
    if (!RecoveryItems.IsValidIndex(I)) return;
    if (I==0 && !bPurified)
    {
        if (bInspected && IsPurifierEquipped() && !CarriedHazardBox.IsValid())
        {
            StartSkillCheckTask(ESkillCheckTaskType::PurifyItem, TEXT("유실물 영적 정화"), I);
        }
        return;
    }
    if (I == 0)
    {
        if (CarriedHazardBox.IsValid() && !CarriedHazardBox->IsSealed())
        {
            if (AStaticMeshActor* Actor = RecoveryItems[I].Actor.Get())
            {
                Actor->SetActorHiddenInGame(true);
            }
            CarriedHazardBox->SealItem(I, RecoveryItems[I].Name, RecoveryItems[I].Actor.Get());
            RecoveryItems[I].State = ERecoveryState::Held;
            PlayFieldAction(2, FLinearColor(.18f, .85f, .72f));
            SyncUMGHUD();
            if (UAirportPsychologySubsystem* Psych = GetWorld()->GetSubsystem<UAirportPsychologySubsystem>())
            {
                Psych->GrantAnomalyGrace(5.5f);
            }
        }
        return;
    }
    if (AStaticMeshActor* Actor = RecoveryItems[I].Actor.Get())
    {
        Actor->SetActorHiddenInGame(true);
    }
    RecoveryItems[I].State=ERecoveryState::Held;
    AirportAudio::Play(this, TEXT("Pickup"), .8f);
}

AActor* UAirportDoorInput::FindAimedMainSystemInteractable(const FVector& Start, const FVector& Direction, const APawn* Pawn) const
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(MainSystemInteractable), false, Pawn);
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Direction * UAirportGameConfig::Get()->DoorInteractionRange, ECC_Visibility, Params))
    {
        return nullptr;
    }
    AActor* HitActor = Hit.GetActor();
    if (IsValid(HitActor) && HitActor->GetClass()->ImplementsInterface(ULostAndFoundInteractable::StaticClass()) &&
        ILostAndFoundInteractable::Execute_CanInteract(HitActor, const_cast<APawn*>(Pawn)))
    {
        return HitActor;
    }
    return nullptr;
}

void UAirportDoorInput::HandleMainSystemGameEnded(bool bPlayerWon, const FText& Message)
{
    if (bUsingMainSystemCharacter)
    {
        return;
    }
    bMainSystemGameEnded = true;
    CloseInventory();
    CloseDevMenu();
    CancelSkillCheckTask(false);
    LeaveHiding(true);
    CancelEntrance();
    SetInteractionPrompt();
    AirportNotice::Show(this, -1, 8.f, bPlayerWon ? FColor::Green : FColor::Red,
        FString::Printf(TEXT("[%s] %s"), bPlayerWon ? TEXT("회수 완료") : TEXT("임무 실패"), *Message.ToString()));
    if (Controller.IsValid())
    {
        Controller->SetShowMouseCursor(true);
        Controller->SetIgnoreMoveInput(true);
        Controller->SetIgnoreLookInput(true);
        Controller->SetInputMode(FInputModeUIOnly());
    }
}

