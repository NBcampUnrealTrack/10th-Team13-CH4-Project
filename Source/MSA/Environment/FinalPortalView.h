#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FinalPortalView.generated.h"

class AFinalPuzzleController;
class APawn;
class USceneCaptureComponent2D;
class USpotLightComponent;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
class UMaterialInstanceDynamic;
class UMaterialInterface;

/** Local rendering for the open final portal. Passage is validated separately on the server. */
UCLASS()
class MSA_API UFinalPortalView : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void OpenForPuzzle(AFinalPuzzleController& Puzzle);
	void ShowHiddenEndingGlass(AFinalPuzzleController& Puzzle);
	void RestoreHiddenEndingGlass();
	void Close();
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "Final Portal")
	bool IsCaptureActive() const { return ActiveSurface != INDEX_NONE; }

	UFUNCTION(BlueprintPure, Category = "Final Portal")
	int64 GetCaptureCount() const { return CaptureCount; }

private:
	struct FSurface
	{
		FTransform Transform;
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		int32 Slot = INDEX_NONE;
	};

	void StartView(AFinalPuzzleController& Puzzle, bool bShowClosedGlass);
	bool EnsureCapture();
	bool EnsureTarget(FIntPoint ViewportSize, double Coverage);
	void UpdateCapturePrimitives(const FSurface& Destination, const APawn& Viewer);
	void UpdateCapturePlayer(int32 ExitIndex, const APawn& Viewer);
	void UpdateView(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void SetActiveSurface(int32 Index);

	FSurface Surfaces[2];
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;
	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Capture;
	UPROPERTY(Transient)
	TObjectPtr<USpotLightComponent> PortalFill;
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> RenderTarget;
	FDelegateHandle WorldTickHandle;
	TWeakObjectPtr<AActor> HiddenEndingSubject;
	bool bClosedGlass = false;
	FIntPoint TargetSize = FIntPoint::ZeroValue;
	double HalfWidth = 0.0;
	double HalfHeight = 0.0;
	double NextCaptureTime = 0.0;
	double NextPrimitivesUpdate = 0.0;
	int32 ActiveSurface = INDEX_NONE;
	int64 CaptureCount = 0;
};
