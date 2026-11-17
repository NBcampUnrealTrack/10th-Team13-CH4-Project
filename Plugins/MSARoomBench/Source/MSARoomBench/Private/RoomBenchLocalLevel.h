#pragma once

#include "Engine/LevelStreamingDynamic.h"
#include "RoomBenchLocalLevel.generated.h"

UCLASS(Transient)
class URoomBenchLocalLevel : public ULevelStreamingDynamic
{
    GENERATED_BODY()

    virtual bool CanReplicateStreamingStatus() const override { return false; }
};
