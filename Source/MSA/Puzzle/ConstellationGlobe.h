#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ConstellationGlobe.generated.h"

class UCameraComponent;
class USceneComponent;
class AMagicPatternBoard;
class APuzzleRewardDrawer;

USTRUCT(BlueprintType)
struct FConstellationPattern
{
	GENERATED_BODY()

	//문양을 로그와 성공 이벤트에서 식별
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pattern")
	FName PatternId = NAME_None;

	//정답 화면의 별 좌표 X는 오른쪽, Y는 위쪽
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pattern")
	TArray<FVector2D> Points;

	//각 선의 양 끝에 있는 별 인덱스
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pattern")
	TArray<FIntPoint> Edges;
};

UCLASS()
class MSA_API AConstellationGlobe : public AActor
{
	GENERATED_BODY()
	
public:	
	AConstellationGlobe();

	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps
	) const override;
	//구슬 조작을 시작하고 입력 초기화
	void BeginControl();

	//조작을 종료하고 회전 멈춤
	void EndControl();

	//X: 좌우 회전, Y: 상하 회전 입력
	void SetRotationInput(const FVector2D& Value);

	// 조작하는 플레이어 화면의 관측 연출 처리
	void SetObservationActive(bool bActive);

	FName GetAlignedTracePattern() const;
	FVector GetAlignedGridWorldPosition(int32 Node) const;
	void UnlockReward();

protected:
	virtual void BeginPlay() override;

	//관측 시작, 종료에 맞춰 외형 전환
	UFUNCTION(BlueprintImplementableEvent, Category = "Constellation|View")
	void OnObservationChanged(bool bIsObserving);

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
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadOnly,
		Category = "Constellation|Pattern")
	TArray<FVector> StarLayout;

	//별 연결 순서
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Pattern")
	TArray<int32> ConnectionOrder;

	//실행할 때 선택할 별자리
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Pattern")
	TArray<FConstellationPattern> Patterns;

	//끄면 지정한 문양을 고정 테스트
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Pattern")
	bool bRandomizePattern = true;

	//테스트용 
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Pattern",
		meta = (ClampMin = "0"))
	int32 PreviewPatternIndex = 0;

	//이번 판에서 선택 문양
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly,
		Category = "Constellation|Pattern")
	FName SelectedPatternId = NAME_None;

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

	//켜면 시작 각도를 섞기
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Pattern")
	bool bRandomizeInitialRotation = true;

	//정답 방향과 현재 방향 사이의 허용 오차
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Alignment",
		meta = (ClampMin = "0.01"))
	float ScreenShapeTolerance = 0.10f;

	//허용 범위 안에서 연속으로 유지할 시간
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constellation|Alignment",
		meta = (ClampMin = "0.0"))
	float RequiredHoldSeconds = 0.5f;

	//정렬 성공 시 효과음이나 문양 완성 연출 (추후 추가)
	UFUNCTION(BlueprintImplementableEvent, Category = "Constellation|Alignment")
	void OnConstellationSolved(FName PatternId);

	//맵에 배치된 수정구슬에서 열어줄 판 지정
	UPROPERTY(EditInstanceOnly, Category = "Constellation|Magic Pattern")
	TObjectPtr<AMagicPatternBoard> LinkedPatternBoard;

	//수정구슬을 맞췄을 때 열리는 하단 서랍
	UPROPERTY(EditInstanceOnly, Category = "Constellation|Reward")
	TObjectPtr<AActor> SolvedDrawer;

	UPROPERTY(EditInstanceOnly, Category = "Constellation|Reward")
	TObjectPtr<APuzzleRewardDrawer> RewardDrawer;

	UPROPERTY(EditInstanceOnly, Category = "Constellation|Reward")
	FVector SolvedDrawerOpenOffset = FVector(0.0, 30.0, 0.0);

	bool bSolvedDrawerOpened = false;
	void OpenSolvedDrawer();

	UFUNCTION(BlueprintImplementableEvent, Category = "Constellation|Audio")
	void OnRotationSoundChanged(bool bShouldPlay);

private:
  friend class UConstellationGlobeVFXComponent;
  //문양 데이터에서 실제 별의 월드 위치를 계산
  FVector GetStarWorldPosition(int32 StarIndex) const;
  FVector GetStarWorldPositionForOffset(const FVector& Star) const;

  //개발용 별, 연결선
  void DrawConstellationDebug() const;

	//플레이어가 구슬을 조작하는지 여부 확인
	bool bIsControlled = false;

	//회전 입력
	FVector2D RotationInput = FVector2D::ZeroVector;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentRotation)
	FRotator CurrentRotation = FRotator::ZeroRotator;

	UPROPERTY(Replicated)
	TArray<FIntPoint> ActiveEdges;

	UPROPERTY(ReplicatedUsing = OnRep_IsSolved)
	bool bIsSolved = false;

    UPROPERTY(ReplicatedUsing = OnRep_RewardUnlocked)
    bool bRewardUnlocked = false;

    UFUNCTION()
    void OnRep_RewardUnlocked();

	//기존 별 배치에 적용
	void SelectPattern();


	//현재 정답 범위 안에 연속으로 머문 시간
	float AlignmentHoldSeconds = 0.0f;

	//이번 프레임의 회전을 반영한 후 통과 여부를 검사
	void UpdateAlignment(float DeltaTime);

	//현재 관측 화면의 별 배치가 정답 문양과 맞는지 검사
	bool IsScreenShapeAligned() const;

	UFUNCTION()
	void OnRep_CurrentRotation();

	UFUNCTION()
	void OnRep_IsSolved();

	UPROPERTY(ReplicatedUsing = OnRep_IsRotating)
	bool bIsRotating = false;

	void UpdateRotationSoundState();

	UFUNCTION()
	void OnRep_IsRotating();

};
