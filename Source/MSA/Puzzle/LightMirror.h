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

	virtual void Tick(float DeltaTime) override;

	//거울 조작을 시작할때
	void BeginControl();

	//거울 조작을 종료할때
	void EndControl();

	//좌우 입력을 전달 (-1은 왼쪽, 1은 오른쪽)
	void SetTurnInput(float Value);

	//상하 입력전달 (-1은 하, 1은 상)
	void SetUpInput(float value);

protected:
	//거울 액터의 위치와 회전 기준
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<USceneComponent> SceneRoot;

	//실제 충돌 표면
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<UStaticMeshComponent> MirrorMesh;

	//맵에 배치된 초기 회전 저장
	virtual void BeginPlay() override;

	//초당 회전 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror|Control", meta = (ClampMin = "0.0"))
	float RotationSpeed = 45.0f;

	//왼쪽으로 회전할 수 있는 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror|Control", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxLeftAngle = 180.0f;

	//오른쪽으로 회전할 수 있는 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror|Control", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxRightAngle = 180.0f;

	//위로 회전 할수 있는 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror|Control", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float MaxUpAngle = 90.0f;

	//아래로 회전 할수 있는 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror|Control", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float MaxDownAngle = 90.0f;

private:
	//조작 여부
	bool bIsControlled = false;

	//좌우 입력 값
	float TurnInput = 0.0f;

	//상하 입력 값
	float UpInput = 0.0f;

	float CurrentYaw = 0.0f;

	float CurrentPitch = 0.0f;

	FQuat InitialRotation = FQuat::Identity;
};
