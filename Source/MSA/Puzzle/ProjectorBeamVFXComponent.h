#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ProjectorBeamVFXComponent.generated.h"

class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(Blueprintable, ClassGroup=(Puzzle), meta=(BlueprintSpawnableComponent))
class MSA_API UProjectorBeamVFXComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UProjectorBeamVFXComponent();

	// These world-space points come from the emitter's gameplay trace. An empty path turns the effect off.
	void SetBeamPath(TConstArrayView<FVector> Points);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;
	virtual void Deactivate() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Projector|Beam")
	TObjectPtr<UMaterialInterface> BeamMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Projector|Beam", meta=(ClampMin="1.0", Units="cm"))
	float BeamWidth = 28.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Projector|Lighting")
	FLinearColor LightColor = FLinearColor(1.f, 0.86f, 0.68f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Projector|Lighting", meta=(ClampMin="0.0"))
	float OutletIntensity = 5.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Projector|Lighting", meta=(ClampMin="0.0"))
	float PathIntensity = 6.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Projector|Lighting")
	bool bCastPathShadows = true;

private:
	struct FBeamSegment
	{
		FVector Start;
		FVector End;
		double Length;
	};

	void UpdateBeamVisual(int32 SegmentIndex, const FBeamSegment& Segment);
	void SetVisualVisibility(int32 SegmentCount);
	void UpdatePathLighting(TConstArrayView<FBeamSegment> Segments);

	UPROPERTY()
	TObjectPtr<UStaticMesh> BeamPlaneMesh;

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> BeamOutletLight;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BeamVisualPlanes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> BeamPathLights;
};
