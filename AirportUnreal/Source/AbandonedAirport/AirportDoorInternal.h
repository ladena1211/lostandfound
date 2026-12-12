#pragma once

#include "CoreMinimal.h"
#include "Fonts/CompositeFont.h"

namespace AirportConfig
{
	inline const FName HideLockerTag(TEXT("HideLocker"));
	inline const FName LockerDoorsTag(TEXT("LockerDoors"));

	inline const FVector HazardCrateCarryOffset(62.f, 0.f, -33.5f);
	inline const FRotator HazardBoxCarryTilt(8.f, 0.f, 0.f);
	inline const FVector FlashlightCameraEmitter(32.f, 12.f, -10.f);
	inline constexpr float DetectorNeedleRest = -76.f;
}

struct FAirportSessionState
{
	bool bCrouchToggled = false;
	float CrouchZOffset = 0.f;

	void Reset()
	{
		bCrouchToggled = false;
		CrouchZOffset = 0.f;
	}
};

class AAirportDoor;
class AStaticMeshActor;

namespace AirportStorage
{
	void Seat(AStaticMeshActor& Item, const AAirportDoor& Door);
}

FAirportSessionState& GetAirportSessionState();
const TSharedRef<const FCompositeFont>& GetSharedAirportMenuFont();
