#include "ConstellationGlobe.h"
#include "ConstellationTrace.h"
#include "LightEmitter.h"
#include "ConstellationGlobeVFXComponent.h"
#include "PuzzleRewardDrawer.h"

#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "MagicPatternBoard.h"
#include "ConstellationChessBoard.h"
#include "EngineUtils.h"

namespace
{
    FVector GridStarOffset(int32 Node, double Depth)
    {
        constexpr double CellSpacing = 13.0;
        constexpr int32 Middle = ConstellationTrace::GridSize / 2;
        const int32 Row = Node / ConstellationTrace::GridSize;
        const int32 Column = Node % ConstellationTrace::GridSize;
        return FVector(Depth, (Column - Middle) * CellSpacing, (Middle - Row) * CellSpacing);
    }
}

AConstellationGlobe::AConstellationGlobe()
{
    bReplicates = true;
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

    if (HasAuthority())
    {
        SelectPattern();

        CurrentRotation = FRotator(
            InitialRotation.Pitch,
            InitialRotation.Yaw,
            0.f
        );

        if (bRandomizeInitialRotation)
        {
            const float Pitch = FMath::FRandRange(20.f, 45.f);
            const float Yaw = FMath::FRandRange(35.f, 80.f);

            CurrentRotation = FRotator(
                FMath::RandBool() ? Pitch : -Pitch,
                FMath::RandBool() ? Yaw : -Yaw,
                0.f
            );
        }
    }

    // 서버 초기값 또는 이미 받은 복제값을 화면에 반영
    OnRep_CurrentRotation();

    // 자동 카메라 미리보기는 혼자 실행할 때 사용
    if (bPreviewCameraOnStart && GetNetMode() == NM_Standalone)
    {
        if (APlayerController* PC =
            GetWorld()->GetFirstPlayerController())
        {
            if (PC->IsLocalController())
            {
                PC->SetViewTargetWithBlend(this, 0.f);
            }
        }
    }
}

FVector AConstellationGlobe::GetStarWorldPosition(int32 StarIndex) const
{
  return StarLayout.IsValidIndex(StarIndex)
    ? GetStarWorldPositionForOffset(StarLayout[StarIndex])
    : RotationPivot->GetComponentLocation();
}

FVector AConstellationGlobe::GetAlignedGridWorldPosition(int32 Node) const
{
  return GetStarWorldPositionForOffset(GridStarOffset(Node, 0.0));
}

FVector AConstellationGlobe::GetStarWorldPositionForOffset(const FVector& Star) const
{
  const FVector PivotLocation = RotationPivot->GetComponentLocation();
  const FQuat CameraRotation = ObservationCamera->GetComponentQuat();

  //카메라 좌표계에서 X는 앞, Y는 오른쪽, Z는 위
  const FVector PivotInCamera = CameraRotation.UnrotateVector(
    PivotLocation - ObservationCamera->GetComponentLocation()
  );

  if (PivotInCamera.X <= 1.0)
  {
    return PivotLocation;
  }

  //정답 평면의 각 점을 향하는 시선 위에 별 배치
  const double Depth = FMath::Max(PivotInCamera.X + Star.X, 1.0);
  const double Scale = Depth / PivotInCamera.X;

  const FVector StarInCamera(
    Depth,
    (PivotInCamera.Y + Star.Y) * Scale,
    (PivotInCamera.Z + Star.Z) * Scale
  );

  const FVector ReferenceOffset = CameraRotation.RotateVector(
    StarInCamera - PivotInCamera
  );
  const FVector StarInRoot = SceneRoot->GetComponentQuat().UnrotateVector(
    ReferenceOffset
  );

  return PivotLocation
    + RotationPivot->GetComponentQuat().RotateVector(StarInRoot);
}

void AConstellationGlobe::DrawConstellationDebug() const
{
  const UConstellationGlobeVFXComponent* Visuals = FindComponentByClass<UConstellationGlobeVFXComponent>();
  if (Visuals && Visuals->IsActive())
  {
    return;
  }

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
      //선택된 문양의 별 번호 쌍을 선으로 연결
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
  TArray<int32> RandomCandidates;
  for (int32 Candidate = 0; Candidate < Patterns.Num(); ++Candidate)
  {
    const FName Id = Patterns[Candidate].PatternId;
    if (!ConstellationTrace::GetRoute(Id).IsEmpty())
    {
      RandomCandidates.Add(Candidate);
    }
  }
  if (bRandomizePattern && RandomCandidates.IsEmpty())
  {
    return;
  }
  const int32 Index = bRandomizePattern
    ? RandomCandidates[FMath::RandRange(0, RandomCandidates.Num() - 1)]
    : FMath::Clamp(PreviewPatternIndex, 0, LastIndex);

  const FConstellationPattern& Pattern = Patterns[Index];
  SelectedPatternId = Pattern.PatternId;
  if (HasAuthority())
  {
    for (TActorIterator<ALightEmitter> It(GetWorld()); It; ++It)
    {
      It->SetTutorialPattern(SelectedPatternId);
    }
  }

  //별자리의 가로/세로 폭을 기존의 65%로 줄이기
  constexpr float PatternScale = 0.65f;

  const TConstArrayView<int32> Route = ConstellationTrace::GetRoute(SelectedPatternId);
  if (IsValid(LinkedPatternBoard) && !Route.IsEmpty())
  {
    for (int32 StarIndex = 0; StarIndex < Route.Num(); ++StarIndex)
    {
      const double Depth = (-40.0 + (StarIndex % 5) * 20.0) * PatternScale;
      StarLayout.Add(GridStarOffset(Route[StarIndex], Depth));
      if (StarIndex > 0)
      {
        ActiveEdges.Emplace(StarIndex - 1, StarIndex);
      }
    }
    return;
  }

  for (int32 StarIndex = 0; StarIndex < Pattern.Points.Num(); ++StarIndex)
  {
    const FVector2D& Point = Pattern.Points[StarIndex];

    const float Depth = -40.0f + (StarIndex % 5) * 20.0f;

    //구슬 안에서 회전할 때도 별이 튀어나오지 않도록 세 축을 줄임
    StarLayout.Emplace(Depth * PatternScale, Point.X * PatternScale, Point.Y * PatternScale);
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
}

void AConstellationGlobe::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

  if (HasAuthority() && bIsControlled && !bIsSolved)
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
  UpdateRotationSoundState();
  //별배치 확인
  DrawConstellationDebug();
}

void AConstellationGlobe::BeginControl()
{
    if (!HasAuthority())
    {
        return;
    }

    RotationInput = FVector2D::ZeroVector;
    bIsControlled = true;
}

void AConstellationGlobe::EndControl()
{
    if (!HasAuthority())
    {
        return;
    }

    RotationInput = FVector2D::ZeroVector;
    bIsControlled = false;
    AlignmentHoldSeconds = 0.f;

    UpdateRotationSoundState();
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

    if (!IsScreenShapeAligned())
    {
        AlignmentHoldSeconds = 0.0f;
        return;
    }

    AlignmentHoldSeconds += DeltaTime;

    if (AlignmentHoldSeconds < RequiredHoldSeconds)
    {
        return;
    }

    // 정답으로 보정하고 회전을 잠근 뒤 성공 처리
    bIsSolved = true;
    RotationInput = FVector2D::ZeroVector;

    if (!GetAlignedTracePattern().IsNone())
    {
        // Settle into the aligned pose so the 3D stars and projected hint share the same points.
        CurrentRotation = FRotator::ZeroRotator;
        OnRep_CurrentRotation();
        LinkedPatternBoard->UnlockFromGlobe(SelectedPatternId, this);
    }
    else
    {
        if (IsValid(LinkedPatternBoard))
        {
            LinkedPatternBoard->Unlock();
        }
        UnlockReward();
    }
    ForceNetUpdate();

    for (TActorIterator<AConstellationChessBoard> It(GetWorld()); It; ++It)
    {
        if (It->GetBoardWorld() == EPlayerWorld::Reality)
        {
            It->ActivatePattern(SelectedPatternId);
            break;
        }
    }

    // 기존 퍼즐 완료 연출 유지
    OnConstellationSolved(SelectedPatternId);
}

bool AConstellationGlobe::IsScreenShapeAligned() const
{
  if (StarLayout.Num() < 2 || ActiveEdges.IsEmpty())
  {
    return false;
  }

  const FQuat CameraRotation = ObservationCamera->GetComponentQuat();
  const FVector CameraLocation = ObservationCamera->GetComponentLocation();

  TArray<FVector2D> ObservedPoints;
  ObservedPoints.Reserve(StarLayout.Num());

  FVector2D ObservedCenter = FVector2D::ZeroVector;
  FVector2D TargetCenter = FVector2D::ZeroVector;

  for (int32 Index = 0; Index < StarLayout.Num(); ++Index)
  {
    //현재 회전이 적용된 별을 관측 카메라 좌표계로 변환
    const FVector StarInCamera = CameraRotation.UnrotateVector(
      GetStarWorldPosition(Index) - CameraLocation
    );

    if (StarInCamera.X <= 1.0)
    {
      return false;
    }

    const FVector2D Projected(
      StarInCamera.Y / StarInCamera.X,
      StarInCamera.Z / StarInCamera.X
    );

    ObservedPoints.Add(Projected);
    ObservedCenter += Projected;
    TargetCenter += FVector2D(StarLayout[Index].Y, StarLayout[Index].Z);
  }

  ObservedCenter /= StarLayout.Num();
  TargetCenter /= StarLayout.Num();

  double ObservedRadius = 0.0;
  double TargetRadius = 0.0;

  for (int32 Index = 0; Index < StarLayout.Num(); ++Index)
  {
    const FVector2D Target(StarLayout[Index].Y, StarLayout[Index].Z);

    ObservedRadius = FMath::Max(
      ObservedRadius, (ObservedPoints[Index] - ObservedCenter).Size()
    );
    TargetRadius = FMath::Max(
      TargetRadius, (Target - TargetCenter).Size()
    );
  }

  if (ObservedRadius <= UE_SMALL_NUMBER || TargetRadius <= UE_SMALL_NUMBER)
  {
    return false;
  }

  for (int32 Index = 0; Index < StarLayout.Num(); ++Index)
  {
    const FVector2D Target(StarLayout[Index].Y, StarLayout[Index].Z);
    const FVector2D ObservedNormalized =
      (ObservedPoints[Index] - ObservedCenter) / ObservedRadius;
    const FVector2D TargetNormalized =
      (Target - TargetCenter) / TargetRadius;

    //같은 번호의 별끼리 비교, 화면상 방향도 일치
    if ((ObservedNormalized - TargetNormalized).Size() > ScreenShapeTolerance)
    {
      return false;
    }
  }

  return true;
}

void AConstellationGlobe::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty>& OutLifetimeProps
) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(AConstellationGlobe, StarLayout);
    DOREPLIFETIME(AConstellationGlobe, SelectedPatternId);
    DOREPLIFETIME(AConstellationGlobe, ActiveEdges);
    DOREPLIFETIME(AConstellationGlobe, CurrentRotation);
    DOREPLIFETIME(AConstellationGlobe, bIsSolved);
    DOREPLIFETIME(AConstellationGlobe, bRewardUnlocked);
    DOREPLIFETIME(AConstellationGlobe, bIsRotating);
}

void AConstellationGlobe::OnRep_CurrentRotation()
{
    if (RotationPivot)
    {
        RotationPivot->SetRelativeRotation(CurrentRotation);
    }
}

void AConstellationGlobe::OpenSolvedDrawer()
{
    //서버와 각 클라이언트에서 해결 상태에 따라 한 번만 열기
    if (bRewardUnlocked && !IsValid(RewardDrawer) && !bSolvedDrawerOpened && IsValid(SolvedDrawer))
    {
        SolvedDrawer->AddActorWorldOffset(SolvedDrawerOpenOffset);
        bSolvedDrawerOpened = true;
    }
}

FName AConstellationGlobe::GetAlignedTracePattern() const
{
    return bIsSolved && IsValid(LinkedPatternBoard) && !ConstellationTrace::GetRoute(SelectedPatternId).IsEmpty()
        ? SelectedPatternId : NAME_None;
}

void AConstellationGlobe::UnlockReward()
{
    if (!HasAuthority() || !bIsSolved || bRewardUnlocked)
    {
        return;
    }

    bRewardUnlocked = true;
    if (IsValid(RewardDrawer))
    {
        RewardDrawer->OpenReward();
    }
    OnRep_RewardUnlocked();
    ForceNetUpdate();
}

void AConstellationGlobe::OnRep_RewardUnlocked()
{
    OpenSolvedDrawer();
}

void AConstellationGlobe::OnRep_IsSolved()
{
    if (bIsSolved)
    {
        OnConstellationSolved(SelectedPatternId);
    }
}

void AConstellationGlobe::SetObservationActive(bool bActive)
{
    OnObservationChanged(bActive);
}

void AConstellationGlobe::UpdateRotationSoundState()
{
    if (!HasAuthority())
    {
        return;
    }

    const bool bShouldRotate =
        bIsControlled
        && !bIsSolved
        && !RotationInput.IsNearlyZero()
        && RotationSpeed > 0.f;

    if (bIsRotating == bShouldRotate)
    {
        return;
    }

    bIsRotating = bShouldRotate;
    OnRep_IsRotating();
    ForceNetUpdate();
}

void AConstellationGlobe::OnRep_IsRotating()
{
    if (GetNetMode() != NM_DedicatedServer)
    {
        OnRotationSoundChanged(bIsRotating);
    }
}