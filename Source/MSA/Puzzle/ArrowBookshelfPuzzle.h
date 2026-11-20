#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "../MSATypes.h"
class UPrimitiveComponent;
#include "ArrowBookshelfPuzzle.generated.h"

class USceneComponent;
class APuzzleRewardDrawer;
class UBoxComponent;

// 책에 표시하거나 플레이어가 입력할 화살표
UENUM(BlueprintType)
enum class EBookshelfArrow : uint8
{
    Up    UMETA(DisplayName = "Up"),
    Down  UMETA(DisplayName = "Down"),
    Left  UMETA(DisplayName = "Left"),
    Right UMETA(DisplayName = "Right")
};

UCLASS()
class MSA_API AArrowBookshelfPuzzle : public AActor
{
    GENERATED_BODY()

public:
    AArrowBookshelfPuzzle();

    virtual void GetLifetimeReplicatedProps(
        TArray<FLifetimeProperty>& OutLifetimeProps
    ) const override;

    // 서버에서 입력한 화살표 순서를 검사
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bookshelf Puzzle")
    bool SubmitSequence(const TArray<EBookshelfArrow>& Input);

    UFUNCTION(BlueprintPure, Category = "Bookshelf Puzzle")
    bool IsSolved() const;

    UFUNCTION(BlueprintPure, Category = "Bookshelf Puzzle")
    TArray<EBookshelfArrow> GetBookArrows() const;

    UFUNCTION(BlueprintPure, Category = "Bookshelf Puzzle")
    TArray<int32> GetBookOrder() const;

    // 해당 세계의 상호작용 영역 반환
    UBoxComponent* GetInteractionBox(EPlayerWorld World) const;

    // 서버가 실제로 누른 책이나 버튼을 판별
    bool ProcessInteraction(
        UPrimitiveComponent* HitComponent,
        EPlayerWorld World,
        FString& OutMessage
    );

    bool IsWithinInputRange(const FVector& PlayerLocation) const;

    bool IsInputComponent(
        const UPrimitiveComponent* Component
    ) const;
protected:
    UPROPERTY(EditInstanceOnly, Category = "Puzzle|Reward")
    TObjectPtr<APuzzleRewardDrawer> RewardDrawer;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly,
        Category = "Bookshelf Puzzle")
    TObjectPtr<USceneComponent> SceneRoot;

    // 현실 책장 앞에 배치할 상호작용 영역
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly,
        Category = "Bookshelf Puzzle")
    TObjectPtr<UBoxComponent> RealityInteractionBox;

    // 거울 책장 앞에 배치할 상호작용 영역
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly,
        Category = "Bookshelf Puzzle")
    TObjectPtr<UBoxComponent> MirrorInteractionBox;

    // 배열의 0번이 1번 책, 3번이 4번 책
    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "Bookshelf Puzzle|Clue")
    TArray<EBookshelfArrow> BookArrows = {
        EBookshelfArrow::Up,
        EBookshelfArrow::Left,
        EBookshelfArrow::Down,
        EBookshelfArrow::Right
    };

    // 책 번호는 사람이 읽는 1~4 기준
    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "Bookshelf Puzzle|Clue")
    TArray<int32> BookOrder = { 3, 1, 4, 2 };

    // 서버에서 처음 정답을 맞혔을 때 실행
    UFUNCTION(BlueprintImplementableEvent,
        Category = "Bookshelf Puzzle")
    void OnPuzzleSolved();

    // 서버와 클라이언트에서 서랍 열림 연출 실행
    UFUNCTION(BlueprintImplementableEvent,
        Category = "Bookshelf Puzzle")
    void OnDrawerOpened();

    // 현실의 책 1~4
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly,
        Category = "Bookshelf Puzzle|Interaction")
    TArray<TObjectPtr<UBoxComponent>> RealityBookBoxes;

    // 거울의 책 1~4
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly,
        Category = "Bookshelf Puzzle|Interaction")
    TArray<TObjectPtr<UBoxComponent>> MirrorBookBoxes;

    // 거울의 버튼. 순서는 Up, Down, Left, Right
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly,
        Category = "Bookshelf Puzzle|Interaction")
    TArray<TObjectPtr<UBoxComponent>> MirrorButtonBoxes;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly,
        Category = "Bookshelf Puzzle|Interaction")
    TObjectPtr<UBoxComponent> MirrorInputBox;
private:
    UPROPERTY(ReplicatedUsing = OnRep_IsSolved)
    bool bIsSolved = false;

    UFUNCTION()
    void OnRep_IsSolved();

    // 거울 플레이어가 누른 순서를 서버에서 저장
    TArray<EBookshelfArrow> EnteredArrows;
};