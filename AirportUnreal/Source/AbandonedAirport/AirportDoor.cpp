#include "AirportDoor.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, AbandonedAirport, "AbandonedAirport");

FTransform FAirportDoorLeaf::Motion(float Alpha) const
{
    const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(FMath::Lerp(ClosedYaw, OpenYaw, Alpha)));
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
            Piece->GetRootComponent()->SetMobility(EComponentMobility::Movable);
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
}

void AAirportDoor::Toggle()
{
    bOpening = !bOpening;
    SetActorTickEnabled(true);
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
    for (FAirportDoorLeaf& Leaf : Leaves)
    {
        const FTransform Motion = Leaf.Motion(Alpha);
        for (int32 Index = 0; Index < Leaf.Pieces.Num(); ++Index)
        {
            if (IsValid(Leaf.Pieces[Index]))
            {
                Leaf.Pieces[Index]->SetActorTransform(Leaf.RestTransforms[Index] * Motion, false, nullptr, ETeleportType::TeleportPhysics);
            }
        }
        Leaf.Barrier->SetWorldLocationAndRotation(Motion.TransformPosition(Leaf.BoxCenter), Motion.GetRotation());
    }
}

void AAirportDoor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const float Target = bOpening ? 1 : 0;
    // Test short increments even after a slow frame to avoid stepping through the player.
    float Remaining = FMath::Min(DeltaSeconds * 1.25f, 0.20f);
    while (Remaining > UE_KINDA_SMALL_NUMBER)
    {
        const float Step = FMath::Min(Remaining, 0.025f);
        const float Next = FMath::FInterpConstantTo(Progress, Target, Step, 1);
        const float Alpha = FMath::SmoothStep(0.f, 1.f, Next);
        if (IsBlocked(Alpha))
        {
            return;
        }
        Progress = Next;
        ApplyMotion(Alpha);
        if (Progress == Target)
        {
            SetActorTickEnabled(false);
            return;
        }
        Remaining -= Step;
    }
}

float AAirportDoor::AimDistance(const FVector& Start, const FVector& Direction, float Range) const
{
    float Nearest = TNumericLimits<float>::Max();
    for (const FAirportDoorLeaf& Leaf : Leaves)
    {
        // While open, the player can still aim at the doorway as well as the moving leaf.
        for (const float Alpha : { FMath::SmoothStep(0.f, 1.f, Progress), 0.f })
        {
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

bool UAirportDoorInput::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UAirportDoorInput::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UAirportDoorInput, STATGROUP_Tickables);
}

void UAirportDoorInput::Tick(float DeltaSeconds)
{
    APlayerController* LocalController = GetWorld()->GetFirstPlayerController();
    if (!LocalController || !LocalController->IsLocalController() || Controller.Get() == LocalController)
    {
        return;
    }
    UnbindInput();
    Controller = LocalController;
    Input = NewObject<UInputComponent>(LocalController);
    Input->RegisterComponent();
    Input->BindKey(EKeys::E, IE_Pressed, this, &UAirportDoorInput::Interact);
    LocalController->PushInputComponent(Input);
}

void UAirportDoorInput::Deinitialize()
{
    UnbindInput();
    Super::Deinitialize();
}

void UAirportDoorInput::UnbindInput()
{
    if (Controller.IsValid() && Input)
    {
        Controller->PopInputComponent(Input);
        Input->DestroyComponent();
    }
    Input = nullptr;
    Controller.Reset();
}

void UAirportDoorInput::Interact()
{
    if (!Controller.IsValid() || !Controller->GetPawn())
    {
        return;
    }
    FVector Start;
    FRotator View;
    Controller->GetPlayerViewPoint(Start, View);
    const FVector Direction = View.Vector();
    constexpr float Range = 245;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(AirportDoorSight), true, Controller->GetPawn());
    FHitResult Hit;
    const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Direction * Range, ECC_Visibility, Params);
    float Nearest = bHit ? FMath::Min(Range, Hit.Distance + 10.f) : Range;
    AAirportDoor* Target = nullptr;
    for (TActorIterator<AAirportDoor> It(GetWorld()); It; ++It)
    {
        const float Distance = It->AimDistance(Start, Direction, Range);
        if (Distance < Nearest)
        {
            Nearest = Distance;
            Target = *It;
        }
    }
    if (Target)
    {
        Target->Toggle();
    }
}
