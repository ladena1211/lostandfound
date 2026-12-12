// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LostAndFoundGameModeBase.generated.h"

/** Base game mode for the Lost and Found gameplay systems. */
UCLASS(Blueprintable)
class ABANDONEDAIRPORT_API ALostAndFoundGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALostAndFoundGameModeBase();
};
