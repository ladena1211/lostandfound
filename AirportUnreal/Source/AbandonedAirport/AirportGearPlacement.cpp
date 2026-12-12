#include "AirportDoor.h"
#include "AirportDoorInternal.h"
#include "AirportGameConfig.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "MainSystem/LostAndFoundItemDefinition.h"

namespace AirportPlaces
{
struct FZone { const TCHAR* Name; FVector Center; };
const FZone Zones[] = {
    { TEXT("분실물 보관소"), FVector(1110.f, -193.f, 120.f) }, { TEXT("정비·설비 복도"), FVector(2098.f, 64.f, 120.f) },
    { TEXT("직원 연결 복도"), FVector(-47.f, 198.f, 120.f) }, { TEXT("수하물 분류장"), FVector(-1877.f, 781.f, 160.f) },
    { TEXT("직원 전용 복도"), FVector(-73.f, 1115.f, 120.f) }, { TEXT("직원 탈의실"), FVector(61.f, 1560.f, 120.f) },
    { TEXT("직원 휴게실"), FVector(970.f, 1508.f, 120.f) }, { TEXT("보안검색대"), FVector(953.f, -739.f, 120.f) },
    { TEXT("전기실"), FVector(1549.f, 996.f, 120.f) }, { TEXT("비상 서비스 출구"), FVector(2700.f, 1071.f, 120.f) },
    { TEXT("사무실·관찰실"), FVector(1782.f, -342.f, 120.f) } };

struct FSurface { FVector Center; FVector2D Spread; };
const FSurface Surfaces[] = {
    { FVector(1879.f, -205.f, 76.f), FVector2D(26.f, 50.f) },   // office desk
    { FVector(1448.f, 1018.f, 92.f), FVector2D(18.f, 60.f) },   // electrical workbench
    { FVector(970.f, 1508.f, 77.f), FVector2D(80.f, 26.f) },    // break room table
    { FVector(1837.f, -391.f, 92.f), FVector2D(18.f, 60.f) },   // shift room workbench
    { FVector(2225.f, 188.f, 78.f), FVector2D(18.f, 22.f) } };  // service cart

FVector StorageCenter(const AAirportDoor& Door)
{
    return Door.Leaves[0].Motion(0.f).TransformPosition(Door.Leaves[0].BoxCenter);
}
}

using namespace AirportPlaces;

FString UAirportDoorInput::DescribeZone(const FVector& Location)
{
    const FZone* Best = &Zones[0];
    for (const FZone& Zone : Zones)
        if (FVector::DistSquared2D(Zone.Center, Location) < FVector::DistSquared2D(Best->Center, Location)) Best = &Zone;
    return Best->Name;
}

namespace AirportStorage
{
struct FSpace
{
    FVector Floor = FVector::ZeroVector;
    FVector2D Half = FVector2D::ZeroVector;
};

bool Measure(const AAirportDoor& Door, FSpace& Out)
{
    const UWorld* World = Door.GetWorld();
    if (!World || Door.Leaves.IsEmpty()) return false;
    const FAirportDoorLeaf& Leaf = Door.Leaves[0];
    if (Door.ActorHasTag(TEXT("SearchDrawer")))
    {
        if (!Leaf.Pieces.IsValidIndex(0) || !IsValid(Leaf.Pieces[0])) return false;
        const FBox Box = Leaf.Pieces[0]->GetComponentsBoundingBox(true);
        const FVector Extent = Box.GetExtent();
        Out.Floor = FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z + 1.5f);
        Out.Half = FVector2D(Extent.X - 3.f, Extent.Y - 3.f);
        return true;
    }

    const FVector Center = StorageCenter(Door);
    const bool bThinX = Leaf.BoxExtent.X < Leaf.BoxExtent.Y;
    const FVector Through = bThinX ? FVector::ForwardVector : FVector::RightVector;
    const FVector Across = bThinX ? FVector::RightVector : FVector::ForwardVector;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(StorageMeasure), true);
    const auto Reach = [&](const FVector& From, const FVector& Direction, float Range)
    {
        FHitResult Hit;
        return World->LineTraceSingleByChannel(Hit, From, From + Direction * Range, ECC_Visibility, Query) ? static_cast<float>(Hit.Distance) : -1.f;
    };
    for (const float Side : { 1.f, -1.f })
    {
        const FVector Inward = Through * Side;
        const FVector Probe = Center + Inward * 22.f;
        const float Left = Reach(Probe, -Across, 40.f);
        const float Right = Reach(Probe, Across, 40.f);
        const float Back = Reach(Center + Inward * 6.f, Inward, 80.f);
        const float Down = Reach(Probe, -FVector::UpVector, 160.f);
        if (Left < 0.f || Right < 0.f || Back < 0.f || Down < 0.f) continue;
        constexpr float Front = 5.f;
        const float Depth = 6.f + Back - Front;
        const float Width = Left + Right;
        Out.Floor = Center + Inward * (Front + Depth * .5f) + Across * (Right - Left) * .5f;
        Out.Floor.Z = Probe.Z - Down + .5f;
        const float HalfDepth = FMath::Max(Depth * .5f - 2.f, 1.f);
        const float HalfWidth = FMath::Max(Width * .5f - 2.f, 1.f);
        Out.Half = bThinX ? FVector2D(HalfDepth, HalfWidth) : FVector2D(HalfWidth, HalfDepth);
        return true;
    }
    return false;
}

void Seat(AStaticMeshActor& Item, const AAirportDoor& Door)
{
    FSpace Space;
    UStaticMeshComponent* Mesh = Item.GetStaticMeshComponent();
    if (!Mesh || !Measure(Door, Space)) return;
    const auto Bounds = [Mesh] { return Mesh->CalcBounds(Mesh->GetComponentTransform()); };
    const auto Overhang = [&](const FBoxSphereBounds& Box)
    {
        return FMath::Max(0.f, static_cast<float>(Box.BoxExtent.X - Space.Half.X)) + FMath::Max(0.f, static_cast<float>(Box.BoxExtent.Y - Space.Half.Y));
    };
    if (Overhang(Bounds()) > 0.f)
    {
        const FQuat Start = Item.GetActorQuat();
        FQuat Best = Start;
        float Least = Overhang(Bounds());
        for (int32 Step = 1; Step < 12; ++Step)
        {
            const FQuat Turn = FQuat(FVector::UpVector, FMath::DegreesToRadians(15.f * Step)) * Start;
            Item.SetActorRotation(Turn);
            const float Out = Overhang(Bounds());
            if (Out < Least) { Least = Out; Best = Turn; }
        }
        Item.SetActorRotation(Best);
    }
    const FBoxSphereBounds Box = Bounds();
    const FVector2D Slack(FMath::Max(0., Space.Half.X - Box.BoxExtent.X), FMath::Max(0., Space.Half.Y - Box.BoxExtent.Y));
    const FVector Target = Space.Floor + FVector(FMath::FRandRange(-.5, .5) * Slack.X, FMath::FRandRange(-.5, .5) * Slack.Y, 0.);
    Item.AddActorWorldOffset(FVector(Target.X - Box.Origin.X, Target.Y - Box.Origin.Y, Target.Z - (Box.Origin.Z - Box.BoxExtent.Z)));
}
}

bool UAirportDoorInput::FindStorageSpot(const AAirportDoor& Door, FVector& OutLocation) const
{
    AirportStorage::FSpace Space;
    if (!AirportStorage::Measure(Door, Space)) return false;
    OutLocation = Space.Floor;
    return true;
}

bool UAirportDoorInput::IsStorageInUse(const AAirportDoor* Door) const
{
    for (const FRecoveryItem& Item : RecoveryItems) if (Item.Container.Get() == Door && Item.State == ERecoveryState::Missing) return true;
    for (const FWorldGearPickup& Pickup : WorldGearPickups) if (Pickup.Container.Get() == Door) return true;
    return IsTrapStorage(Door);
}

bool UAirportDoorInput::PlaceGearInside(ULostAndFoundItemDefinition* Item, int32 Kinds)
{
    if (!Item || !GetWorld()) return false;
    UWorld& World = *GetWorld();
    const auto FarFromGear = [&](const FVector& Location)
    {
        for (const FWorldGearPickup& Pickup : WorldGearPickups)
            if (Pickup.Actor.IsValid() && FVector::DistSquared(Pickup.Actor->GetActorLocation(), Location) < FMath::Square(260.f)) return false;
        return true;
    };

    TArray<int32> Order;
    for (const int32 Kind : { int32(PlaceStorage), int32(PlaceSurface), int32(PlaceFloor) })
        if (Kinds & Kind) Order.Insert(Kind, FMath::RandRange(0, Order.Num()));
    for (const int32 Kind : Order)
    {
        if (Kind == PlaceStorage)
        {
            TMap<FString, TArray<AAirportDoor*>> Rooms;
            for (const TWeakObjectPtr<AAirportDoor>& Weak : InteractionDoors)
            {
                AAirportDoor* Door = Weak.Get();
                if (Door && Door->ActorHasTag(TEXT("SearchDrawer")) && (Item->ItemId != TEXT("Medicine") || Door->Leaves.IsEmpty() || Door->Leaves[0].BoxExtent.Z < 6.f)) continue;
                if (Door && !Door->Leaves.IsEmpty() && (Door->ActorHasTag(TEXT("SearchCabinet")) || Door->ActorHasTag(TEXT("SearchDrawer")))
                    && !IsStorageInUse(Door) && FarFromGear(StorageCenter(*Door))) Rooms.FindOrAdd(DescribeZone(StorageCenter(*Door))).Add(Door);
            }
            if (Rooms.IsEmpty()) continue;
            TArray<FString> Names;
            Rooms.GetKeys(Names);
            const TArray<AAirportDoor*>& Room = Rooms[Names[FMath::RandHelper(Names.Num())]];
            AAirportDoor* Door = Room[FMath::RandHelper(Room.Num())];
            FVector Spot;
            if (!FindStorageSpot(*Door, Spot)) continue;
            SpawnDroppedGear(Item, Spot, FRotator(Door->ActorHasTag(TEXT("SearchDrawer")) ? 90.f : 0.f, FMath::FRandRange(-20.f, 20.f), 0.f));
            FWorldGearPickup& Pickup = WorldGearPickups.Last();
            Pickup.Container = Door;
            AStaticMeshActor* Actor = Pickup.Actor.Get();
            if (Actor) AirportStorage::Seat(*Actor, *Door);
            if (UPointLightComponent* Glint = Actor ? Actor->FindComponentByClass<UPointLightComponent>() : nullptr) Glint->DestroyComponent();
            if (Actor && Door->ActorHasTag(TEXT("SearchDrawer")) && Door->Leaves[0].Pieces.IsValidIndex(0) && IsValid(Door->Leaves[0].Pieces[0]))
                Actor->AttachToActor(Door->Leaves[0].Pieces[0], FAttachmentTransformRules::KeepWorldTransform);
            return true;
        }
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(GearPlace), true);
        for (int32 Try = 0; Try < 30; ++Try)
        {
            FHitResult Hit;
            if (Kind == PlaceSurface)
            {
                const FSurface& Surface = Surfaces[FMath::RandHelper(UE_ARRAY_COUNT(Surfaces))];
                const FVector Top = Surface.Center + FVector(FMath::FRandRange(-1.f, 1.f) * Surface.Spread.X, FMath::FRandRange(-1.f, 1.f) * Surface.Spread.Y, 0.f);
                if (!World.LineTraceSingleByChannel(Hit, Top + FVector(0, 0, 45.f), Top - FVector(0, 0, 30.f), ECC_Visibility, Query)) continue;
                if (FMath::Abs(Hit.ImpactPoint.Z - Surface.Center.Z) > 16.f) continue;
            }
            else
            {
                const FVector Start = Zones[FMath::RandHelper(UE_ARRAY_COUNT(Zones))].Center;
                const FVector Direction = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector();
                FHitResult Wall;
                if (!World.LineTraceSingleByChannel(Wall, Start, Start + Direction * 620.f, ECC_Visibility, Query) || Wall.bStartPenetrating || Wall.Distance < 130.f
                    || FMath::Abs(Wall.ImpactNormal.Z) > .2f) continue;
                const FVector Beside = Wall.ImpactPoint + Wall.ImpactNormal * 42.f;
                if (!World.LineTraceSingleByChannel(Hit, Beside, Beside - FVector(0, 0, 260.f), ECC_Visibility, Query) || Hit.ImpactPoint.Z > 40.f) continue;
            }
            const FVector Spot = Hit.ImpactPoint;
            if (Hit.bStartPenetrating || Hit.ImpactNormal.Z < .95f || !FarFromGear(Spot)) continue;
            if (World.OverlapBlockingTestByChannel(Spot + FVector(0, 0, 20.f), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(11.f), Query)) continue;
            SpawnDroppedGear(Item, Spot + FVector(0, 0, 1.5f), FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));
            return true;
        }
    }
    return false;
}

void UAirportDoorInput::PlanGear()
{
    EnsureRuntimeItemDefinitions();
    TruckGear.Reset();
    GearMemo.Reset();
    const UAirportGameConfig& Config = *UAirportGameConfig::Get();
    if (!Config.bRandomizeGear)
    {
        TruckGear = { TEXT("Detector"), TEXT("Purifier"), TEXT("Medicine"), TEXT("RadDeconKit") };
        const TObjectPtr<ULostAndFoundItemDefinition>* Suit = RuntimeItemDefinitions.Find(TEXT("HazmatSuit"));
        if (Config.bSpawnHazmatAtTruck || !Suit || !PlaceGearInside(Suit->Get(), PlaceFloor)) TruckGear.Add(TEXT("HazmatSuit"));
        return;
    }
    const auto Inside = [&](const TCHAR* Id, int32 Kinds)
    {
        const TObjectPtr<ULostAndFoundItemDefinition>* Item = RuntimeItemDefinitions.Find(Id);
        return Item && PlaceGearInside(Item->Get(), Kinds);
    };

    TruckGear.Append({ FName(TEXT("Detector")), FName(TEXT("Purifier")) });
    TruckGear.Add(FMath::RandBool() ? TEXT("Medicine") : TEXT("RadDeconKit"));
    for (int32 Extra = FMath::RandRange(1, 2); Extra > 0; --Extra) Inside(TEXT("Medicine"), PlaceStorage | PlaceSurface);
    for (int32 Extra = FMath::RandRange(1, 2); Extra > 0; --Extra) Inside(TEXT("RadDeconKit"), PlaceStorage | PlaceSurface | PlaceFloor);
    const bool bSuitAtTruck = Config.bSpawnHazmatAtTruck && FMath::FRand() < .30f;
    if (bSuitAtTruck || !Inside(TEXT("HazmatSuit"), PlaceFloor | PlaceSurface)) TruckGear.Add(TEXT("HazmatSuit"));

    for (const FWorldGearPickup& Pickup : WorldGearPickups)
    {
        if (!Pickup.Actor.IsValid()) continue;
        const FVector Location = Pickup.Actor->GetActorLocation();
        UE_LOG(LogTemp, Display, TEXT("Airport gear: %s at %s (%s%s)"), *Pickup.ItemId.ToString(), *Location.ToCompactString(),
            *DescribeZone(Location), Pickup.Container.IsValid() ? TEXT(", storage") : TEXT(""));
    }
}
