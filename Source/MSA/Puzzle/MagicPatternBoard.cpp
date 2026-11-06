#include "MagicPatternBoard.h"
#include "Components/BoxComponent.h"

AMagicPatternBoard::AMagicPatternBoard()
{
	PrimaryActorTick.bCanEverTick = false;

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
  //수정구슬 성공후 호출시 상호작용 허용
  bIsUnlocked = true;
}

bool AMagicPatternBoard::CanInteract() const
{
  //성공 하기전까지 여러번 시도가능
  return bIsUnlocked && !bIsSolved;
}

bool AMagicPatternBoard::SubmitPattern(const TArray<int32>& EnteredNodes)
{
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



