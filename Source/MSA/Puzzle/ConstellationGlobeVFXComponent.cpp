#include "ConstellationGlobeVFXComponent.h"

#include "ConstellationGlobe.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float PrimitiveSize = 100.f;
	const FName StarTag(TEXT("ConstellationStarVisual"));
	const FName LinkTag(TEXT("ConstellationLinkVisual"));
}

UConstellationGlobeVFXComponent::UConstellationGlobeVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	bAutoActivate = true;
	static const ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static const ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	SphereMesh = Sphere.Object;
	PlaneMesh = Plane.Object;
}

void UConstellationGlobeVFXComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!Cast<AConstellationGlobe>(GetOwner()) || !GetOwner()->GetRootComponent() ||
		!SphereMesh || !PlaneMesh || !StarMaterial || !LinkMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("ConstellationGlobeVFX: attach the configured BP to a constellation globe."));
		Deactivate();
		return;
	}
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}
	AddTickPrerequisiteActor(GetOwner());
	StarInstance = UMaterialInstanceDynamic::Create(StarMaterial, this);
	StarInstance->SetVectorParameterValue(TEXT("GlowColor"), StarColor);
	StarInstance->SetScalarParameterValue(TEXT("StarIntensity"), StarIntensity);
	AppliedStarIntensity = StarIntensity;
	LinkInstance = UMaterialInstanceDynamic::Create(LinkMaterial, this);
	LinkInstance->SetVectorParameterValue(TEXT("BeamColor"), StarColor);
	LinkInstance->SetScalarParameterValue(TEXT("BeamIntensity"), LinkIntensity);
	AppliedLinkIntensity = LinkIntensity;
	Stars = CreateInstances(StarTag, SphereMesh, StarInstance);
	Links = CreateInstances(LinkTag, PlaneMesh, LinkInstance);
	UpdateConstellation();
}

UInstancedStaticMeshComponent* UConstellationGlobeVFXComponent::CreateInstances(
	FName Name, UStaticMesh* Mesh, UMaterialInterface* Material)
{
	UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(GetOwner(), Name, RF_Transient);
	Instances->SetupAttachment(GetOwner()->GetRootComponent());
	Instances->SetAbsolute(true, true, true);
	Instances->SetMobility(EComponentMobility::Movable);
	Instances->SetWorldTransform(FTransform::Identity);
	Instances->SetCanEverAffectNavigation(false);
	Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instances->SetGenerateOverlapEvents(false);
	Instances->SetCastShadow(false);
	Instances->SetReceivesDecals(false);
	Instances->SetAffectDistanceFieldLighting(false);
	Instances->SetAffectDynamicIndirectLighting(false);
	Instances->SetVisibleInRayTracing(false);
	Instances->SetStaticMesh(Mesh);
	Instances->SetMaterial(0, Material);
	Instances->ComponentTags.Add(Name);
	Instances->SetVisibility(false);
	Instances->RegisterComponent();
	return Instances;
}

void UConstellationGlobeVFXComponent::ResizeInstances(UInstancedStaticMeshComponent* Instances, int32 Count)
{
	if (Instances->GetInstanceCount() == Count)
	{
		return;
	}
	Instances->ClearInstances();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Instances->AddInstance(FTransform::Identity);
	}
}

void UConstellationGlobeVFXComponent::UpdateSolvedGlow(bool bSolved, bool bPuzzleDataReady, float DeltaTime)
{
	if (bPuzzleDataReady)
	{
		// Seed the first replicated state without replaying a previously completed puzzle.
		if (bHasObservedPuzzleState && bSolved && !bWasSolved)
		{
			bSolveFlashActive = true;
			SolveFlashElapsed = 0.f;
		}
		bHasObservedPuzzleState = true;
		bWasSolved = bSolved;
	}
	if (!bSolved)
	{
		bSolveFlashActive = false;
	}

	float Pulse = 0.f;
	if (bSolveFlashActive)
	{
		const float Duration = FMath::Max(.1f, SolveFlashDuration);
		const float Attack = FMath::Clamp(SolveFlashAttack, .01f, Duration * .5f);
		SolveFlashElapsed += FMath::Max(0.f, DeltaTime);
		if (SolveFlashElapsed >= Duration)
		{
			bSolveFlashActive = false;
		}
		else if (SolveFlashElapsed < Attack)
		{
			Pulse = FMath::SmoothStep(0.f, 1.f, SolveFlashElapsed / Attack);
		}
		else
		{
			Pulse = 1.f - FMath::SmoothStep(0.f, 1.f, (SolveFlashElapsed - Attack) / (Duration - Attack));
		}
	}
	const float Rest = bSolved ? FMath::Max(1.f, SolvedBrightnessMultiplier) : 1.f;
	const float StarGlow = FMath::Max(0.f, StarIntensity) * FMath::Lerp(Rest, FMath::Max(Rest, SolveStarPeakMultiplier), Pulse);
	const float LinkGlow = FMath::Max(0.f, LinkIntensity) * FMath::Lerp(Rest, FMath::Max(Rest, SolveLinkPeakMultiplier), Pulse);
	CurrentLightMultiplier = FMath::Lerp(Rest, FMath::Max(Rest, SolveLightPeakMultiplier), Pulse);
	if (!FMath::IsNearlyEqual(AppliedStarIntensity, StarGlow))
	{
		StarInstance->SetScalarParameterValue(TEXT("StarIntensity"), StarGlow);
		AppliedStarIntensity = StarGlow;
	}
	if (!FMath::IsNearlyEqual(AppliedLinkIntensity, LinkGlow))
	{
		LinkInstance->SetScalarParameterValue(TEXT("BeamIntensity"), LinkGlow);
		AppliedLinkIntensity = LinkGlow;
	}
}

void UConstellationGlobeVFXComponent::ResizeStarLights(int32 Count)
{
	while (StarLights.Num() > Count)
	{
		if (UPointLightComponent* Light = StarLights.Pop())
		{
			Light->DestroyComponent();
		}
	}
	while (StarLights.Num() < Count)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(GetOwner(), NAME_None, RF_Transient);
		Light->SetupAttachment(GetOwner()->GetRootComponent());
		Light->SetAbsolute(true, true, true);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetLightColor(StarColor);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetAttenuationRadius(FMath::Max(1.f, StarLightRadius));
		Light->SetSourceRadius(FMath::Max(.1f, StarRadius));
		Light->SetLightingChannels(true, true, false);
		Light->SetIntensity(0.f);
		Light->SetVisibility(false);
		Light->SetCastShadows(false);
		Light->SetCastVolumetricShadow(false);
		Light->SetSpecularScale(0.f);
		Light->SetAffectReflection(false);
		Light->SetAffectTranslucentLighting(false);
		Light->SetIndirectLightingIntensity(FMath::Max(0.f, StarIndirectLightingIntensity));
		Light->SetVolumetricScatteringIntensity(.1f);
		Light->ComponentTags.Add(TEXT("ConstellationStarLight"));
		Light->RegisterComponent();
		StarLights.Add(Light);
	}
}

void UConstellationGlobeVFXComponent::UpdateStarLights(const TArray<FVector, TInlineAllocator<16>>& Positions)
{
	// A small shared light pool covers the constellation without a shadow light per star.
	const int32 Count = FMath::Min(Positions.Num(), FMath::Clamp(MaxStarLights, 0, 8));
	ResizeStarLights(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const int32 StarIndex = Count > 1 ? Index * (Positions.Num() - 1) / (Count - 1) : 0;
		UPointLightComponent* Light = StarLights[Index];
		Light->SetWorldLocation(Positions[StarIndex]);
		Light->SetIntensity(FMath::Max(0.f, StarLightIntensity) * CurrentLightMultiplier);
		Light->SetVisibility(StarLightIntensity > 0.f);
	}
}

void UConstellationGlobeVFXComponent::UpdateConstellation(float DeltaTime)
{
	const AConstellationGlobe* Globe = Cast<AConstellationGlobe>(GetOwner());
	if (!IsActive() || !Globe || !Stars || !Links)
	{
		HideVisuals();
		return;
	}
	const int32 Count = Globe->StarLayout.Num();
	UpdateSolvedGlow(Globe->bIsSolved, Count > 0 && !Globe->ActiveEdges.IsEmpty(), DeltaTime);
	ResizeInstances(Stars, Count);
	TArray<FVector, TInlineAllocator<16>> Positions;
	Positions.Reserve(Count);
	const float SphereScale = 2.f * FMath::Max(.1f, StarRadius) / PrimitiveSize;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		// Use the puzzle's perspective-correct positions, including its replicated rotation.
		const FVector Position = Globe->GetStarWorldPosition(Index);
		Positions.Add(Position);
		Stars->UpdateInstanceTransform(Index, FTransform(FQuat::Identity, Position, FVector(SphereScale)), true, false, true);
	}
	Stars->SetVisibility(Count > 0);
	Stars->MarkRenderStateDirty();
	UpdateStarLights(Positions);

	TArray<FTransform, TInlineAllocator<32>> LinkTransforms;
	if (Globe->bDrawDebugConnections || Globe->bIsSolved)
	{
		const FQuat CrossPlane(FVector::ForwardVector, UE_HALF_PI);
		for (const FIntPoint& Edge : Globe->ActiveEdges)
		{
			if (!Positions.IsValidIndex(Edge.X) || !Positions.IsValidIndex(Edge.Y))
			{
				continue;
			}
			const FVector& Start = Positions[Edge.X];
			const FVector& End = Positions[Edge.Y];
			const FVector Axis = End - Start;
			const double Length = Axis.Length();
			if (Length < .1)
			{
				continue;
			}
			const FQuat Rotation = Axis.ToOrientationQuat();
			const FVector Center = (Start + End) * .5;
			const FVector Scale(Length / PrimitiveSize, FMath::Max(.1f, BeamWidth) / PrimitiveSize, 1.f);
			LinkTransforms.Emplace(Rotation, Center, Scale);
			LinkTransforms.Emplace(Rotation * CrossPlane, Center, Scale);
		}
	}
	ResizeInstances(Links, LinkTransforms.Num());
	for (int32 Index = 0; Index < LinkTransforms.Num(); ++Index)
	{
		Links->UpdateInstanceTransform(Index, LinkTransforms[Index], true, false, true);
	}
	Links->SetVisibility(!LinkTransforms.IsEmpty());
	Links->MarkRenderStateDirty();
}

void UConstellationGlobeVFXComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateConstellation(DeltaTime);
}

void UConstellationGlobeVFXComponent::HideVisuals()
{
	if (IsValid(Stars))
	{
		Stars->SetVisibility(false);
	}
	if (IsValid(Links))
	{
		Links->SetVisibility(false);
	}
	for (UPointLightComponent* Light : StarLights)
	{
		if (IsValid(Light))
		{
			Light->SetIntensity(0.f);
			Light->SetVisibility(false);
		}
	}
}

void UConstellationGlobeVFXComponent::Deactivate()
{
	HideVisuals();
	bSolveFlashActive = false;
	bHasObservedPuzzleState = false;
	Super::Deactivate();
}

void UConstellationGlobeVFXComponent::OnUnregister()
{
	HideVisuals();
	Super::OnUnregister();
}

void UConstellationGlobeVFXComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideVisuals();
	if (IsValid(Stars))
	{
		Stars->DestroyComponent();
	}
	if (IsValid(Links))
	{
		Links->DestroyComponent();
	}
	ResizeStarLights(0);
	Stars = nullptr;
	Links = nullptr;
	StarInstance = nullptr;
	LinkInstance = nullptr;
	Super::EndPlay(EndPlayReason);
}
