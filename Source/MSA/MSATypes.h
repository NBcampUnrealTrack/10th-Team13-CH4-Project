#pragma once

#include "CoreMinimal.h"
#include "MSATypes.generated.h"

UENUM(BlueprintType)
enum class EPlayerWorld : uint8
{
    Unassigned UMETA(DisplayName = "미배정"),
    Reality    UMETA(DisplayName = "현실 세계"),
    Mirror     UMETA(DisplayName = "거울 세계")
};