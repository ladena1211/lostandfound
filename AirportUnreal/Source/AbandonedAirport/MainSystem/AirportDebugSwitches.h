#pragma once

#include "CoreMinimal.h"

namespace AirportDebug
{
extern bool GInvincible;
extern bool GFreezeClock;
extern bool GBlockAutoAnomalies;
extern bool GRollAnomalyNow;
void ResetSwitches();
void PreviewFailureScrawl(UWorld* World);
}
