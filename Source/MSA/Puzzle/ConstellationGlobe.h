#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ConstellationGlobe.generated.h"

class UCameraComponent;
class USceneComponent;

UCLASS()
class MSA_API AConstellationGlobe : public AActor
{
	GENERATED_BODY()
	
public:	
	AConstellationGlobe();

	virtual void Tick(float DeltaTime) override;

	//구슬 조작을 시작하고 입력 초기화
	void BeginControl();

	//조작을 종료하고 회전 멈춤
	void EndControl();

	//X: 좌우 회전, Y: 상하 회전 입력
	void SetRotationInput(const FVector2D& Value);

protected:
	virtual void BeginPlay() override;

	// 받침대, 카메라 기준
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Constellation")
	TObjectPtr<USceneComponent> SceneRoot;

	// 별 배치 회전축
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Constellation")
	TObjectPtr<USceneComponent> RotationPivot;

	//카메라
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Constellation")
	TObjectPtr<UCameraComponent> ObservationCamera;

	//X: 구슬 중심 기준 깊이, Y: 화면에서 오른쪽 위치, Z: 화면에서 위쪽 위치
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Pattern")
	TArray<FVector> StarLayout;

	//별 연결 순서
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Pattern")
	TArray<int32> ConnectionOrder;

  //처음 시작할 때 별 배치를 돌리기 회전
  UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Pattern")
  FRotator InitialRotation = FRotator::ZeroRotator;

  //별 표시 여부 확인 (개발용)
  UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Debug")
  bool bDrawDebugStars = true;

  //문양 배치 확인용 연결선 (실제 퍼즐에서는 정렬 성공 전까지 숨기기)
  UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Debug")
  bool bDrawDebugConnections = false;

  //테스트 맵에서만 사용 (켜면 시작 시 첫 번째 로컬 플레이어 화면을 관측 카메라로 전환)
  UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Debug")
  bool bPreviewCameraOnStart = false;

  UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Debug", meta = (ClampMin = "0.1"))
  float DebugStarRadius = 3.0f;

	//초당 회전 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Control", meta = (ClampMin = "0.0"))
	float RotationSpeed = 45.0f;

private:
  //문양 데이터에서 실제 별의 월드 위치를 계산
  FVector GetStarWorldPosition(int32 StarIndex) const;

  //개발용 별, 연결선
  void DrawConstellationDebug() const;

	//플레이어가 구슬을 조작하는지 여부 확인
	bool bIsControlled = false;

	//회전 입력
	FVector2D RotationInput = FVector2D::ZeroVector;

	//현재 상하, 좌우 각도
	FRotator CurrentRotation = FRotator::ZeroRotator;
};
