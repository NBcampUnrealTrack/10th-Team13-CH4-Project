#include "FinalPortalLayout.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "MSA/Puzzle/FinalPuzzleController.h"
#include "MSA/Puzzle/LightReceiver.h"
#include "Math/RotationMatrix.h"

namespace
{
	const FName MirrorActorTag(TEXT("M5_FinalMirror"));
	const FName MirrorSurfaceSlot(TEXT("MirrorSurface"));
	const FName MirrorMeshName(TEXT("SM_FinalRoomMirror_New"));
	// Glass bounds in the authored mesh's local space, centered on its flat surface.
	const FVector LocalCenter(0.0, 7.4, 181.0);
	constexpr double LocalHalfWidth = 108.5;
	constexpr double LocalHalfHeight = 157.5;
	const FQuat FaceThrough(FVector::UpVector, UE_PI);

	bool ResolveSurface(AActor* Actor, UStaticMeshComponent*& Mesh, int32& Slot, FTransform& Plane, FVector2D& HalfSize)
	{
		if (!IsValid(Actor))
		{
			return false;
		}
		for (UStaticMeshComponent* Component : TInlineComponentArray<UStaticMeshComponent*>(Actor))
		{
			const UStaticMesh* Asset = Component->GetStaticMesh();
			if (!Asset || Asset->GetFName() != MirrorMeshName)
			{
				continue;
			}
			Slot = Component->GetMaterialIndex(MirrorSurfaceSlot);
			if (Slot == INDEX_NONE)
			{
				return false;
			}
			const FTransform& Transform = Component->GetComponentTransform();
			const FVector Normal = Transform.TransformVectorNoScale(FVector::RightVector);
			const FVector Up = Transform.TransformVectorNoScale(FVector::UpVector);
			Plane = FTransform(FRotationMatrix::MakeFromXZ(Normal, Up).ToQuat(), Transform.TransformPosition(LocalCenter));
			HalfSize = FVector2D(LocalHalfWidth * FMath::Abs(Transform.GetScale3D().X),
				LocalHalfHeight * FMath::Abs(Transform.GetScale3D().Z));
			Mesh = Component;
			return true;
		}
		return false;
	}
}

bool FFinalPortalLayout::Resolve(const AFinalPuzzleController& Puzzle, FFinalPortalLayout& Out)
{
	const UWorld* World = Puzzle.GetWorld();
	if (!World || !World->PersistentLevel || UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) != TEXT("/Game/MainLevel/Maps/MainLevel"))
	{
		return false;
	}
	FVector2D RealityHalfSize;
	if (!ResolveSurface(Puzzle.GetFinalMirror(), Out.RealityMesh, Out.RealitySlot, Out.Reality, RealityHalfSize))
	{
		return false;
	}
	for (AActor* Actor : World->PersistentLevel->Actors)
	{
		FVector2D MirrorHalfSize;
		if (IsValid(Actor) && Actor != Puzzle.GetFinalMirror() && Actor->ActorHasTag(MirrorActorTag) &&
			ResolveSurface(Actor, Out.MirrorMesh, Out.MirrorSlot, Out.Mirror, MirrorHalfSize))
		{
			Out.HalfWidth = FMath::Min(RealityHalfSize.X, MirrorHalfSize.X);
			Out.HalfHeight = FMath::Min(RealityHalfSize.Y, MirrorHalfSize.Y);
			return Out.HalfWidth > 0.0 && Out.HalfHeight > 0.0;
		}
	}
	return false;
}

FVector FFinalPortalLayout::TransformPosition(const FTransform& Entry, const FTransform& Exit, const FVector& Position)
{
	return Exit.TransformPosition(FaceThrough.RotateVector(Entry.InverseTransformPosition(Position)));
}

FVector FFinalPortalLayout::TransformVector(const FTransform& Entry, const FTransform& Exit, const FVector& Vector)
{
	return Exit.TransformVectorNoScale(FaceThrough.RotateVector(Entry.InverseTransformVectorNoScale(Vector)));
}

FQuat FFinalPortalLayout::TransformRotation(const FTransform& Entry, const FTransform& Exit, const FQuat& Rotation)
{
	return Exit.TransformRotation(FaceThrough * Entry.InverseTransformRotation(Rotation));
}
