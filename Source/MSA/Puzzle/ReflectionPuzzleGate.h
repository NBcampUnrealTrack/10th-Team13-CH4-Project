#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ReflectionPuzzleGate.generated.h"

UCLASS()
class MSA_API AReflectionPuzzleGate : public AActor
{
	GENERATED_BODY()

public:
	AReflectionPuzzleGate();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	//렌즈를 모두 장착한 영사기의 광선이 보드판에 닿았는지 확인
	//PathMirrors: 이 광선이 여기까지 오면서 반사된 거울(순서대로)
	void EvaluateHit(const FHitResult& Hit, TConstArrayView<const AActor*> PathMirrors);
	bool TryGuideBeam(TConstArrayView<const AActor*> PathMirrors, const FVector& Start,
		double Range, const FCollisionQueryParams& Query, bool bLevelRay,
		FVector& Direction, FHitResult& Hit) const;

	//보드판 열림 여부 (최종 퍼즐 전환 확인)
	bool IsOpen() const { return bIsOpen; }

protected:
	UPROPERTY(EditInstanceOnly, Category = "Reflection Puzzle")
	TObjectPtr<AActor> RealityBoard;

	UPROPERTY(EditInstanceOnly, Category = "Reflection Puzzle")
	TObjectPtr<AActor> MirrorBoard;

	//지정하면 이 목표물에 빛이 닿아야만 보드판이 사라짐(비우면 보드판 자체가 목표)
	UPROPERTY(EditInstanceOnly, Category = "Reflection Puzzle")
	TObjectPtr<AActor> TargetActor;

	//지정하면 빛이 이 거울들을 이 순서대로만 거쳐 와야 열림(비우면 경로 검사 안 함)
	UPROPERTY(EditInstanceOnly, Category = "Reflection Puzzle")
	TArray<TObjectPtr<AActor>> RequiredMirrors;

private:
	bool MatchesRequiredPathPrefix(TConstArrayView<const AActor*> PathMirrors) const;

	//늦게 접속한 플레이어에게도 보드판이 열린 상태를 전달
	UPROPERTY(ReplicatedUsing = OnRep_IsOpen)
	bool bIsOpen = false;

	UFUNCTION()
	void OnRep_IsOpen();
};
