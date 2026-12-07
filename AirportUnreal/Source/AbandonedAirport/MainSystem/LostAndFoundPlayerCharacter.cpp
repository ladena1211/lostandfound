// Copyright Epic Games, Inc. All Rights Reserved.

#include "LostAndFoundPlayerCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "LostAndFoundGameState.h"
#include "LostAndFoundHUDWidget.h"
#include "LostAndFoundInteractable.h"
#include "LostAndFoundItemDefinition.h"

ALostAndFoundPlayerCharacter::ALostAndFoundPlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	PlayerCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("PlayerCamera"));
	PlayerCamera->SetupAttachment(GetCapsuleComponent());
	PlayerCamera->SetRelativeLocation(FVector(0.0f, 0.0f, 64.0f));
	PlayerCamera->bUsePawnControlRotation = true;
	Inventory = CreateDefaultSubobject<ULostAndFoundInventoryComponent>(TEXT("Inventory"));
	GetCharacterMovement()->MaxWalkSpeed = 500.0f;
}

void ALostAndFoundPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (Inventory)
	{
		Inventory->OnInventoryChanged.AddDynamic(this, &ALostAndFoundPlayerCharacter::HandleInventoryChanged);
		for (ULostAndFoundItemDefinition* StartingItem : StartingItems)
		{
			if (IsValid(StartingItem))
			{
				Inventory->TryAddItem(StartingItem);
			}
		}
	}

	EnsureHUDWidget();

	if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
	{
		GameState->OnGameEnded.AddDynamic(this, &ALostAndFoundPlayerCharacter::HandleGameEnded);
	}
}

void ALostAndFoundPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Inventory)
	{
		Inventory->OnInventoryChanged.RemoveDynamic(this, &ALostAndFoundPlayerCharacter::HandleInventoryChanged);
	}
	if (UWorld* World = GetWorld())
	{
		if (ALostAndFoundGameState* GameState = World->GetGameState<ALostAndFoundGameState>())
		{
			GameState->OnGameEnded.RemoveDynamic(this, &ALostAndFoundPlayerCharacter::HandleGameEnded);
		}
	}
	if (HUDWidget)
	{
		HUDWidget->RemoveFromParent();
		HUDWidget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ALostAndFoundPlayerCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	EnsureHUDWidget();
}

void ALostAndFoundPlayerCharacter::EnsureHUDWidget()
{
	if (HUDWidget || !HUDWidgetClass)
	{
		return;
	}
	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()); PlayerController && PlayerController->IsLocalController())
	{
		HUDWidget = CreateWidget<ULostAndFoundHUDWidget>(PlayerController, HUDWidgetClass);
		if (HUDWidget)
		{
			HUDWidget->AddToViewport();
			HUDWidget->SetInventoryVisible(false);
			RefreshInventoryUI();
		}
	}
}

void ALostAndFoundPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	InteractionTraceCooldown -= DeltaSeconds;
	if (InteractionTraceCooldown <= 0.0f)
	{
		InteractionTraceCooldown = 0.075f;
		UpdateFocusedInteractable();
	}
}

void ALostAndFoundPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	check(PlayerInputComponent);

	PlayerInputComponent->BindAxis(TEXT("LOF_MoveForward"), this, &ALostAndFoundPlayerCharacter::MoveForward);
	PlayerInputComponent->BindAxis(TEXT("LOF_MoveRight"), this, &ALostAndFoundPlayerCharacter::MoveRight);
	PlayerInputComponent->BindAxis(TEXT("LOF_Turn"), this, &ALostAndFoundPlayerCharacter::Turn);
	PlayerInputComponent->BindAxis(TEXT("LOF_LookUp"), this, &ALostAndFoundPlayerCharacter::LookUp);
	PlayerInputComponent->BindKey(EKeys::Q, IE_Pressed, this, &ALostAndFoundPlayerCharacter::InspectTarget);
	PlayerInputComponent->BindKey(EKeys::E, IE_Pressed, this, &ALostAndFoundPlayerCharacter::InteractWithTarget);
	PlayerInputComponent->BindKey(EKeys::I, IE_Pressed, this, &ALostAndFoundPlayerCharacter::ToggleInventory);
	PlayerInputComponent->BindKey(EKeys::M, IE_Pressed, this, &ALostAndFoundPlayerCharacter::OpenManual);
	PlayerInputComponent->BindKey(EKeys::One, IE_Pressed, this, &ALostAndFoundPlayerCharacter::EquipSlot1);
	PlayerInputComponent->BindKey(EKeys::Two, IE_Pressed, this, &ALostAndFoundPlayerCharacter::EquipSlot2);
	PlayerInputComponent->BindKey(EKeys::Three, IE_Pressed, this, &ALostAndFoundPlayerCharacter::EquipSlot3);
	PlayerInputComponent->BindKey(EKeys::Four, IE_Pressed, this, &ALostAndFoundPlayerCharacter::EquipSlot4);
	PlayerInputComponent->BindKey(EKeys::Five, IE_Pressed, this, &ALostAndFoundPlayerCharacter::EquipSlot5);
	PlayerInputComponent->BindKey(EKeys::Six, IE_Pressed, this, &ALostAndFoundPlayerCharacter::EquipSlot6);
	PlayerInputComponent->BindKey(EKeys::Seven, IE_Pressed, this, &ALostAndFoundPlayerCharacter::EquipSlot7);
	PlayerInputComponent->BindKey(EKeys::Eight, IE_Pressed, this, &ALostAndFoundPlayerCharacter::EquipSlot8);
	PlayerInputComponent->BindKey(EKeys::Nine, IE_Pressed, this, &ALostAndFoundPlayerCharacter::EquipSlot9);
	PlayerInputComponent->BindKey(EKeys::Zero, IE_Pressed, this, &ALostAndFoundPlayerCharacter::EquipSlot0);
}

void ALostAndFoundPlayerCharacter::MoveForward(float Value)
{
	if (FMath::IsNearlyZero(Value) || bInventoryVisible || bGameEnded)
	{
		return;
	}
	FRotator YawRotation = GetControlRotation();
	YawRotation.Pitch = 0.0f;
	YawRotation.Roll = 0.0f;
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Value);
}

void ALostAndFoundPlayerCharacter::MoveRight(float Value)
{
	if (FMath::IsNearlyZero(Value) || bInventoryVisible || bGameEnded)
	{
		return;
	}
	FRotator YawRotation = GetControlRotation();
	YawRotation.Pitch = 0.0f;
	YawRotation.Roll = 0.0f;
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), Value);
}

void ALostAndFoundPlayerCharacter::Turn(float Value)
{
	if (!bInventoryVisible && !bGameEnded)
	{
		AddControllerYawInput(Value);
	}
}

void ALostAndFoundPlayerCharacter::LookUp(float Value)
{
	if (!bInventoryVisible && !bGameEnded)
	{
		AddControllerPitchInput(Value);
	}
}

void ALostAndFoundPlayerCharacter::InspectTarget()
{
	if (bInventoryVisible || bGameEnded)
	{
		return;
	}
	if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>(); GameState && !GameState->IsRunActive())
	{
		return;
	}

	AActor* Target = FocusedInteractable.Get();
	ULostAndFoundItemDefinition* EquippedItem = Inventory ? Inventory->GetEquippedItemDefinition() : nullptr;
	if (!IsValid(Target) || !Target->GetClass()->ImplementsInterface(ULostAndFoundInteractable::StaticClass()))
	{
		return;
	}
	if (!IsValid(EquippedItem) || EquippedItem->Category != ELostAndFoundItemCategory::InspectionTool)
	{
		ShowMessage(NSLOCTEXT("LostAndFound", "EquipInspectionTool", "검사 도구를 장착하세요."));
		return;
	}

	ULostAndFoundItemDefinition* TargetDefinition = ILostAndFoundInteractable::Execute_GetItemDefinition(Target);
	if (IsValid(TargetDefinition) && TargetDefinition->Category == ELostAndFoundItemCategory::CursedLostItem && (TargetDefinition->RequiredInspectionToolId.IsNone() || EquippedItem->ItemId != TargetDefinition->RequiredInspectionToolId))
	{
		ShowActionResult(ELostAndFoundActionResult::WrongTool);
		return;
	}
	ShowActionResult(ILostAndFoundInteractable::Execute_InspectWithTool(Target, this, EquippedItem));
}

void ALostAndFoundPlayerCharacter::InteractWithTarget()
{
	if (bInventoryVisible || bGameEnded)
	{
		return;
	}
	if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>(); GameState && !GameState->IsRunActive())
	{
		return;
	}

	AActor* Target = FocusedInteractable.Get();
	if (!IsValid(Target) || !Target->GetClass()->ImplementsInterface(ULostAndFoundInteractable::StaticClass()))
	{
		return;
	}

	ULostAndFoundItemDefinition* TargetDefinition = ILostAndFoundInteractable::Execute_GetItemDefinition(Target);
	ULostAndFoundItemDefinition* EquippedItem = Inventory ? Inventory->GetEquippedItemDefinition() : nullptr;
	if (IsValid(TargetDefinition) && TargetDefinition->Category == ELostAndFoundItemCategory::CursedLostItem && IsValid(EquippedItem) && EquippedItem->Category == ELostAndFoundItemCategory::PurificationTool)
	{
		if (TargetDefinition->RequiredPurificationToolId.IsNone() || EquippedItem->ItemId != TargetDefinition->RequiredPurificationToolId)
		{
			ShowActionResult(ELostAndFoundActionResult::WrongTool);
			return;
		}
		const ELostAndFoundActionResult PurificationResult = ILostAndFoundInteractable::Execute_PurifyWithTool(Target, this, EquippedItem);
		ShowActionResult(PurificationResult);
		if (PurificationResult == ELostAndFoundActionResult::Purified)
		{
			if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
			{
				GameState->NotifyItemPurified(Target);
			}
		}
		return;
	}

	if (IsValid(TargetDefinition) && !IsValid(EquippedItem) && TargetDefinition->bCanBePickedUp)
	{
		TryPickUp(Target, TargetDefinition);
		return;
	}

	ShowActionResult(ILostAndFoundInteractable::Execute_Interact(Target, this));
}

void ALostAndFoundPlayerCharacter::UpdateFocusedInteractable()
{
	if (bInventoryVisible || !PlayerCamera)
	{
		FocusedInteractable.Reset();
		if (HUDWidget && !LastInteractionPrompt.IsEmpty())
		{
			LastInteractionPrompt = FText::GetEmpty();
			HUDWidget->SetInteractionPrompt(LastInteractionPrompt);
		}
		return;
	}

	const FVector Start = PlayerCamera->GetComponentLocation();
	const FVector End = Start + PlayerCamera->GetForwardVector() * InteractionDistance;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(LOFInteractionTrace), false, this);
	FHitResult Hit;
	AActor* NewTarget = nullptr;
	FText NewPrompt;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, QueryParams))
	{
		AActor* HitActor = Hit.GetActor();
		if (IsValid(HitActor) && HitActor->GetClass()->ImplementsInterface(ULostAndFoundInteractable::StaticClass()) && ILostAndFoundInteractable::Execute_CanInteract(HitActor, this))
		{
			NewTarget = HitActor;
			NewPrompt = ILostAndFoundInteractable::Execute_GetInteractionPrompt(HitActor, this);
		}
	}

	FocusedInteractable = NewTarget;
	if (HUDWidget && !NewPrompt.EqualTo(LastInteractionPrompt))
	{
		LastInteractionPrompt = NewPrompt;
		HUDWidget->SetInteractionPrompt(LastInteractionPrompt);
	}
}

void ALostAndFoundPlayerCharacter::TryPickUp(AActor* Target, ULostAndFoundItemDefinition* ItemDefinition)
{
	if (!IsValid(Target) || !IsValid(ItemDefinition) || !Inventory || !Target->GetClass()->ImplementsInterface(ULostAndFoundInteractable::StaticClass()))
	{
		return;
	}

	if (ItemDefinition->Category == ELostAndFoundItemCategory::CursedLostItem && !ILostAndFoundInteractable::Execute_IsPurified(Target))
	{
		ShowMessage(NSLOCTEXT("LostAndFound", "MustPurifyBeforePickup", "먼저 저주를 정화해야 회수할 수 있습니다."));
		return;
	}
	if (!Inventory->CanAddItem(ItemDefinition))
	{
		ShowMessage(NSLOCTEXT("LostAndFound", "InventoryFull", "인벤토리에 빈 슬롯이 없습니다."));
		return;
	}

	const ELostAndFoundActionResult PickupResult = ILostAndFoundInteractable::Execute_PickUp(Target, this);
	if (PickupResult != ELostAndFoundActionResult::PickedUp && PickupResult != ELostAndFoundActionResult::Completed)
	{
		ShowActionResult(PickupResult);
		return;
	}
	if (!Inventory->TryAddItem(ItemDefinition))
	{
		ShowMessage(NSLOCTEXT("LostAndFound", "InventoryAddFailed", "아이템을 인벤토리에 넣지 못했습니다."));
		return;
	}

	if (ItemDefinition->Category == ELostAndFoundItemCategory::CursedLostItem)
	{
		if (ALostAndFoundGameState* GameState = GetWorld()->GetGameState<ALostAndFoundGameState>())
		{
			GameState->RecordCursedItemRecovered();
		}
	}
	ShowActionResult(ELostAndFoundActionResult::PickedUp);
	Target->Destroy();
	FocusedInteractable.Reset();
}

void ALostAndFoundPlayerCharacter::SelectHotbarSlot(int32 SlotIndex)
{
	if (bInventoryVisible || bGameEnded || !Inventory)
	{
		return;
	}
	if (!Inventory->EquipSlot(SlotIndex))
	{
		return;
	}
	ULostAndFoundItemDefinition* EquippedItem = Inventory->GetEquippedItemDefinition();
	ShowMessage(IsValid(EquippedItem)
		? FText::Format(NSLOCTEXT("LostAndFound", "EquippedItemMessage", "장착: {0}"), EquippedItem->DisplayName)
		: NSLOCTEXT("LostAndFound", "UnequippedItemMessage", "맨손으로 전환했습니다."));
}

void ALostAndFoundPlayerCharacter::ShowActionResult(ELostAndFoundActionResult Result)
{
	switch (Result)
	{
	case ELostAndFoundActionResult::WrongTool:
		ShowMessage(NSLOCTEXT("LostAndFound", "WrongToolMessage", "올바른 도구가 아닙니다."));
		break;
	case ELostAndFoundActionResult::InspectedCursed:
		ShowMessage(NSLOCTEXT("LostAndFound", "CursedInspectionMessage", "저주가 감지되었습니다. 매뉴얼에 맞는 정화 도구를 사용하세요."));
		break;
	case ELostAndFoundActionResult::InspectedSafe:
		ShowMessage(NSLOCTEXT("LostAndFound", "SafeInspectionMessage", "저주가 감지되지 않았습니다."));
		break;
	case ELostAndFoundActionResult::Purified:
		ShowMessage(NSLOCTEXT("LostAndFound", "PurifiedMessage", "정화되었습니다. 맨손으로 회수하세요."));
		break;
	case ELostAndFoundActionResult::PickedUp:
		ShowMessage(NSLOCTEXT("LostAndFound", "PickedUpMessage", "인벤토리에 넣었습니다."));
		break;
	case ELostAndFoundActionResult::Rejected:
		ShowMessage(NSLOCTEXT("LostAndFound", "RejectedMessage", "지금은 실행할 수 없습니다."));
		break;
	default:
		break;
	}
}

void ALostAndFoundPlayerCharacter::ShowMessage(const FText& Message)
{
	if (HUDWidget)
	{
		HUDWidget->ShowGameplayMessage(Message);
	}
	else if (GEngine && !Message.IsEmpty())
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.5f, FColor::Cyan, Message.ToString());
	}
}

void ALostAndFoundPlayerCharacter::RefreshInventoryUI()
{
	if (HUDWidget && Inventory)
	{
		HUDWidget->RefreshInventory(Inventory->GetSlots(), Inventory->GetEquippedSlotIndex());
	}
}

void ALostAndFoundPlayerCharacter::HandleGameEnded(bool bPlayerWon, const FText& Message)
{
	bGameEnded = true;
	bInventoryVisible = false;
	if (HUDWidget)
	{
		HUDWidget->SetInventoryVisible(false);
		HUDWidget->ShowGameResult(bPlayerWon, Message);
	}
	else if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 8.0f, bPlayerWon ? FColor::Green : FColor::Red,
			FString::Printf(TEXT("[%s] %s"), bPlayerWon ? TEXT("승리") : TEXT("실패"), *Message.ToString()));
	}
	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		PlayerController->bShowMouseCursor = true;
		PlayerController->SetIgnoreMoveInput(true);
		PlayerController->SetIgnoreLookInput(true);
		PlayerController->SetInputMode(FInputModeUIOnly());
	}
}

void ALostAndFoundPlayerCharacter::HandleInventoryChanged()
{
	RefreshInventoryUI();
}

void ALostAndFoundPlayerCharacter::SetInventoryInputMode(bool bVisible)
{
	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		PlayerController->bShowMouseCursor = bVisible;
		PlayerController->SetIgnoreMoveInput(bVisible);
		PlayerController->SetIgnoreLookInput(bVisible);
		if (bVisible)
		{
			PlayerController->SetInputMode(FInputModeGameAndUI());
		}
		else
		{
			PlayerController->SetInputMode(FInputModeGameOnly());
		}
	}
}

void ALostAndFoundPlayerCharacter::ToggleInventory()
{
	if (bGameEnded || !HUDWidget)
	{
		return;
	}
	bInventoryVisible = !bInventoryVisible;
	HUDWidget->SetInventoryVisible(bInventoryVisible);
	RefreshInventoryUI();
	SetInventoryInputMode(bInventoryVisible);
}

void ALostAndFoundPlayerCharacter::EquipInventorySlot(int32 SlotIndex)
{
	SelectHotbarSlot(SlotIndex);
}

void ALostAndFoundPlayerCharacter::UnequipItem()
{
	if (Inventory)
	{
		Inventory->Unequip();
		ShowMessage(NSLOCTEXT("LostAndFound", "UnequippedItemMessage", "맨손으로 전환했습니다."));
	}
}

void ALostAndFoundPlayerCharacter::OpenManual()
{
	if (bGameEnded || !Inventory || !HUDWidget)
	{
		return;
	}
	for (const FLOFInventorySlot& Slot : Inventory->GetSlots())
	{
		if (!Slot.IsEmpty() && IsValid(Slot.ItemDefinition) && Slot.ItemDefinition->Category == ELostAndFoundItemCategory::Manual)
		{
			HUDWidget->ShowManual(Slot.ItemDefinition);
			return;
		}
	}
	ShowMessage(NSLOCTEXT("LostAndFound", "ManualNotFound", "매뉴얼을 인벤토리에서 찾을 수 없습니다."));
}

void ALostAndFoundPlayerCharacter::EquipSlot0() { SelectHotbarSlot(9); }
void ALostAndFoundPlayerCharacter::EquipSlot1() { SelectHotbarSlot(0); }
void ALostAndFoundPlayerCharacter::EquipSlot2() { SelectHotbarSlot(1); }
void ALostAndFoundPlayerCharacter::EquipSlot3() { SelectHotbarSlot(2); }
void ALostAndFoundPlayerCharacter::EquipSlot4() { SelectHotbarSlot(3); }
void ALostAndFoundPlayerCharacter::EquipSlot5() { SelectHotbarSlot(4); }
void ALostAndFoundPlayerCharacter::EquipSlot6() { SelectHotbarSlot(5); }
void ALostAndFoundPlayerCharacter::EquipSlot7() { SelectHotbarSlot(6); }
void ALostAndFoundPlayerCharacter::EquipSlot8() { SelectHotbarSlot(7); }
void ALostAndFoundPlayerCharacter::EquipSlot9() { SelectHotbarSlot(8); }
