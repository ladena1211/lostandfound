#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "AirportDoor.generated.h"

class AStaticMeshActor;
class UCameraComponent;
class UBoxComponent;
class UInputComponent;
class UStaticMesh;
class USoundBase;
class UTexture2D;
class SWidget;
class STextBlock;
class SProgressBar;
struct FSlateBrush;
struct FStreamableHandle;

USTRUCT(BlueprintType)
struct FAirportDoorLeaf
{
    GENERATED_BODY()

    // Every piece is moved together, including glazing, handles and markings.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    TArray<TObjectPtr<AActor>> Pieces;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    FVector Pivot = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    FVector BoxCenter = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    FVector BoxExtent = FVector(3, 50, 100);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    FVector ClosedOffset = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    FVector OpenOffset = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    float ClosedYaw = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    float OpenYaw = 0;

    UPROPERTY(Transient)
    TObjectPtr<UBoxComponent> Barrier;

    TArray<FTransform> RestTransforms;

    float SwingSign = 1.f;
    FTransform Motion(float Alpha) const;
};

UCLASS()
class ABANDONEDAIRPORT_API AAirportDoor : public AActor
{
    GENERATED_BODY()

public:
    AAirportDoor();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    TArray<FAirportDoorLeaf> Leaves;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Door")
    bool bStartsOpen = false;

    UPROPERTY(EditInstanceOnly, Category="Door|Transition")
    bool bTransitionsBetweenSpaces = false;

    UPROPERTY(EditInstanceOnly, Category="Door|Transition", meta=(EditCondition="bTransitionsBetweenSpaces"))
    FVector ExteriorArrival = FVector::ZeroVector;

    UPROPERTY(EditInstanceOnly, Category="Door|Transition", meta=(EditCondition="bTransitionsBetweenSpaces"))
    FVector InteriorArrival = FVector::ZeroVector;

    bool IsExteriorSide(const FVector& Position) const;
    bool IsOpening() const { return bOpening; }
    bool IsFullyOpen() const { return bOpening && Progress >= 1.f; }
    void SetOpening(bool bOpen, float InRestProgress = 0.f);
    void Toggle(const FVector& Eye, const FVector& Aim);
    float AimDistance(const FVector& Start, const FVector& Direction, float Range) const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;

private:
    bool IsBlocked(float Alpha) const;
    void ApplyMotion(float Alpha);

    float Progress = 0;
    float RestProgress = 0;
    bool bOpening = false;
    bool bWaitingForPawnClear = false;
};

UCLASS()
class UAirportDoorInput : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

    void RegisterDoor(AAirportDoor* Door);
    void UnregisterDoor(AAirportDoor* Door);

private:
    void Interact();
    bool CanReadOrder() const;
    void AddControlHints();
    TSharedPtr<SWidget> ControlHints;
    void ToggleInventory();
    void CloseInventory();
    void OpenOrderContract();
    void BeginPreloadAssets();
    const FSlateBrush* GetLedgerBrush(const FString& Key);
    bool bPreviousInventoryCursor = false;
    TSharedPtr<SWidget> InventoryPanel;
    bool bShowingOrderContract = false;
    TSharedPtr<FStreamableHandle> PreloadHandle;
    bool bPreloadStarted = false;
    UPROPERTY(Transient)
    TMap<FString, TObjectPtr<UTexture2D>> CachedLedgerTextures;
    TMap<FString, TSharedPtr<FSlateBrush>> CachedLedgerBrushes;
    UPROPERTY(Transient)
    TMap<FString, TObjectPtr<UStaticMesh>> CachedOrderMeshes;
    UPROPERTY(Transient)
    TObjectPtr<USoundBase> CachedLatchSound;
    TWeakObjectPtr<class UStaticMeshComponent> OrderSheet;
    bool bOrderTaken = false;
    enum class ERecoveryState : uint8 { Missing, Held, Delivered };
    struct FRecoveryItem
    {
        FString Name, Clue;
        TWeakObjectPtr<AStaticMeshActor> Actor;
        TWeakObjectPtr<AAirportDoor> Container;
        ERecoveryState State = ERecoveryState::Missing;
    };
    TArray<FRecoveryItem> RecoveryItems;
    bool bInspected = false, bPurified = false, bDeparted = false;
    enum class EFieldHoldAction : uint8 { None, Inspect, Purify };
    EFieldHoldAction ActiveFieldHoldAction = EFieldHoldAction::None;
    FKey ActiveFieldHoldKey;
    TWeakObjectPtr<AActor> ActiveFieldHoldTarget;
    bool bActiveFieldHoldUsesRecoveryItem = false;
    bool bPreviousFieldHoldMoveIgnored = false;
    float ActiveFieldHoldElapsed = 0.f;
    TArray<TWeakObjectPtr<AActor>> InspectedCursedProperties;
    TArray<TWeakObjectPtr<AActor>> PurifiedCursedProperties;
    int32 ToolSlot = 0;
    TWeakObjectPtr<UStaticMeshComponent> FieldView;
    TWeakObjectPtr<UStaticMeshComponent> DetectorNeedle;
    TWeakObjectPtr<class UPointLightComponent> FieldLamp;
    UPROPERTY(Transient)
    TArray<TObjectPtr<class UStaticMesh>> FieldMeshes;
    UPROPERTY(Transient)
    TArray<TObjectPtr<class USoundBase>> FieldSounds;
    float FieldPulse = 0.f;
    float FieldDraw = 0.f;
    float DetectorNeedleYaw = -76.f;
    float UpdateDetectorNeedle(float DeltaSeconds);
    void CreateFieldTools(ACharacter& Character, UCameraComponent& Camera);
    void SwitchFieldTool(int32 Slot);
    void PlayFieldAction(int32 SoundIndex, FLinearColor Color);
    void StartRecovery();
    int32 AimedRecovery() const;
    bool AtTrunk() const;
    FString RecoveryPrompt() const;
    FString RecoveryLine(int32 Index) const;
    FString CursedPropertyPrompt() const;
    AActor* FindAimedCursedProperty() const;
    bool IsCursedPropertyInspected(AActor* Actor) const;
    bool IsCursedPropertyPurified(AActor* Actor) const;
    void StartFieldHold(EFieldHoldAction Action);
    void TickFieldHold(float DeltaSeconds);
    void CompleteFieldHold();
    void CancelFieldHold();
    void ReleaseFieldHold();
    void ShowFieldMessage(const TCHAR* Message) const;
    void InspectRecovery();
    void PurifyRecovery();
    void SelectDetector();
    void SelectPurifier();
    void UseRecovery(int32 Index);
public:
    void RegisterOrderSheet(UStaticMeshComponent* Sheet) { OrderSheet = Sheet; }
private:
    struct FHidePosition
    {
        FVector Viewpoint;
        FVector Outward;
        bool bLocker;
        AAirportDoor* Doors = nullptr;
    };
    TOptional<FHidePosition> FindHidePosition(class ACharacter& Character, const FVector& Eye, const FVector& Aim);
    void EnterHiding(class ACharacter& Character, const FHidePosition& Position);
    void LeaveHiding(bool bForce);
    void BeginLockerEntry(class ACharacter& Character, const FHidePosition& Position);
    void BeginLockerExit();
    void TickLockerTransition(float DeltaSeconds);
    TOptional<FVector> FindHideExit(const class ACharacter& Character) const;
    void AddLockerViewFill(class ACharacter& Character, UCameraComponent& Camera);
    void CacheHideFurniture();
    TArray<TWeakObjectPtr<UStaticMeshComponent>> HideFurniture;
    bool bFurnitureCached = false;
    bool bHiding = false;
    FVector HideReturn, PreviousCameraOffset;
    FRotator PreviousFacing;
    FQuat PreviousPawnRotation;
    TSharedPtr<SWidget> LockerMask;
    UPROPERTY(Transient)
    TObjectPtr<class UTexture2D> LockerDoorTexture;
    TWeakObjectPtr<class USpotLightComponent> LockerViewFill;
    enum class ELockerTransition { None, OpenForEntry, Enter, OpenForExit, Exit };
    ELockerTransition LockerTransition = ELockerTransition::None;
    TWeakObjectPtr<AAirportDoor> ActiveLockerDoors;
    FVector LockerInterior;
    FVector LockerExteriorEye;
    FVector LockerOutward;
    FVector LockerExit;
    float LockerTravelTime = 0.f;
    void ToggleFlashlight();
    void SetFlashlightOn(bool bOn);
    void UpdateFlashlightVisibility();
    void StartJump();
    void StopJump();
    void UpdateCameraStairSmoothing(ACharacter& Character, float DeltaSeconds);
    void UpdateFlashlightAndAmbient(ACharacter& Character, float DeltaSeconds);
    AActor* FindAimedMainSystemInteractable(const FVector& Start, const FVector& Direction, const APawn* Pawn) const;
    UFUNCTION()
    void HandleMainSystemGameEnded(bool bPlayerWon, const FText& Message);
    AAirportDoor* FindAimedDoor(const FVector& Start, const FVector& Direction, const APawn* Pawn) const;
    void TickEntrance(APlayerController& Player, APawn* Pawn, float DeltaSeconds);
    void SetInteractionPrompt(const TCHAR* Label = nullptr);
    float PromptCooldown = 0.f;
    void CancelEntrance();
    void CreateHeldFlashlight(class ACharacter& Character, class UCameraComponent& Camera);
    void ReleasePawn();
    void UnbindInput();

    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<class USpotLightComponent> Flashlight;
    TWeakObjectPtr<class UStaticMeshComponent> FlashlightView;
    TWeakObjectPtr<class UPointLightComponent> FlashlightFill;
    TWeakObjectPtr<class UPointLightComponent> NightAmbientFill;
    TWeakObjectPtr<class UMaterialInstanceDynamic> FlashlightLens;
    TWeakObjectPtr<class UMaterialInstanceDynamic> FlashlightStatus;
    bool bFlashlightOn = false;
    bool bUsingMainSystemCharacter = false;
    bool bBoundMainSystemGameState = false;
    bool bMainSystemGameEnded = false;
    float FlashlightSweepCooldown = 0.f;
    float FlashlightTargetScale = 1.f;
    float FlashlightIntensityScale = 1.f;
    float NightAmbientAlpha = 0.f;
    TWeakObjectPtr<class USkeletalMeshComponent> ReplacedFirstPersonMesh;
    TWeakObjectPtr<class UCharacterMovementComponent> PlayerMovement;
    TWeakObjectPtr<UCameraComponent> PlayerCamera;
    FVector BaseCameraRelativeLocation = FVector::ZeroVector;
    float LastPawnZ = 0.f;
    bool bHasLastPawnZ = false;
    float CameraSmoothZOffset = 0.f;
    TWeakObjectPtr<APawn> LastPawn;
    float OriginalWalkSpeed = 0.f;
    float OriginalJumpZVelocity = 0.f;
    float OriginalAirControl = 0.f;
    float FlashlightStepPhase = 0.f;
    float FlashlightStride = 0.f;
    TArray<TWeakObjectPtr<AAirportDoor>> InteractionDoors;
    TWeakObjectPtr<AAirportDoor> HeldEntrance;
    FVector EntranceDestination = FVector::ZeroVector;
    FRotator EntranceFacing = FRotator::ZeroRotator;
    float EntranceHold = 0.f;
    float EntranceFadeElapsed = 0.f;
    bool bEntranceFading = false;
    bool bEntranceArrived = false;
    TSharedPtr<SWidget> EntrancePrompt;
    TSharedPtr<STextBlock> EntrancePromptText;
    TSharedPtr<STextBlock> PromptKeyText;
    TSharedPtr<class SBorder> PromptKeyCap;
    FString LastPromptLabel;
    TSharedPtr<SProgressBar> EntranceProgress;
    UPROPERTY(Transient)
    TObjectPtr<UInputComponent> Input;
};
