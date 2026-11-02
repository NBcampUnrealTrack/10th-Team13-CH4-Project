#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LightEmitter.generated.h"

class UArrowComponent;
class USceneComponent;

UCLASS()
class MSA_API ALightEmitter : public AActor
{
	GENERATED_BODY()
	
public:	
	ALightEmitter();

	virtual void Tick(float DeltaTime) override;

	//플레이어가 상호작용을 시작할 때
	void BeginControl();

	//플레이어가 상호작용을 끝낼 때
	void EndControl();

	//플레이어의 좌우 입력 전달 (-1: 왼쪽, 0: 정지, 1: 오른쪽)
	void SetTurnInput(float Value);
protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light")
	TObjectPtr<UArrowComponent> BeamOrigin;

	//빛의 최대 도달 거리 (단위는 cm)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	float MaxDistance = 10000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	bool bDrawDebug = true;

	//발사 방향 회전 축
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light|Aim")
	TObjectPtr<USceneComponent> AimPivot;

	//좌우 회전 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Aim",
		meta = (ClampMin = "0.0"))
	float RotationSpeed = 45.0f;

	//초기 방향을 기준으로 왼쪽으로 최대회전 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Aim",
		meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxLeftAngle = 60.0f;

	//초기 방향을 기준으로 오른쪽으로 최대회전 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Aim",
		meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxRightAngle = 60.0f;

private:
	//발사방향 충돌 검사 끝위치 계산
	void UpdateBeam();

	//현재 발사기를 조작중인지 확인
	bool bIsControlled = false;

	//플레이어에게 전달 받은 좌우 입력값
	float TurnInput = 0.f;

	//초기 방향을 기준으로 현재 회전한 각도
	float CurrentYaw = 0.f;

	//입력값과 경과 시간으로 회전
	void UpdateAim(float DeltaTime);
};
