#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LightMirror.generated.h"

class USceneComponent;
class UStaticMeshComponent;

UCLASS()
class MSA_API ALightMirror : public AActor
{
	GENERATED_BODY()
	
public:	
	ALightMirror();

	//입사 방향과 충돌 표면 법선으로 반사 방향 계산 거울 뒷면에서 들어오면 false 반환
	bool CalculateReflection(
		const FVector& IncomingDirection,
		const FVector& SurfaceNormal,
		FVector& OutDirection) const;

protected:
	//거울 액터의 위치와 회전 기준
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<USceneComponent> SceneRoot;

	//실제 충돌 표면
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<UStaticMeshComponent> MirrorMesh;
};
