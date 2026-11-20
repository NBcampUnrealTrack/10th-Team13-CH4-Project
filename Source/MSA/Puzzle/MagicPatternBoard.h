#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MagicPatternBoard.generated.h"

class UBoxComponent;
class AConstellationGlobe;

UCLASS()
class MSA_API AMagicPatternBoard : public AActor
{
	GENERATED_BODY()
	
public:	
	AMagicPatternBoard();

	//수정 구슬 클리어시 작동
	void Unlock();
	void UnlockFromGlobe(FName Pattern, AConstellationGlobe* Globe);
	int32 GetGridSize() const;
	bool HasGlobePattern() const;

	bool CanInteract() const;
	bool GetPatternEndpoints(int32& OutStart, int32& OutEnd) const;

	//점 번호 순서대로 검사
	UFUNCTION(BlueprintCallable, Category = "Magic Pattern")
	bool SubmitPattern(const TArray<int32>& EnteredNodes);

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps
	) const override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Magic Pattern")
	TObjectPtr<UBoxComponent> InteractionBox;

	// 4x4 판으로 왼쪽부터 0~15번 (정답)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Magic Pattern")
	TArray<int32> AnswerNodes = { 12, 8, 5, 1, 2, 7, 11, 14, 9, 6, 10 };

	//정답을 맞추면 호출
	UFUNCTION(BlueprintImplementableEvent, Category = "Magic Pattern")
	void OnPatternSolved();

	
private:
    UPROPERTY(Replicated)
    FName TracePattern = NAME_None;

    TWeakObjectPtr<AConstellationGlobe> RewardGlobe;

public:
    UPROPERTY(Replicated)
	bool bIsUnlocked = false;

	UPROPERTY(Replicated)
	bool bIsSolved = false;

};
