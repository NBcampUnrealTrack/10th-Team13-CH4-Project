#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ConstellationGlobeVFXComponent.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMesh;

UCLASS(Blueprintable, ClassGroup=(Puzzle), meta=(BlueprintSpawnableComponent))
class MSA_API UConstellationGlobeVFXComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UConstellationGlobeVFXComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;
	virtual void Deactivate() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Materials")
	TObjectPtr<UMaterialInterface> StarMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Materials")
	TObjectPtr<UMaterialInterface> LinkMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Appearance")
	FLinearColor StarColor = FLinearColor(.35f, .65f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Appearance", meta=(ClampMin="0.1", Units="cm"))
	float StarRadius = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Appearance", meta=(ClampMin="0.1", Units="cm"))
	float BeamWidth = 2.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Appearance", meta=(ClampMin="0.0"))
	float StarIntensity = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Appearance", meta=(ClampMin="0.0"))
	float LinkIntensity = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Lighting", meta=(ClampMin="0", ClampMax="8"))
	int32 MaxStarLights = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Lighting", meta=(ClampMin="0.0", Units="cd"))
	float StarLightIntensity = .7f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Lighting", meta=(ClampMin="1.0", Units="cm"))
	float StarLightRadius = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Lighting", meta=(ClampMin="0.0"))
	float StarIndirectLightingIntensity = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Solved Glow", meta=(ClampMin="0.1", Units="s"))
	float SolveFlashDuration = 1.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Solved Glow", meta=(ClampMin="0.01", Units="s"))
	float SolveFlashAttack = .12f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Solved Glow", meta=(ClampMin="1.0"))
	float SolveStarPeakMultiplier = 6.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Solved Glow", meta=(ClampMin="1.0"))
	float SolveLinkPeakMultiplier = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Solved Glow", meta=(ClampMin="1.0"))
	float SolveLightPeakMultiplier = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Constellation|Solved Glow", meta=(ClampMin="1.0"))
	float SolvedBrightnessMultiplier = 1.5f;

private:
	void UpdateConstellation(float DeltaTime = 0.f);
	void UpdateSolvedGlow(bool bSolved, bool bPuzzleDataReady, float DeltaTime);
	void ResizeStarLights(int32 Count);
	void UpdateStarLights(const TArray<FVector, TInlineAllocator<16>>& Positions);
	void HideVisuals();
	UInstancedStaticMeshComponent* CreateInstances(FName Name, UStaticMesh* Mesh, UMaterialInterface* Material);
	static void ResizeInstances(UInstancedStaticMeshComponent* Instances, int32 Count);

	UPROPERTY() TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> PlaneMesh;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Stars;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Links;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> StarInstance;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LinkInstance;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> StarLights;

	bool bHasObservedPuzzleState = false;
	bool bWasSolved = false;
	bool bSolveFlashActive = false;
	float SolveFlashElapsed = 0.f;
	float CurrentLightMultiplier = 1.f;
	float AppliedStarIntensity = -1.f;
	float AppliedLinkIntensity = -1.f;
};
