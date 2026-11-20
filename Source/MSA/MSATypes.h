#pragma once

#include "CoreMinimal.h"
#include "MSATypes.generated.h"

UENUM(BlueprintType)
enum class EPlayerWorld : uint8
{
    Unassigned UMETA(DisplayName = "Unassigned"),
    Reality    UMETA(DisplayName = "Reality"),
    Mirror     UMETA(DisplayName = "Mirror")
};