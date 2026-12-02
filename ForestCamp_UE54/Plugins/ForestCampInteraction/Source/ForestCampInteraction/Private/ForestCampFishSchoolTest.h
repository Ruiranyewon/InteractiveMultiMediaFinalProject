#pragma once

#include "CoreMinimal.h"

class UWorld;

/** Explicit Lake self-test only. Advances the placed school through real Tick calls,
 *  then restores pause/tick state and rebuilds its seeded layout. No automatic hook. */
bool ValidateLakeFishSchool(UWorld* World, TArray<FString>& Findings);
