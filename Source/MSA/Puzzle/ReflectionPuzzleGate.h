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
	void EvaluateHit(const FHitResult& Hit);

	//보드판 열림 여부 (최종 퍼즐 전환 확인)
	bool IsOpen() const { return bIsOpen; }

protected:
	UPROPERTY(EditInstanceOnly, Category = "Reflection Puzzle")
	TObjectPtr<AActor> RealityBoard;

	UPROPERTY(EditInstanceOnly, Category = "Reflection Puzzle")
	TObjectPtr<AActor> MirrorBoard;

private:
	//늦게 접속한 플레이어에게도 보드판이 열린 상태를 전달
	UPROPERTY(ReplicatedUsing = OnRep_IsOpen)
	bool bIsOpen = false;

	UFUNCTION()
	void OnRep_IsOpen();
};
