#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MSARenderTargetMirror.generated.h"

class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class AFinalCrystalBoard;

// 렌더 타겟 평면 거울. 면 = 액터 위치, 법선 = 액터 +X. 로컬 전용(복제 안 함).
// r.AllowGlobalClipPlane=True 필요.
UCLASS()
class MSA_API AMSARenderTargetMirror : public AActor
{
	GENERATED_BODY()

public:
	AMSARenderTargetMirror();

	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return false; }

	// 지정 시점으로 1회 촬영(에디터 확인용)
	UFUNCTION(BlueprintCallable, Category = "Mirror")
	void CaptureFromView(FVector ViewLocation, FRotator ViewRotation, float FOVDegrees);

	// 렌더 타겟 크기를 뷰포트 비율에 맞춤
	UFUNCTION(BlueprintCallable, Category = "Mirror")
	void SetViewportSize(int32 Width, int32 Height);

	// 렌더 타겟·재질 준비(BeginPlay에서 호출)
	UFUNCTION(BlueprintCallable, Category = "Mirror")
	void SetupMirror();

	// 거울 면 메시 액터
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mirror")
	TObjectPtr<AActor> SurfaceActor;

	// 교체할 재질 슬롯 이름(부분 일치)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mirror")
	FString SurfaceMaterialMatch = TEXT("FinalMirror_Surface");

	// 거울 재질(텍스처 파라미터 MirrorRT)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mirror")
	TObjectPtr<UMaterialInterface> MirrorMaterial;

	// Optional baked room reflection. Using this material disables the live capture.
	UPROPERTY(EditInstanceOnly, Category = "Mirror|Surface Reflection")
	TObjectPtr<UMaterialInterface> SurfaceReflectionMaterial;

	// Source of the replicated crystal cell and reveal color for the baked reflection.
	UPROPERTY(EditInstanceOnly, Category = "Mirror|Surface Reflection")
	TObjectPtr<AFinalCrystalBoard> SurfaceReflectionBoard;

	// 촬영에서 뺄 액터
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mirror")
	TArray<TObjectPtr<AActor>> CaptureHiddenActors;

	// 뷰포트 대비 해상도
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mirror", meta = (ClampMin = "0.25", ClampMax = "1.0"))
	float ResolutionScale = 0.5f;

	// 이보다 멀면 촬영 안 함(cm)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mirror")
	float MaxCaptureDistance = 2000.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<USceneCaptureComponent2D> Capture;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> RenderTarget;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MirrorMID;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> SurfaceMesh;

	FIntPoint RTSize = FIntPoint::ZeroValue;
	bool bBenchmarkAdaptiveCapture = false;
	bool bBenchmarkCaptureDiagnostics = false;
	float BenchmarkCaptureHz = 30.f;
	float BenchmarkCaptureScaleCap = 0.375f;
	double NextAutomaticCaptureTime = 0.0;
	double LastCaptureReportTime = 0.0;
	uint64 CaptureCount = 0;
	uint64 LastReportedCaptureCount = 0;
	int32 ReflectedCrystalCell = INDEX_NONE;
	FLinearColor ReflectedCrystalColor = FLinearColor::Transparent;

	void EnsureRenderTargetSize(const FIntPoint& ViewportSize);
	void UpdateSurfaceReflection();
};
