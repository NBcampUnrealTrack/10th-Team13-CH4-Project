#include "ConstellationTrace.h"

TConstArrayView<int32> ConstellationTrace::GetRoute(FName Pattern)
{
    static const int32 Swan[] = { 5, 6, 12, 11, 10, 15, 16, 22, 18, 14, 8, 3, 4 };
    static const int32 Whale[] = { 3, 4, 9, 13, 7, 6, 10, 16, 22, 17, 18 };
    static const int32 Fox[] = { 5, 0, 6, 7, 8, 4, 9, 14, 18, 22, 16, 10 };
    static const int32 Crown[] = { 20, 21, 22, 23, 24, 19, 14, 9, 13, 8, 2, 6, 11, 5, 10, 15 };

    static const TMap<FName, TConstArrayView<int32>> Routes = {
        { TEXT("Swan"), MakeArrayView(Swan) },
        { TEXT("Whale"), MakeArrayView(Whale) },
        { TEXT("Fox"), MakeArrayView(Fox) },
        { TEXT("Crown"), MakeArrayView(Crown) }
    };

    return Routes.FindRef(Pattern);
}
