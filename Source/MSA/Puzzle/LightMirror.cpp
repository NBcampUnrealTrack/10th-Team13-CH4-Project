#include "LightMirror.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"

ALightMirror::ALightMirror()
{
	PrimaryActorTick.bCanEverTick = true;

  SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
  SetRootComponent(SceneRoot);

  //거치대의 좌우 회전축
  YawPivot = CreateDefaultSubobject<USceneComponent>(TEXT("YawPivot"));
  YawPivot->SetupAttachment(SceneRoot);
  YawPivot->SetMobility(EComponentMobility::Movable);

  StandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StandMesh"));
  StandMesh->SetupAttachment(YawPivot);
  StandMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
  StandMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
  StandMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

  //거울판의 위치와 방향을 바꾸는 회전축
  MirrorPivot = CreateDefaultSubobject<USceneComponent>(TEXT("MirrorPivot"));
  MirrorPivot->SetupAttachment(YawPivot);
  MirrorPivot->SetMobility(EComponentMobility::Movable);

  MirrorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MirrorMesh"));
  MirrorMesh->SetupAttachment(MirrorPivot);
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

  //분리된 거울은 빛을 반사 X
  if (!bMirrorAttached)
  {
    return false;
  }

  const FVector MirrorFront = MirrorPivot->GetForwardVector();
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

  //A/D는 아래쪽 로컬 Z축을 중심으로 거치대 회전
  const FQuat LocalYaw =
    FRotator(0.0f, CurrentYaw, 0.0f).Quaternion();

  //W/S는 양옆 핀을 잇는 로컬 Y축을 중심으로 판을회전
  const FQuat LocalPitch =
    FRotator(CurrentPitch, 0.0f, 0.0f).Quaternion();

  YawPivot->SetRelativeRotation(InitialYawRotation * LocalYaw);
  MirrorPivot->SetRelativeRotation(InitialPitchRotation * LocalPitch);

  //키를 누르는 동안 매 프레임 찍힘 확인
  UE_LOG(LogTemp, Warning, TEXT("Mirror X=%.2f Y=%.2f | Yaw=%.2f Pitch=%.2f"),
    TurnInput, UpInput,
    YawPivot->GetRelativeRotation().Yaw,
    MirrorPivot->GetRelativeRotation().Pitch);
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

bool ALightMirror::IsMirrorSurface(const UPrimitiveComponent* Component) const
{
  return bMirrorAttached && Component == MirrorMesh.Get();
}

bool ALightMirror::IsStand(const UPrimitiveComponent* Component) const
{
  return Component == StandMesh.Get();
}

void ALightMirror::SetMirrorAttached(bool bAttached)
{
  if (bMirrorAttached == bAttached)
  {
    return;
  }

  bMirrorAttached = bAttached;

  //분리 시 남은 회전 입력값 지우기
  if (!bMirrorAttached)
  {
    EndControl();
  }

  MirrorMesh->SetVisibility(bMirrorAttached);
  MirrorMesh->SetCollisionEnabled(
    bMirrorAttached
    ? ECollisionEnabled::QueryOnly
    : ECollisionEnabled::NoCollision
  );
}

void ALightMirror::BeginPlay()
{
  Super::BeginPlay();

  //축의 초기 방향 기록
  InitialYawRotation = YawPivot->GetRelativeRotation().Quaternion();
  InitialPitchRotation = MirrorPivot->GetRelativeRotation().Quaternion();
  CurrentYaw = 0.0f;

  //빈 거치대로 시작하는 경우 거울판 숨김(서버·클라이언트 모두 BeginPlay에서 같은 상태)
  if (!bStartWithMirror)
  {
    SetMirrorAttached(false);
  }
}



