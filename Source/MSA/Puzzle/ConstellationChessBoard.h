#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "../MSATypes.h"
#include "ConstellationChessBoard.generated.h"

class USceneComponent;
class APuzzleRewardDrawer;
class UStaticMeshComponent;
class UCameraComponent;
class UBoxComponent;
class UTextRenderComponent;

USTRUCT()
struct FConstellationChessState
{
	GENERATED_BODY()

	//수정구슬에서 확정한 문양과 실제 이동 기록을 함께 복제
	UPROPERTY()
	FName PatternId = NAME_None;

	UPROPERTY()
	TArray<FIntPoint> WalkedCells;
};

UCLASS()
class MSA_API AConstellationChessBoard : public AActor
{
	GENERATED_BODY()
	
public:	
	AConstellationChessBoard();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	//자식 블루프린트의 액터 태그로 판이 속한 세계를 구분
	EPlayerWorld GetBoardWorld() const;

	//수정구슬을 맞춘 뒤 서버에서 해당 문양의 경로를 시작
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Chess Board")
	void ActivatePattern(FName PatternId);

	UFUNCTION(BlueprintPure, Category = "Chess Board")
	FName GetActivePatternId() const;

	UFUNCTION(BlueprintPure, Category = "Chess Board")
	static TArray<FIntPoint> GetAnswerCells(FName PatternId);

	UFUNCTION(BlueprintPure, Category = "Chess Board")
	bool IsSolved() const;

	//플레이어 화면 기준으로 한칸 이동 X: 행 Y: 열
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Chess Board")
	bool TryMove(EPlayerWorld PlayerWorld, const FIntPoint& ViewDelta);

	//현재 별자리는 유지하고 시작 칸으로 초기화함
	bool ResetProgress();

	//현실판 기준 칸 반환
	FIntPoint GetCurrentCell() const;

protected:
	virtual void BeginPlay() override;
	UFUNCTION(BlueprintImplementableEvent, Category = "Chess Board|Audio")
	void OnPieceMoved();
	UFUNCTION(BlueprintImplementableEvent, Category = "Chess Board|Audio")
	void OnChessResult(bool bSuccess);

public:	
	virtual void Tick(float DeltaTime) override;


private:
	//현실 체스판의 경로를 완성했을 때 열리는 보상 서랍
	UPROPERTY(EditInstanceOnly, Category = "Chess Board|Reward")
	TObjectPtr<APuzzleRewardDrawer> RewardDrawer;


	UPROPERTY(ReplicatedUsing = OnRep_PuzzleState)
	FConstellationChessState PuzzleState;

	//같은 레벨에 배치된 반대 세계의 판
	TWeakObjectPtr<AConstellationChessBoard> OtherBoard;

	const AConstellationChessBoard* GetStateBoard() const;

	UFUNCTION()
	void OnRep_PuzzleState();

	//체스판 전체의 위치와 회전 기준값
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chess Board",
		meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> SceneRoot;

	//탑뷰에서 맨 왼쪽 위 타일 중심
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chess Board",
		meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> GridOrigin;

	//고양이 메시와 크기는 블루프린트에서 지정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chess Board",
		meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> PieceMesh;

	//고정 탑뷰 카메라
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chess Board|Camera",
		meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> TopViewCamera;

	//탑뷰에 해금 상태와 경로 판정 결과를 표시
	UPROPERTY(VisibleAnywhere, Category = "Chess Board|Camera")
	TObjectPtr<UTextRenderComponent> ResultText;

	//Tile0-0부터 Tile7-7까지 행 순서대로 저장
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Tiles;

	UPROPERTY(EditDefaultsOnly, Category = "Chess Board|Visual")
	float PieceHeightOffset = 5.0f;

	//블루프린트에 배치된 타일을 이름으로 찾아 등록
	bool CacheTiles();
	void AlignMirrorCameraWithHintShelf();

	//테스트
	UPROPERTY(EditInstanceOnly, Category = "Chess Board|Debug")
	bool bPreviewFirstTwoMoves = false;

	//PIE에서 활성화된 별자리의 전체 정답 경로를 표시
	UPROPERTY(EditAnywhere, Category = "Chess Board|Debug")
	bool bShowDebugAnswerPath = true;

	//행과 열을 실제 맵 좌표로 변환
	FVector GetCellWorldLocation(const FIntPoint& Cell) const;

	//현재 진행 위치에 맞춰 고양이 배치
	void RefreshPieceVisual();

	//플레이어가 판을 바라보고 E를 눌렀을 때 감지되는 범위
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chess Board|Interaction",
		meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBoxComponent> InteractionBox;

	UFUNCTION(NetMulticast, Reliable)
	void MulticastPieceMoved(bool bReachedGoal, bool bSuccess);
};
