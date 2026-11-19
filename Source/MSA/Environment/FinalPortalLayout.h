#pragma once

#include "CoreMinimal.h"

class AFinalPuzzleController;
class UStaticMeshComponent;

/** The two authored glass planes share an opening size. Local +X points into each room. */
struct FFinalPortalLayout
{
	FTransform Reality = FTransform::Identity;
	FTransform Mirror = FTransform::Identity;
	UStaticMeshComponent* RealityMesh = nullptr;
	UStaticMeshComponent* MirrorMesh = nullptr;
	int32 RealitySlot = INDEX_NONE;
	int32 MirrorSlot = INDEX_NONE;
	double HalfWidth = 0.0;
	double HalfHeight = 0.0;

	static bool Resolve(const AFinalPuzzleController& Puzzle, FFinalPortalLayout& Out);
	static FVector TransformPosition(const FTransform& Entry, const FTransform& Exit, const FVector& Position);
	static FVector TransformVector(const FTransform& Entry, const FTransform& Exit, const FVector& Vector);
	static FQuat TransformRotation(const FTransform& Entry, const FTransform& Exit, const FQuat& Rotation);
};
