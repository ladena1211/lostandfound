#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "AirportDoor.generated.h"

class AStaticMeshActor;
class AHazardContainmentBox;
class UCameraComponent;
class UBoxComponent;
class UInputComponent;
class ULostAndFoundHUDWidget;
class ULostAndFoundInventoryComponent;
class ULostAndFoundItemDefinition;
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
    float AimDistance(const FVector& Start, const FVector& Direction, float Range, bool bCurrentPoseOnly = false) const;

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

    bool ShouldShowSubtitles() const;
    bool IsSkillCheckOpen() const { return SkillCheckOverlay.IsValid(); }
    bool HasOrder() const { return bOrderTaken; }
    bool IsDeparted() const { return bDeparted; }
    bool IsHiding() const { return bHiding; }
    bool IsChoking() const;
    bool IsBusy() const;
    bool IsFlashlightLit() const { return IsFlashlightEquipped() && bFlashlightOn && !bHiding; }
    bool IsStorageInUse(const AAirportDoor* Door) const;
    bool ShouldShowHud() const;
    FString DescribeObjective() const;

private:
    void FinishRun();
    bool HasGear(FName ItemId) const;
    bool IsTrapStorage(const AAirportDoor* Door) const;
    enum EGearPlace : int32 { PlaceStorage = 1, PlaceSurface = 2, PlaceFloor = 4 };
    static FString DescribeZone(const FVector& Location);
    bool FindStorageSpot(const AAirportDoor& Door, FVector& OutLocation) const;
    bool PlaceGearInside(ULostAndFoundItemDefinition* Item, int32 Kinds);
    void PlanGear();
    TArray<FName> TruckGear;
    FString GearMemo;
    void Interact();
    bool CanReadOrder() const;
    void AddControlHints();
    TSharedPtr<SWidget> ControlHints;
    void ToggleInventory();
    void CloseInventory();
    void BeginPreloadAssets();
    const FSlateBrush* GetLedgerBrush(const FString& Key);
    bool bPreviousInventoryCursor = false;
    TSharedPtr<SWidget> InventoryPanel;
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
    void InspectRecovery();
    void UseEquippedTool();
    void ToggleWristwatch();
    void DebugTriggerDarkWhisper();
    void DebugTriggerDarkDoorSlam();
    void DebugTriggerLightFlicker();
    void DebugTriggerLightBroadcast();
    void DebugApplyStress();
    void SelectHotbarSlot(int32 SlotIndex);
    void SelectHotbarSlot0();
    void SelectHotbarSlot1();
    void SelectHotbarSlot2();
    void SelectHotbarSlot3();
    void DropHeldOrCarried();
    void EnsureRuntimeItemDefinitions();
    void EnsurePlayerInventory(ACharacter& Character);
    void SpawnTruckGearAndHazardBox();
    void SpawnBuildingFlashlight(const FVector& ArrivalLocation, const FRotator& ArrivalFacing);
    void ClearWorldGearAndBox();
    int32 FindAimedGearPickup() const;
    AHazardContainmentBox* FindAimedHazardBox() const;
    bool PickUpGear(int32 GearIndex);
    void SpawnDroppedGear(ULostAndFoundItemDefinition* ItemDef, const FVector& WorldLocation, const FRotator& WorldRotation);
    void PickUpHazardBox(AHazardContainmentBox* Box);
    void DropCarriedBox();
    FVector ComputeGroundDropLocation(float ForwardDistance) const;
    FName GetEquippedItemId() const;
    bool IsFlashlightEquipped() const;
    bool IsDetectorEquipped() const;
    bool IsPurifierEquipped() const;
    bool IsMedicineEquipped() const;
    void RefreshEquippedVisuals();
    void SyncUMGHUD();
    void UseRecovery(int32 Index);
    struct FWorldGearPickup
    {
        FName ItemId = NAME_None;
        FString DisplayName;
        TWeakObjectPtr<AStaticMeshActor> Actor;
        TWeakObjectPtr<AAirportDoor> Container;
    };
    TArray<FWorldGearPickup> WorldGearPickups;
    TWeakObjectPtr<AHazardContainmentBox> TruckHazardBox;
    TWeakObjectPtr<AHazardContainmentBox> CarriedHazardBox;
    bool bTruckGearSpawned = false;
    bool bBuildingFlashlightSpawned = false;
    bool bEntranceEnteringInterior = false;
    bool bShowingManualPage = false;
    int32 PendingSwapSlotIndex = INDEX_NONE;
    int32 HoveredSlotIndex = INDEX_NONE;
    int32 DraggingSlotIndex = INDEX_NONE;
    UPROPERTY(Transient)
    TObjectPtr<ULostAndFoundInventoryComponent> PlayerInventory;
    UPROPERTY(Transient)
    TMap<FName, TObjectPtr<ULostAndFoundItemDefinition>> RuntimeItemDefinitions;
    TWeakObjectPtr<ULostAndFoundHUDWidget> ActiveUMGHUD;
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
    void ToggleHeadlamp();
    void ToggleFlashlight();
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
    TWeakObjectPtr<class USpotLightComponent> Headlamp;
    TWeakObjectPtr<class USpotLightComponent> Flashlight;
    TWeakObjectPtr<class UStaticMeshComponent> FlashlightView;
    TWeakObjectPtr<class UPointLightComponent> FlashlightFill;
    TWeakObjectPtr<class UPointLightComponent> NightAmbientFill;
    TWeakObjectPtr<class UMaterialInstanceDynamic> FlashlightLens;
    TWeakObjectPtr<class UMaterialInstanceDynamic> FlashlightStatus;
    bool bHeadlampOn = false;
    bool bFlashlightOn = true;
    bool bUsingMainSystemCharacter = false;
    bool bBoundMainSystemGameState = false;
    bool bMainSystemGameEnded = false;
    float FlashlightSweepCooldown = 0.f;
    float FlashlightTargetScale = 1.f;
    float FlashlightIntensityScale = 1.f;
    float NightAmbientAlpha = 0.f;
    TWeakObjectPtr<class USkeletalMeshComponent> ReplacedFirstPersonMesh;
    TWeakObjectPtr<class USkeletalMeshComponent> HazmatFPArms;
    TWeakObjectPtr<class UAnimSequence> LastFullBodyAnim;
    TWeakObjectPtr<class UAnimSequence> LastFPArmsAnim;
    UPROPERTY(Transient)
    TMap<FName, TObjectPtr<class UAnimSequence>> CachedHazmatAnims;
    void SetupHazmatCharacterMeshes(class ACharacter& Character, class UCameraComponent& Camera);
    void UpdateHazmatAnimations(class ACharacter& Character, float GroundSpeed, bool bRunning);
    void SpawnClothGhostNearPlayer(float DurationSeconds = 30.f);
    void ClearActiveClothGhosts();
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

    enum class ESkillCheckTaskType : uint8 { None, PurifyItem, SealHazardBox, TogglePowerBreaker, DebugTest };
    ESkillCheckTaskType ActiveSkillTask = ESkillCheckTaskType::None;
    FString SkillTaskLabel;
    int32 SkillTaskRecoveryIndex = INDEX_NONE;
    TWeakObjectPtr<AActor> SkillTaskTargetActor;
    float SkillTaskProgress = 0.f;
    float SkillTaskBaseRate = 0.28f;
    float SkillCheckCooldown = 0.f;
    float SkillCheckWarningTimer = 0.f;
    bool bSkillCheckSweepActive = false;
    float SkillNeedlePos = 0.f;
    float SkillNeedleSpeed = 0.92f;
    float SkillZoneStart = 0.55f;
    float SkillZoneWidth = 0.18f;
    float SkillGreatWidth = 0.045f;
    float SkillFeedbackTimer = 0.f;
    FString SkillFeedbackText;
    FLinearColor SkillFeedbackColor = FLinearColor::White;
    FVector SkillStartLocation = FVector::ZeroVector;
    TSharedPtr<SWidget> SkillCheckOverlay;
    void StartSkillCheckTask(ESkillCheckTaskType TaskType, const FString& Label, int32 RecoveryIdx = INDEX_NONE, AActor* TargetActor = nullptr);
    void CancelSkillCheckTask(bool bNotifyCancel = false);
    void HandleSkillCheckInput();
    void TickSkillCheckTask(float DeltaSeconds);
    void StartSkillSweep(float Sanity);
    void ShowSkillFeedback(const TCHAR* Text, const FLinearColor& Color, float Seconds, float ProgressChange);
    void FinishPurifying(int32 ItemIndex);
    void FinishSealing(int32 ItemIndex);
    FText GetSkillPrompt() const;
    FLinearColor GetSkillPromptColor() const;
    void CompleteSkillCheckTask();
    void EnsureSkillCheckOverlay();
    void RemoveSkillCheckOverlay();

    TSharedPtr<SWidget> DevMenuPanel;
    bool bPreviousDevMenuCursor = false;
    int32 DevMenuPage = 0;
    void ToggleDevMenu();
    void CloseDevMenu();
    void RebuildDevMenu();
    void DebugGiveItemToInventory(FName ItemId);
    void DebugSummonHazardBox();

    UPROPERTY(Transient)
    TObjectPtr<UInputComponent> Input;
};
