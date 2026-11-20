#pragma once

#include "CoreMinimal.h"

namespace ConstellationTrace
{
    constexpr int32 GridSize = 5;
    constexpr int32 DotCount = GridSize * GridSize;

    TConstArrayView<int32> GetRoute(FName Pattern);

    inline int32 MirrorNode(int32 Node)
    {
        return Node / GridSize * GridSize + GridSize - 1 - Node % GridSize;
    }
}
