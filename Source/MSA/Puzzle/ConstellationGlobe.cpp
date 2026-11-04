#include "ConstellationGlobe.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

AConstellationGlobe::AConstellationGlobe()
{
	PrimaryActorTick.bCanEverTick = true;

  SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
  SetRootComponent(SceneRoot);

  RotationPivot = CreateDefaultSubobject<USceneComponent>(TEXT("RotationPivot")
  );
  RotationPivot->SetupAttachment(SceneRoot);

  ObservationCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera")
  );
  ObservationCamera->SetupAttachment(SceneRoot);

  //카메라는 구슬 중심에서 -X 방향으로 떨어져 +X를 바라보기
  ObservationCamera->SetRelativeLocation(FVector(-450.0f, 0.0f, 0.0f));
  ObservationCamera->SetRelativeRotation(FRotator::ZeroRotator);
  ObservationCamera->SetFieldOfView(45.0f);
  ObservationCamera->bUsePawnControlRotation = false;

  StarLayout = {
        FVector(-40.0f, -60.0f,  70.0f),
        FVector(35.0f,  60.0f,  40.0f),
        FVector(-20.0f, -40.0f,  10.0f),
        FVector(45.0f,  55.0f, -25.0f),
        FVector(-35.0f, -55.0f, -65.0f),
        FVector(15.0f,  45.0f, -90.0f)
  };

  //처음에는 배열 순서대로 연결하는 문양을 사용
  ConnectionOrder = { 0, 1, 2, 3, 4, 5 };
}

void AConstellationGlobe::BeginPlay()
{
	Super::BeginPlay();

  //초기 회전으로 별 배치 틀기
  CurrentRotation = FRotator(
    InitialRotation.Pitch,
    InitialRotation.Yaw,
    0.0f
  );

  //개발용 카메라 전환
  if (bPreviewCameraOnStart)
  {
    if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
    {
      if (PC->IsLocalController())
      {
        PC->SetViewTargetWithBlend(this, 0.0f);
      }
    }
  }
}

FVector AConstellationGlobe::GetStarWorldPosition(int32 StarIndex) const
{
  if (!StarLayout.IsValidIndex(StarIndex))
  {
    return GetActorLocation();
  }

  const FVector& Layout = StarLayout[StarIndex];

  const float CameraDistance = -ObservationCamera->GetRelativeLocation().X;

  const float Depth = FMath::Max(Layout.X,-CameraDistance + 1.0f);

  const float PerspectiveScale = (CameraDistance + Depth) / CameraDistance; 
  
  const FVector LocalPosition(Depth,
    Layout.Y * PerspectiveScale,
    Layout.Z * PerspectiveScale
  );

  //월드 좌표로 변환
  return RotationPivot->GetComponentTransform().TransformPosition(LocalPosition);
}

void AConstellationGlobe::DrawConstellationDebug() const
{
  UWorld* World = GetWorld();
  if (!World)
  {
    return;
  }

  if (bDrawDebugStars)
  {
    for (int32 Index = 0; Index < StarLayout.Num(); ++Index)
    {
      //디버그
      DrawDebugSphere(
        World,
        GetStarWorldPosition(Index),
        DebugStarRadius,
        12,
        FColor::Yellow,
        false,
        -1.0f
      );
    }
  }

  if (bDrawDebugConnections)
  {
    for (int32 Index = 1; Index < ConnectionOrder.Num(); ++Index)
    {
      const int32 From = ConnectionOrder[Index - 1];
      const int32 To = ConnectionOrder[Index];

      //배열 범위를 벗어나지 않게
      if (!StarLayout.IsValidIndex(From) || !StarLayout.IsValidIndex(To))
      {
        continue;
      }

      //연결선도 별과 같은 회전축을 기준으로 표시
      DrawDebugLine(
        World,
        GetStarWorldPosition(From),
        GetStarWorldPosition(To),
        FColor::Cyan,
        false,
        -1.0f,
        0,
        2.0f
      );
    }
  }
}

void AConstellationGlobe::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

  if (bIsControlled)
  {
    //A/D는 좌우, W/S는 상하 회전
    CurrentRotation.Yaw = FMath::UnwindDegrees(
      CurrentRotation.Yaw
      + RotationInput.X * RotationSpeed * DeltaTime
    );

    CurrentRotation.Pitch = FMath::UnwindDegrees(
      CurrentRotation.Pitch
      + RotationInput.Y * RotationSpeed * DeltaTime
    );

    RotationPivot->SetRelativeRotation(CurrentRotation);
  }

  //별배치 확인
  DrawConstellationDebug();
}

void AConstellationGlobe::BeginControl()
{
  //초기화
  RotationInput = FVector2D::ZeroVector;
  bIsControlled = true;
}

void AConstellationGlobe::EndControl()
{
  //조작 종료 후에도 마지막 입력 유지
  RotationInput = FVector2D::ZeroVector;
  bIsControlled = false;
}

void AConstellationGlobe::SetRotationInput(const FVector2D& Value)
{
  RotationInput = bIsControlled
    ? Value.GetClampedToMaxSize(1.0f)
    : FVector2D::ZeroVector;
}

