// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "LostAndFoundGameplayTypes.generated.h"

/** Broad role of an item. Specific item identities stay data-driven in FName fields. */
UENUM(BlueprintType)
enum class ELostAndFoundItemCategory : uint8
{
	None UMETA(DisplayName = "None"),
	CursedLostItem UMETA(DisplayName = "Cursed Lost Item"),
	InspectionTool UMETA(DisplayName = "Inspection Tool"),
	PurificationTool UMETA(DisplayName = "Purification Tool"),
	Flashlight UMETA(DisplayName = "Flashlight"),
	Medicine UMETA(DisplayName = "Psychotropic Medicine"),
	Manual UMETA(DisplayName = "Manual"),
	Other UMETA(DisplayName = "Other")
};

UENUM(BlueprintType)
enum class EPsychologicalEndingType : uint8
{
	None UMETA(DisplayName = "None"),
	MadnessBleeding UMETA(DisplayName = "Madness / Bleeding"),
	RadiationBlindness UMETA(DisplayName = "Radiation Blindness"),
	SpiritualAssimilation UMETA(DisplayName = "Spiritual Assimilation"),
	TimeExpired UMETA(DisplayName = "Time Expired")
};

UENUM(BlueprintType)
enum class EAirportAnomalyType : uint8
{
	None UMETA(DisplayName = "None"),
	DarkWhisper UMETA(DisplayName = "Dark: Whisper Behind"),
	DarkDoorSlam UMETA(DisplayName = "Dark: Door/Cabinet Slam"),
	LightFlicker UMETA(DisplayName = "Light: Fluorescent Flicker"),
	LightBroadcast UMETA(DisplayName = "Light: PA Broadcast Hallucination")
};

/** Result returned to the player systems after an interactable handles an action. */
UENUM(BlueprintType)
enum class ELostAndFoundActionResult : uint8
{
	Rejected UMETA(DisplayName = "Rejected"),
	Completed UMETA(DisplayName = "Completed"),
	WrongTool UMETA(DisplayName = "Wrong Tool"),
	InspectedCursed UMETA(DisplayName = "Inspected: Cursed"),
	InspectedSafe UMETA(DisplayName = "Inspected: Safe"),
	Purified UMETA(DisplayName = "Purified"),
	PickedUp UMETA(DisplayName = "Picked Up")
};
