#include "AirportDoor.h"
#include "AirportAtmosphere.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

FTransform FAirportDoorLeaf::Motion(float Alpha) const
{
    const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(ClosedYaw + (OpenYaw - ClosedYaw) * SwingSign * Alpha));
    return FTransform(Rotation, Pivot - Rotation.RotateVector(Pivot) + FMath::Lerp(ClosedOffset, OpenOffset, Alpha));
}

AAirportDoor::AAirportDoor()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("DoorOrigin")));
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void AAirportDoor::BeginPlay()
{
    Super::BeginPlay();
    for (FAirportDoorLeaf& Leaf : Leaves)
    {
        for (AActor* Piece : Leaf.Pieces)
        {
            Leaf.RestTransforms.Add(IsValid(Piece) ? Piece->GetActorTransform() : FTransform::Identity);
            if (!IsValid(Piece))
            {
                continue;
            }
            if (USceneComponent* Root = Piece->GetRootComponent())
            {
                Root->SetMobility(EComponentMobility::Movable);
            }
            Piece->SetActorEnableCollision(false);
        }
        Leaf.Barrier = NewObject<UBoxComponent>(this);
        Leaf.Barrier->SetBoxExtent(Leaf.BoxExtent);
        Leaf.Barrier->SetCollisionObjectType(ECC_WorldDynamic);
        Leaf.Barrier->SetCollisionResponseToAllChannels(ECR_Ignore);
        Leaf.Barrier->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
        Leaf.Barrier->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
        Leaf.Barrier->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Leaf.Barrier->SetCanEverAffectNavigation(false);
        Leaf.Barrier->RegisterComponent();
    }
    bOpening = bStartsOpen;
    Progress = bStartsOpen ? 1 : 0;
    ApplyMotion(Progress);
    if (UAirportDoorInput* DoorInput = GetWorld()->GetSubsystem<UAirportDoorInput>())
    {
        DoorInput->RegisterDoor(this);
    }
}

void AAirportDoor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UAirportDoorInput* DoorInput = GetWorld()->GetSubsystem<UAirportDoorInput>())
    {
        DoorInput->UnregisterDoor(this);
    }
    Super::EndPlay(EndPlayReason);
}

void AAirportDoor::Toggle(const FVector& Eye, const FVector& Aim)
{
    if (bTransitionsBetweenSpaces)
    {
        return;
    }
    if (!bOpening && Progress == 0.f && !ActorHasTag(TEXT("SearchCabinet")))
    {
        for (FAirportDoorLeaf& Leaf : Leaves)
        {
            const float Sweep = Leaf.OpenYaw - Leaf.ClosedYaw;
            if (FMath::IsNearlyZero(Sweep)) continue;
            const FVector ClosedCenter = Leaf.Motion(0.f).TransformPosition(Leaf.BoxCenter);
            const FVector Radius = ClosedCenter - (Leaf.Pivot + Leaf.ClosedOffset);
            const FVector PushNormal = FVector::CrossProduct(FVector::UpVector, Radius).GetSafeNormal()
                * FMath::Sign(Sweep);
            const double Side = FVector::DotProduct(ClosedCenter - Eye, PushNormal);
            const double Direction = FMath::Abs(Side) > 1.0 ? Side : FVector::DotProduct(Aim, PushNormal);
            Leaf.SwingSign = Direction < 0.0 ? -1.f : 1.f;
        }
    }
    SetOpening(!bOpening);
}

void AAirportDoor::SetOpening(bool bOpen, float InRestProgress)
{
    if (bOpening == bOpen && RestProgress == InRestProgress) return;
    if (HasActorBegunPlay()) AirportAudio::DoorMoved(*this, bOpen);
    bOpening = bOpen;
    RestProgress = InRestProgress;
    bWaitingForPawnClear = false;
    SetActorTickEnabled(true);
}

bool AAirportDoor::IsExteriorSide(const FVector& Position) const
{
    const FVector Midpoint = (ExteriorArrival + InteriorArrival) * .5f;
    return FVector::DotProduct(Position - Midpoint, ExteriorArrival - InteriorArrival) > 0;
}

bool AAirportDoor::IsBlocked(float Alpha) const
{
    for (const FAirportDoorLeaf& Leaf : Leaves)
    {
        const FTransform Motion = Leaf.Motion(Alpha);
        const FCollisionObjectQueryParams Obstructions(ECC_TO_BITFIELD(ECC_Pawn) | ECC_TO_BITFIELD(ECC_PhysicsBody));
        if (GetWorld()->OverlapAnyTestByObjectType(Motion.TransformPosition(Leaf.BoxCenter), Motion.GetRotation(),
            Obstructions, FCollisionShape::MakeBox(Leaf.BoxExtent)))
        {
            return true;
        }
    }
    return false;
}

void AAirportDoor::ApplyMotion(float Alpha)
{
    const bool bBlockPawn = (Alpha < 0.88f) && !bWaitingForPawnClear;
    for (FAirportDoorLeaf& Leaf : Leaves)
    {
        const FTransform Motion = Leaf.Motion(Alpha);
        for (int32 Index = 0; Index < Leaf.Pieces.Num(); ++Index)
        {
            if (IsValid(Leaf.Pieces[Index]) && Leaf.RestTransforms.IsValidIndex(Index))
            {
                Leaf.Pieces[Index]->SetActorTransform(Leaf.RestTransforms[Index] * Motion, false, nullptr, ETeleportType::TeleportPhysics);
            }
        }
        if (Leaf.Barrier)
        {
            Leaf.Barrier->SetCollisionResponseToChannel(ECC_Pawn, bBlockPawn ? ECR_Block : ECR_Ignore);
            Leaf.Barrier->SetWorldLocationAndRotation(Motion.TransformPosition(Leaf.BoxCenter), Motion.GetRotation());
        }
    }
}

void AAirportDoor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bWaitingForPawnClear)
    {
        const float RestAlpha = FMath::SmoothStep(0.f, 1.f, RestProgress);
        if (!IsBlocked(RestAlpha))
        {
            bWaitingForPawnClear = false;
            ApplyMotion(RestAlpha);
            SetActorTickEnabled(false);
        }
        return;
    }
    const float Target = bOpening ? 1.f : RestProgress;
    float Remaining = FMath::Min(DeltaSeconds * 2.35f, 0.25f);
    bool bReachedTarget = false;
    while (Remaining > UE_KINDA_SMALL_NUMBER)
    {
        const float Step = FMath::Min(Remaining, 0.025f);
        Progress = FMath::FInterpConstantTo(Progress, Target, Step, 1.f);
        if (FMath::IsNearlyEqual(Progress, Target))
        {
            Progress = Target;
            bReachedTarget = true;
            break;
        }
        Remaining -= Step;
    }
    const float Alpha = FMath::SmoothStep(0.f, 1.f, Progress);
    if (bReachedTarget)
    {
        if (!bOpening && IsBlocked(Alpha))
        {
            bWaitingForPawnClear = true;
            ApplyMotion(Alpha);
            return;
        }
        ApplyMotion(Alpha);
        SetActorTickEnabled(false);
        return;
    }
    ApplyMotion(Alpha);
}

float AAirportDoor::AimDistance(const FVector& Start, const FVector& Direction, float Range, bool bCurrentPoseOnly) const
{
    float Nearest = TNumericLimits<float>::Max();
    for (const FAirportDoorLeaf& Leaf : Leaves)
    {
        for (const float Alpha : { FMath::SmoothStep(0.f, 1.f, Progress), 0.f })
        {
            if (bCurrentPoseOnly && Alpha != FMath::SmoothStep(0.f, 1.f, Progress)) continue;
            const FTransform Motion = Leaf.Motion(Alpha);
            const FVector Origin = Motion.InverseTransformPosition(Start) - Leaf.BoxCenter;
            const FVector Ray = Motion.InverseTransformVectorNoScale(Direction);
            const FVector Extent = Leaf.BoxExtent + FVector(7, 7, 4);
            FVector Hit, Normal;
            float Time = 0;
            if (FMath::LineExtentBoxIntersection(FBox(-Extent, Extent), Origin, Origin + Ray * Range,
                FVector::ZeroVector, Hit, Normal, Time))
            {
                Nearest = FMath::Min(Nearest, Time * Range);
            }
        }
    }
    return Nearest;
}
