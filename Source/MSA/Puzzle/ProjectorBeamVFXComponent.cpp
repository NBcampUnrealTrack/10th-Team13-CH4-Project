#include "ProjectorBeamVFXComponent.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr int32 BeamPlanesPerSegment = 2;
	constexpr double BeamPlaneSize = 100.0;
	constexpr double OutletLightOffset = 8.0;
	constexpr double BeamPathLightSpacing = 210.0;
	constexpr int32 BeamPathLightBudget = 10;
	const FName ProjectorBeamTag(TEXT("ProjectorBeamVisual"));
	const FName ProjectorPathLightTag(TEXT("ProjectorBeamPathLight"));
}

UProjectorBeamVFXComponent::UProjectorBeamVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	bAutoActivate = true;

	static const ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static const ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
		TEXT("/Game/Materials/Puzzle/Projector/M_ProjectorBeam.M_ProjectorBeam"));
	BeamPlaneMesh = Plane.Object;
	BeamMaterial = Material.Object;
}

void UProjectorBeamVFXComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if (!Owner || !Owner->GetRootComponent() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const FName OutletName(TEXT("BeamOutletLight"));
	const FName ComponentName = StaticFindObjectFast(UPointLightComponent::StaticClass(), Owner, OutletName)
		? MakeUniqueObjectName(Owner, UPointLightComponent::StaticClass(), OutletName) : OutletName;
	BeamOutletLight = NewObject<UPointLightComponent>(Owner, ComponentName, RF_Transient);
	BeamOutletLight->SetupAttachment(Owner->GetRootComponent());
	BeamOutletLight->SetAbsolute(true, true, true);
	BeamOutletLight->SetMobility(EComponentMobility::Movable);
	BeamOutletLight->SetVisibility(false);
	BeamOutletLight->SetIntensityUnits(ELightUnits::Candelas);
	BeamOutletLight->SetIntensity(OutletIntensity);
	BeamOutletLight->SetAttenuationRadius(155.f);
	BeamOutletLight->SetSourceRadius(8.f);
	BeamOutletLight->SetLightColor(LightColor);
	BeamOutletLight->SetLightingChannels(true, true, false);
	BeamOutletLight->SetIndirectLightingIntensity(0.45f);
	BeamOutletLight->SetVolumetricScatteringIntensity(0.35f);
	BeamOutletLight->SetDiffuseScale(0.65f);
	BeamOutletLight->SetSpecularScale(0.f);
	BeamOutletLight->SetAffectReflection(false);
	BeamOutletLight->SetAffectTranslucentLighting(false);
	BeamOutletLight->SetCastShadows(false);
	BeamOutletLight->SetCastVolumetricShadow(false);
	BeamOutletLight->RegisterComponent();
}

void UProjectorBeamVFXComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(BeamOutletLight))
	{
		BeamOutletLight->DestroyComponent();
	}
	BeamOutletLight = nullptr;
	for (UStaticMeshComponent* Plane : BeamVisualPlanes)
	{
		if (IsValid(Plane))
		{
			Plane->DestroyComponent();
		}
	}
	BeamVisualPlanes.Reset();
	for (UPointLightComponent* Light : BeamPathLights)
	{
		if (IsValid(Light))
		{
			Light->DestroyComponent();
		}
	}
	BeamPathLights.Reset();
	Super::EndPlay(EndPlayReason);
}

void UProjectorBeamVFXComponent::OnUnregister()
{
	SetBeamPath({});
	Super::OnUnregister();
}

void UProjectorBeamVFXComponent::Deactivate()
{
	Super::Deactivate();
	SetBeamPath({});
}

void UProjectorBeamVFXComponent::SetBeamPath(TConstArrayView<FVector> Points)
{
	TArray<FBeamSegment, TInlineAllocator<10>> Segments;
	if (IsRegistered() && IsActive() && BeamOutletLight && BeamPlaneMesh && BeamMaterial)
	{
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const FVector& Start = Points[Index - 1];
			const FVector& End = Points[Index];
			if (!Start.Equals(End, 0.1))
			{
				Segments.Add({ Start, End, FVector::Distance(Start, End) });
			}
		}
	}

	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		UpdateBeamVisual(Index, Segments[Index]);
	}
	SetVisualVisibility(Segments.Num());
	UpdatePathLighting(Segments);
}

void UProjectorBeamVFXComponent::UpdateBeamVisual(int32 SegmentIndex, const FBeamSegment& Segment)
{
	const FVector Axis = Segment.End - Segment.Start;
	const FQuat Rotation = Axis.ToOrientationQuat();
	const FVector Position = (Segment.Start + Segment.End) * 0.5;
	const FVector Scale(Segment.Length / BeamPlaneSize, BeamWidth / BeamPlaneSize, 1.0);
	const FQuat CrossPlane(FVector::ForwardVector, UE_HALF_PI);
	if (SegmentIndex == 0)
	{
		const FVector OutletPosition = Segment.Start + Axis * FMath::Min(OutletLightOffset / Segment.Length, 0.5);
		if (!BeamOutletLight->GetComponentLocation().Equals(OutletPosition, 0.01))
		{
			BeamOutletLight->SetWorldLocation(OutletPosition);
		}
	}

	AActor* Owner = GetOwner();
	for (int32 PlaneIndex = 0; PlaneIndex < BeamPlanesPerSegment; ++PlaneIndex)
	{
		const int32 Index = SegmentIndex * BeamPlanesPerSegment + PlaneIndex;
		const FTransform Transform(PlaneIndex == 0 ? Rotation : Rotation * CrossPlane, Position, Scale);
		if (!BeamVisualPlanes.IsValidIndex(Index))
		{
			UStaticMeshComponent* Plane = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
			Plane->SetupAttachment(Owner->GetRootComponent());
			Plane->SetAbsolute(true, true, true);
			Plane->SetMobility(EComponentMobility::Movable);
			Plane->SetCanEverAffectNavigation(false);
			Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Plane->SetGenerateOverlapEvents(false);
			Plane->SetCastShadow(false);
			Plane->SetRenderInDepthPass(false);
			Plane->SetReceivesDecals(false);
			Plane->bVisibleInReflectionCaptures = false;
			Plane->bVisibleInRealTimeSkyCaptures = false;
			Plane->SetVisibleInRayTracing(false);
			Plane->SetHiddenInSceneCapture(true);
			Plane->SetAffectDynamicIndirectLighting(false);
			Plane->SetAffectDistanceFieldLighting(false);
			Plane->ComponentTags.Add(ProjectorBeamTag);
			Plane->SetStaticMesh(BeamPlaneMesh);
			Plane->SetMaterial(0, BeamMaterial);
			Plane->SetRelativeTransform(Transform);
			Plane->RegisterComponent();
			BeamVisualPlanes.Add(Plane);
			continue;
		}

		UStaticMeshComponent* Plane = BeamVisualPlanes[Index];
		if (!Plane->GetComponentTransform().Equals(Transform, 0.001))
		{
			Plane->SetWorldTransform(Transform);
		}
		Plane->SetVisibility(true);
	}
}

void UProjectorBeamVFXComponent::SetVisualVisibility(int32 SegmentCount)
{
	if (BeamOutletLight)
	{
		BeamOutletLight->SetVisibility(SegmentCount > 0);
	}
	for (int32 Index = SegmentCount * BeamPlanesPerSegment; Index < BeamVisualPlanes.Num(); ++Index)
	{
		BeamVisualPlanes[Index]->SetVisibility(false);
	}
}

void UProjectorBeamVFXComponent::UpdatePathLighting(TConstArrayView<FBeamSegment> Segments)
{
	TArray<int32, TInlineAllocator<10>> LightsPerSegment;
	LightsPerSegment.Init(1, Segments.Num());

	// Cover each bounce first, then subdivide the longest intervals within the shadow budget.
	const int32 MaxLights = Segments.IsEmpty() ? 0 : FMath::Max(BeamPathLightBudget, Segments.Num());
	for (int32 Count = Segments.Num(); Count < MaxLights; ++Count)
	{
		int32 LongestIndex = INDEX_NONE;
		double LongestInterval = BeamPathLightSpacing;
		for (int32 Index = 0; Index < Segments.Num(); ++Index)
		{
			const double Interval = Segments[Index].Length / LightsPerSegment[Index];
			if (Interval > LongestInterval)
			{
				LongestIndex = Index;
				LongestInterval = Interval;
			}
		}
		if (LongestIndex == INDEX_NONE)
		{
			break;
		}
		++LightsPerSegment[LongestIndex];
	}

	AActor* Owner = GetOwner();
	int32 LightIndex = 0;
	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		const FBeamSegment& Segment = Segments[Index];
		const int32 Count = LightsPerSegment[Index];
		const double Interval = Segment.Length / Count;
		const FQuat Rotation = FRotationMatrix::MakeFromZ(Segment.End - Segment.Start).ToQuat();
		const float SourceLength = static_cast<float>(FMath::Max(0.0, Interval - 16.0));
		const float Radius = static_cast<float>(FMath::Min(420.0,
			FMath::Sqrt(FMath::Square(Interval * 0.5) + FMath::Square(135.0)) + 12.0));
		const float Intensity = static_cast<float>(PathIntensity * FMath::Min(1.0, Interval / 110.0));
		for (int32 Part = 0; Part < Count; ++Part, ++LightIndex)
		{
			const FVector Position = FMath::Lerp(Segment.Start, Segment.End, (Part + 0.5) / Count);
			const bool bNewLight = !BeamPathLights.IsValidIndex(LightIndex);
			if (bNewLight)
			{
				UPointLightComponent* Light = NewObject<UPointLightComponent>(Owner, NAME_None, RF_Transient);
				Light->SetupAttachment(Owner->GetRootComponent());
				Light->SetAbsolute(true, true, true);
				Light->SetMobility(EComponentMobility::Movable);
				Light->ComponentTags.Add(ProjectorPathLightTag);
				Light->SetIntensityUnits(ELightUnits::Candelas);
				Light->SetLightColor(LightColor);
				Light->SetLightingChannels(true, true, false);
				Light->SetSourceRadius(8.f);
				Light->SetIndirectLightingIntensity(0.5f);
				Light->SetVolumetricScatteringIntensity(0.18f);
				Light->SetDiffuseScale(0.72f);
				Light->SetSpecularScale(0.f);
				Light->SetAffectReflection(false);
				Light->SetAffectTranslucentLighting(false);
				Light->SetCastShadows(bCastPathShadows);
				Light->SetShadowBias(0.35f);
				Light->SetCastVolumetricShadow(false);
				BeamPathLights.Add(Light);
			}

			UPointLightComponent* Light = BeamPathLights[LightIndex];
			if (bNewLight || !Light->GetComponentLocation().Equals(Position, 0.1)
				|| !Light->GetComponentQuat().Equals(Rotation, 0.001))
			{
				Light->SetWorldLocationAndRotation(Position, Rotation);
			}
			if (!FMath::IsNearlyEqual(Light->SourceLength, SourceLength, 0.25f))
			{
				Light->SetSourceLength(SourceLength);
			}
			if (!FMath::IsNearlyEqual(Light->AttenuationRadius, Radius, 0.25f))
			{
				Light->SetAttenuationRadius(Radius);
			}
			Light->SetIntensity(Intensity);
			Light->SetVisibility(true);
			if (bNewLight)
			{
				Light->RegisterComponent();
			}
		}
	}

	for (; LightIndex < BeamPathLights.Num(); ++LightIndex)
	{
		BeamPathLights[LightIndex]->SetVisibility(false);
	}
}
