#include "LightMirror.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"

ALightMirror::ALightMirror()
{
	PrimaryActorTick.bCanEverTick = true;

  SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
  SetRootComponent(SceneRoot);

  MirrorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MirrorMesh"));
  MirrorMesh->SetupAttachment(SceneRoot);
  SceneRoot->SetMobility(EComponentMobility::Movable);
  MirrorMesh->SetMobility(EComponentMobility::Movable);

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

void ALightMirror::Tick(float DeltaTime)
{
  Super::Tick(DeltaTime);

  if (!bIsControlled || (FMath::IsNearlyZero(TurnInput) && FMath::IsNearlyZero(UpInput)))
  {
    return;
  }

  //일정한 속도로 회전 (좌우)
  const float YawDelta = TurnInput * RotationSpeed * DeltaTime;

  //일정한 속도로 회전 (상하)
  const float PitchDelta = UpInput * RotationSpeed * DeltaTime;

  //좌우 회전 범위를 제한
  CurrentYaw = FMath::Clamp(
    CurrentYaw + YawDelta,
    -MaxLeftAngle,
    MaxRightAngle
  );

  //상화 회전 범위를 제한
  CurrentPitch = FMath::Clamp(
    CurrentPitch + PitchDelta,
    -MaxDownAngle,
    MaxUpAngle
  );

  const FQuat LocalAimRotation =
    FRotator(CurrentPitch, CurrentYaw, 0.0f).Quaternion();

  SetActorRotation(InitialRotation * LocalAimRotation);
}

void ALightMirror::BeginControl()
{
  TurnInput = 0.0f;
  UpInput = 0.0f;
  bIsControlled = true;
}

void ALightMirror::EndControl()
{
  TurnInput = 0.0f;
  UpInput = 0.0f;
  bIsControlled = false;
}

void ALightMirror::SetTurnInput(float Value)
{
  //조작 중에만 -1부터 1 사이의 입력값 저장
  TurnInput = bIsControlled ? FMath::Clamp(Value, -1.0f, 1.0f) : 0.0f;
}

void ALightMirror::SetUpInput(float Value)
{
  //조작 중에만 -1부터 1사이의 입력값 저장
  UpInput = bIsControlled ? FMath::Clamp(Value, -1.0f, 1.0f) : 0.0f;
}

void ALightMirror::BeginPlay()
{
  Super::BeginPlay();

  //맵에서 지정한 거울 방향을 회전 기준으로 저장
  InitialRotation = GetActorQuat();
  CurrentYaw = 0.0f;
}



