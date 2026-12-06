// Copyright Epic Games, Inc. All Rights Reserved.

#include "LostAndFoundGameModeBase.h"
#include "LostAndFoundGameState.h"
#include "LostAndFoundPlayerCharacter.h"

ALostAndFoundGameModeBase::ALostAndFoundGameModeBase()
{
	DefaultPawnClass = ALostAndFoundPlayerCharacter::StaticClass();
	GameStateClass = ALostAndFoundGameState::StaticClass();
}
