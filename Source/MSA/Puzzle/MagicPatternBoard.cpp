#include "MagicPatternBoard.h"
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

    UE_LOG(
        LogTemp,
        Log,
        TEXT("%s: pattern board unlocked on server."),
        *GetName()
    );
}

bool AMagicPatternBoard::CanInteract() const
{
  //성공 하기전까지 여러번 시도가능
  return bIsUnlocked && !bIsSolved;
}

bool AMagicPatternBoard::GetPatternEndpoints(int32& OutStart, int32& OutEnd) const
{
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

  if (!CanInteract() || AnswerNodes.Num() < 2 || EnteredNodes.Num() != AnswerNodes.Num())
  {
    return false;
  }

  TSet<int32> VisitedNodes;
  for (const int32 Node : EnteredNodes)
  {
    if (Node < 0 || Node >= 16 || VisitedNodes.Contains(Node))
    {
      return false;
    }

    VisitedNodes.Add(Node);
  }

  //시작점부터 끝 순서가 같으면 성공
  if (EnteredNodes != AnswerNodes)
  {
    return false;
  }

  bIsSolved = true;
  OnPatternSolved();
  return true;
}

void AMagicPatternBoard::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty>& OutLifetimeProps
) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(AMagicPatternBoard, bIsUnlocked);
    DOREPLIFETIME(AMagicPatternBoard, bIsSolved);
}

