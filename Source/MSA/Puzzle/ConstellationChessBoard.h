#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "../MSATypes.h"
#include "ConstellationChessBoard.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UCameraComponent;
class UBoxComponent;

UCLASS()
class MSA_API AConstellationChessBoard : public AActor
{
	GENERATED_BODY()
	
public:	
	AConstellationChessBoard();

	//플레이어 화면 기준으로 한칸 이동 X: 행 Y: 열
	bool TryMove(EPlayerWorld PlayerWorld, const FIntPoint& ViewDelta);

	//현실판 기준 칸 반환
	FIntPoint GetCurrentCell() const;

protected:
	virtual void BeginPlay() override;

public:	
	virtual void Tick(float DeltaTime) override;


private:
	//활 경로 (테스트)
	TArray<FIntPoint> PathCells = {
				{3, 1}, {3, 2}, {2, 2}, {2, 3}, {1, 3}, {1, 4},
				{0, 4}, {0, 5}, {1, 5}, {1, 6}, {2, 6}, {2, 7},
				{3, 7}, {4, 7}, {5, 7}, {5, 6}, {6, 6}, {6, 5},
				{7, 5}, {7, 4}, {6, 4}, {6, 3}, {5, 3}, {5, 2},
				{5, 1}, {4, 1}, {4, 2}, {4, 3}, {4, 4}, {4, 5}
	};

	//0이면 출발칸에서 시작 성공 할때마다 1씩 증가
	int32 PathStep = 0;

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

	//Tile0-0부터 Tile7-7까지 행 순서대로 저장
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Tiles;

	UPROPERTY(EditDefaultsOnly, Category = "Chess Board|Visual")
	float PieceHeightOffset = 5.0f;

	//블루프린트에 배치된 타일을 이름으로 찾아 등록
	bool CacheTiles();

	//테스트
	UPROPERTY(EditInstanceOnly, Category = "Chess Board|Debug")
	bool bPreviewFirstTwoMoves = false;

	//행과 열을 실제 맵 좌표로 변환
	FVector GetCellWorldLocation(const FIntPoint& Cell) const;

	//현재 진행 위치에 맞춰 고양이 배치
	void RefreshPieceVisual();

	//플레이어가 판을 바라보고 E를 눌렀을 때 감지되는 범위
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chess Board|Interaction",
		meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBoxComponent> InteractionBox;
};
