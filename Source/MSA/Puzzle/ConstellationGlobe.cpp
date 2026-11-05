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


  //점을 순서대로 연결, 문양별로 필요한 닫힌 선이나 가지를더해주기
  auto AddPattern = [this](
    const TCHAR* Name,
    TArray<FVector2D> Points,
    const TArray<FIntPoint>& ExtraEdges)
    {
      FConstellationPattern& Pattern = Patterns.AddDefaulted_GetRef();
      Pattern.PatternId = FName(Name);
      Pattern.Points = MoveTemp(Points);

      for (int32 Index = 1; Index < Pattern.Points.Num(); ++Index)
      {
        Pattern.Edges.Emplace(Index - 1, Index);
      }

      Pattern.Edges.Append(ExtraEdges);
    };

  //백조
  AddPattern(TEXT("Swan"), {
      {-80, 45}, {-40, 20}, {-25, -20}, {-60, -50}, {0, -65},
      {45, -45}, {25, 5}, {20, 45}, {45, 65}, {70, 40}
    }, { {2, 4} });

  //고래
  AddPattern(TEXT("Whale"), {
      {-85, -15}, {-55, 15}, {-15, 25}, {25, 10}, {50, -10},
      {65, 20}, {45, 55}, {70, 40}, {90, 60}
    }, { {5, 8} });

  //여우
  AddPattern(TEXT("Fox"), {
      {-65, -20}, {0, -70}, {65, -20}, {80, 65},
      {30, 20}, {-30, 20}, {-80, 65}, {-75, 10}
    }, { {7, 0} });

  //왕관
  AddPattern(TEXT("Crown"), {
      {-75, -50}, {-90, 45}, {-40, 0}, {0, 70},
      {40, 0}, {90, 45}, {75, -50}, {0, -55}
    }, { {7, 0} });

  //활
  AddPattern(TEXT("Bow"), {
      {-25, 75}, {20, 55}, {45, 20}, {45, -20},
      {20, -55}, {-25, -75}, {-55, 0}
    }, { {6, 0} });

  //돛배
  AddPattern(TEXT("Sailboat"), {
      {-10, 75}, {30, 30}, {65, -25}, {90, -25}, {60, -65},
      {-60, -65}, {-90, -25}, {-10, -25}
    }, { {7, 0}, {7, 2} });
}

void AConstellationGlobe::BeginPlay()
{
	Super::BeginPlay();

  //한 판에 하나의 문양을 선택
  SelectPattern();

  //초기 회전으로 별 배치 틀기
  CurrentRotation = FRotator(
    InitialRotation.Pitch,
    InitialRotation.Yaw,
    0.0f
  );

  if (bRandomizeInitialRotation)
  {
    const float Pitch = FMath::FRandRange(20.0f, 45.0f);
    const float Yaw = FMath::FRandRange(35.0f, 80.0f);

    CurrentRotation = FRotator(
      FMath::RandBool() ? Pitch : -Pitch,
      FMath::RandBool() ? Yaw : -Yaw,
      0.0f
    );
  }

  //시작 각도를 실제 별 회전축 반영
  RotationPivot->SetRelativeRotation(CurrentRotation);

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

  if (bDrawDebugConnections || bIsSolved)
  {
    for (const FIntPoint& Edge : ActiveEdges)
    {
      // 선택된 문양의 별 번호 쌍을 선으로 연결합니다.
      DrawDebugLine(
        World,
        GetStarWorldPosition(Edge.X),
        GetStarWorldPosition(Edge.Y),
        bIsSolved ? FColor(255, 210, 80) : FColor(80, 120, 150),
        false,
        -1.0f,
        0,
        1.0f
      );
    }
  }
}

void AConstellationGlobe::SelectPattern()
{
  //이번 판의 별과 연결선을 새로 구성
  StarLayout.Reset();
  ActiveEdges.Reset();
  SelectedPatternId = NAME_None;

  if (Patterns.IsEmpty())
  {
    return;
  }

  const int32 LastIndex = Patterns.Num() - 1;
  const int32 Index = bRandomizePattern
    ? FMath::RandRange(0, LastIndex)
    : FMath::Clamp(PreviewPatternIndex, 0, LastIndex);

  const FConstellationPattern& Pattern = Patterns[Index];
  SelectedPatternId = Pattern.PatternId;

  for (int32 StarIndex = 0; StarIndex < Pattern.Points.Num(); ++StarIndex)
  {
    const FVector2D& Point = Pattern.Points[StarIndex];

    const float Depth = -40.0f + (StarIndex % 5) * 20.0f;
    StarLayout.Emplace(Depth, Point.X, Point.Y);
  }

  for (const FIntPoint& Edge : Pattern.Edges)
  {
    if (Edge.X != Edge.Y
      && StarLayout.IsValidIndex(Edge.X)
      && StarLayout.IsValidIndex(Edge.Y))
    {
      ActiveEdges.Add(Edge);
    }
  }

  UE_LOG(LogTemp, Log, TEXT("Selected constellation: %s"),
    *SelectedPatternId.ToString());
}

void AConstellationGlobe::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

  if (bIsControlled && !bIsSolved)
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

    //정답 방향과 비교
    UpdateAlignment(DeltaTime);
  }

  //별배치 확인
  DrawConstellationDebug();
}

void AConstellationGlobe::BeginControl()
{
  //초기화
  RotationInput = FVector2D::ZeroVector;
  bIsControlled = true;

  //화면용 외형 전환
  OnObservationChanged(true);
}

void AConstellationGlobe::EndControl()
{
  //조작 종료 후에도 마지막 입력 유지
  RotationInput = FVector2D::ZeroVector;
  bIsControlled = false;

  //관측을 종료시 유지시간 초기화
  AlignmentHoldSeconds = 0.0f;

  //평상시 외형 전환
  OnObservationChanged(false);
}

void AConstellationGlobe::SetRotationInput(const FVector2D& Value)
{
  RotationInput = bIsControlled
    ? Value.GetClampedToMaxSize(1.0f)
    : FVector2D::ZeroVector;
}

void AConstellationGlobe::UpdateAlignment(float DeltaTime)
{
  if (ActiveEdges.IsEmpty())
  {
    return;
  }

  const double ErrorDegrees = FMath::RadiansToDegrees(
    CurrentRotation.Quaternion().AngularDistance(FQuat::Identity)
  );

  if (ErrorDegrees > AlignmentToleranceDegrees)
  {
    //범위를 벗어나면 유지 시간을 초기화
    AlignmentHoldSeconds = 0.0f;
    return;
  }

  AlignmentHoldSeconds += DeltaTime;
  if (AlignmentHoldSeconds < RequiredHoldSeconds)
  {
    return;
  }

  //정답으로 보정하고 회전을 잠근 뒤 성공 이벤트를 한번 호출
  bIsSolved = true;
  RotationInput = FVector2D::ZeroVector;
  CurrentRotation = FRotator::ZeroRotator;
  RotationPivot->SetRelativeRotation(CurrentRotation);

  UE_LOG(LogTemp, Log, TEXT("Constellation solved: %s"),
    *SelectedPatternId.ToString());

  OnConstellationSolved(SelectedPatternId);
}

