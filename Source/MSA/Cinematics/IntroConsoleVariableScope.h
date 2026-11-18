#pragma once

#include "CoreMinimal.h"

class UObject;

/**
 * Process-wide ownership of the pre-intro console-variable state.
 * Acquire on the game thread before Sequencer applies its CVar sections, then
 * Release after stopping the sequence and restoring its pre-animated state.
 * This scope snapshots/restores only; Sequencer owns the cinematic values.
 */
class MSA_API FIntroConsoleVariableScope
{
public:
    static void Acquire(const UObject* Owner, const TArray<FName>& Names);
    static void Release(const UObject* Owner);

private:
    FIntroConsoleVariableScope() = delete;
};
