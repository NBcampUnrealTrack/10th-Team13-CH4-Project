#include "LightMirror.h"

ALightMirror::ALightMirror()
{
	PrimaryActorTick.bCanEverTick = false;

  SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
  SetRootComponent(SceneRoot);

  MirrorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MirrorMesh"));
  MirrorMesh->SetupAttachment(SceneRoot);

  //광선 충돌검사에 사용
  MirrorMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
  MirrorMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
  MirrorMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

}

bool ALightMirror::CalculateReflection(const FVector& IncomingDirection, const FVector& SurfaceNormal, FVector& OutDirection) const
{
  OutDirection = FVector::ZeroVector;

  const FVector MirrorFront = GetActorForwardVector();
  const FVector Incoming = IncomingDirection.GetSafeNormal();
  const FVector Normal = SurfaceNormal.GetSafeNormal();

  //잘못된 방향은 계산하지 않음
  if (Incoming.IsNearlyZero() || Normal.IsNearlyZero())
  {
    return false;
  }

  //내적이 0이상이면 뒷면 또는 옆으로 들어온것으로 처리, 앞면으로 들어오면 반대로 이동
  if (FVector::DotProduct(Incoming, MirrorFront) >= KINDA_SMALL_NUMBER)
  {
    return false;
  }

  //얇은 판의 옆면에 맞았을 때 반사되는 것을 방지
  if (FVector::DotProduct(Normal, MirrorFront) < 0.95f)
  {
    return false;
  }

  // 반사 공식: R = D - 2(D·N)N, D는 입사 방향, N은 표면 법선
  OutDirection = (
    Incoming
    - 2.0f * FVector::DotProduct(Incoming, Normal) * Normal
    ).GetSafeNormal();

  return true;
}



