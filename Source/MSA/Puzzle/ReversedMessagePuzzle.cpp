#include "ReversedMessagePuzzle.h"
#include "PuzzleRewardDrawer.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Net/UnrealNetwork.h"

AReversedMessagePuzzle::AReversedMessagePuzzle()
{
    PrimaryActorTick.bCanEverTick = false;

    bReplicates = true;
    bAlwaysRelevant = true;

    SceneRoot = CreateDefaultSubobject<USceneComponent>(
        TEXT("SceneRoot")
    );
    SetRootComponent(SceneRoot);

    RealityInteractionBox = CreateDefaultSubobject<UBoxComponent>(
        TEXT("RealityInteractionBox")
    );
    RealityInteractionBox->SetupAttachment(SceneRoot);

    MirrorInteractionBox = CreateDefaultSubobject<UBoxComponent>(
        TEXT("MirrorInteractionBox")
    );
    MirrorInteractionBox->SetupAttachment(SceneRoot);

    // 상호작용 시 사용하는 시선 검사에만 반응
    for (UBoxComponent* Box :
        { RealityInteractionBox.Get(), MirrorInteractionBox.Get() })
    {
        Box->SetBoxExtent(FVector(30.f, 50.f, 50.f));
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Ignore);
        Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Box->SetGenerateOverlapEvents(false);
    }
}

void AReversedMessagePuzzle::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty>& OutLifetimeProps
) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(AReversedMessagePuzzle, bIsSolved);
}

bool AReversedMessagePuzzle::IsRealityComponent(
    const UPrimitiveComponent* Component
) const
{
    return Component != nullptr
        && Component == RealityInteractionBox.Get();
}

bool AReversedMessagePuzzle::IsMirrorComponent(
    const UPrimitiveComponent* Component
) const
{
    return Component != nullptr
        && Component == MirrorInteractionBox.Get();
}

bool AReversedMessagePuzzle::SubmitAnswer(const FString& Input)
{
    if (!HasAuthority() || bIsSolved)
    {
        return false;
    }

    const FString NormalizedInput = Input.TrimStartAndEnd();

    if (!NormalizedInput.Equals(
        CorrectAnswer,
        ESearchCase::IgnoreCase
    ))
    {
        UE_LOG(LogTemp, Log, TEXT("Reversed puzzle: wrong answer."));
        return false;
    }

    bIsSolved = true;
    ForceNetUpdate();

    // 서버 화면에도 서랍 연출 적용
    OnRep_IsSolved();

    // 퍼즐 완료 시 서버에서 실행할 이벤트
    OnPuzzleSolved();

    UE_LOG(LogTemp, Log, TEXT("Reversed puzzle: solved."));
    return true;
}


void AReversedMessagePuzzle::OnRep_IsSolved()
{
    if (bIsSolved)
    {
        if (RewardDrawer)
        {
            if (HasAuthority()) RewardDrawer->OpenReward();
        }
        else
        {
            ApplySolvedState();
            OnDrawerOpened();
        }
    }
}