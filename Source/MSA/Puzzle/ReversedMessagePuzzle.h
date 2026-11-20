#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ReversedMessagePuzzle.generated.h"

class UBoxComponent;
class USceneComponent;
class APuzzleRewardDrawer;

UCLASS()
class MSA_API AReversedMessagePuzzle : public AActor
{
    GENERATED_BODY()

public:
    AReversedMessagePuzzle();

    virtual void GetLifetimeReplicatedProps(
        TArray<FLifetimeProperty>& OutLifetimeProps
    ) const override;

    UFUNCTION(BlueprintPure, Category = "Reversed Puzzle")
    bool IsSolved() const { return bIsSolved; }

    // 서버에서 정답을 검사할 함수
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Reversed Puzzle")
    bool SubmitAnswer(const FString& Input);

    bool IsRealityComponent(
        const UPrimitiveComponent* Component
    ) const;

    bool IsMirrorComponent(
        const UPrimitiveComponent* Component
    ) const;

protected:
    UPROPERTY(EditInstanceOnly, Category = "Puzzle|Reward")
    TObjectPtr<APuzzleRewardDrawer> RewardDrawer;

    virtual void ApplySolvedState() {}

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
    TObjectPtr<UBoxComponent> RealityInteractionBox;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
    TObjectPtr<UBoxComponent> MirrorInteractionBox;

    UPROPERTY(EditAnywhere, Category = "Reversed Puzzle")
    FString CorrectAnswer = TEXT("STAR");

    // 서랍을 여는 화면 연출에 사용
    UFUNCTION(BlueprintImplementableEvent, Category = "Reversed Puzzle")
    void OnDrawerOpened();

    // 아이템 등 서버의 성공 처리에 사용
    UFUNCTION(BlueprintImplementableEvent, Category = "Reversed Puzzle")
    void OnPuzzleSolved();

private:
    UPROPERTY(ReplicatedUsing = OnRep_IsSolved)
    bool bIsSolved = false;

    UFUNCTION()
    void OnRep_IsSolved();
};