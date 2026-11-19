#include "MagicPatternBoard.h"
#include "ConstellationGlobe.h"
#include "ConstellationTrace.h"
#include "Net/UnrealNetwork.h"
#include "Components/BoxComponent.h"


AMagicPatternBoard::AMagicPatternBoard()
{
	PrimaryActorTick.bCanEverTick = false;
    bReplicates = true;

  InteractionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBox"));
  SetRootComponent(InteractionBox);

  //메시가 없어도 기존 상호작용 가능
  InteractionBox->InitBoxExtent(FVector(15.0f, 55.0f, 55.0f));
  InteractionBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
  InteractionBox->SetCollisionResponseToAllChannels(ECR_Ignore);
  InteractionBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void AMagicPatternBoard::Unlock()
{
    if (!HasAuthority())
    {
        return;
    }

    bIsUnlocked = true;
}

void AMagicPatternBoard::UnlockFromGlobe(FName Pattern, AConstellationGlobe* Globe)
{
    if (!HasAuthority())
    {
        return;
    }

    RewardGlobe = Globe;
    TracePattern = ConstellationTrace::GetRoute(Pattern).IsEmpty() ? NAME_None : Pattern;
    Unlock();
    ForceNetUpdate();
}

int32 AMagicPatternBoard::GetGridSize() const
{
    return HasGlobePattern() ? ConstellationTrace::GridSize : 4;
}

bool AMagicPatternBoard::HasGlobePattern() const
{
    return !TracePattern.IsNone();
}

bool AMagicPatternBoard::CanInteract() const
{
  //성공 하기전까지 여러번 시도가능
  return bIsUnlocked && !bIsSolved;
}

bool AMagicPatternBoard::GetPatternEndpoints(int32& OutStart, int32& OutEnd) const
{
    const TConstArrayView<int32> Route = ConstellationTrace::GetRoute(TracePattern);
    if (!Route.IsEmpty())
    {
        OutStart = ConstellationTrace::MirrorNode(Route[0]);
        OutEnd = ConstellationTrace::MirrorNode(Route.Last());
        return true;
    }

    if (AnswerNodes.Num() < 2)
    {
        return false;
    }

    OutStart = AnswerNodes[0];
    OutEnd = AnswerNodes.Last();
    return OutStart != OutEnd;
}

bool AMagicPatternBoard::SubmitPattern(const TArray<int32>& EnteredNodes)
{
  if (!HasAuthority())
  {
        return false;
  }

    const TConstArrayView<int32> Route = ConstellationTrace::GetRoute(TracePattern);
    const bool bMirrorRoute = !Route.IsEmpty();
    const TConstArrayView<int32> Answer = bMirrorRoute ? Route : TConstArrayView<int32>(AnswerNodes.GetData(), AnswerNodes.Num());
    if (!CanInteract() || Answer.Num() < 2 || EnteredNodes.Num() != Answer.Num())
    {
        return false;
    }

    const int32 GridSize = GetGridSize();
    TSet<int32> VisitedNodes;
    for (int32 Index = 0; Index < Answer.Num(); ++Index)
    {
        const int32 Node = EnteredNodes[Index];
        const int32 Expected = bMirrorRoute ? ConstellationTrace::MirrorNode(Answer[Index]) : Answer[Index];
        if (Node < 0 || Node >= GridSize * GridSize || Node != Expected || VisitedNodes.Contains(Node))
        {
            return false;
        }
        VisitedNodes.Add(Node);
    }

    bIsSolved = true;
    if (AConstellationGlobe* Globe = RewardGlobe.Get())
    {
        Globe->UnlockReward();
    }
  OnPatternSolved();
  return true;
}

void AMagicPatternBoard::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty>& OutLifetimeProps
) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(AMagicPatternBoard, TracePattern);
    DOREPLIFETIME(AMagicPatternBoard, bIsUnlocked);
    DOREPLIFETIME(AMagicPatternBoard, bIsSolved);
}

