#include "MagicPatternWidget.h"

#include "MagicPatternBoard.h"
#include "ConstellationTrace.h"
#include "ConstellationGlobe.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "SceneView.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"

#include "../Player/ArukielCharacter.h"

namespace
{
  constexpr double HitRadius = 22.0;
  constexpr double MaxDotSpacing = 116.0;

  const FLinearColor TrailColor(0.0f, 0.85f, 1.0f);
  const FLinearColor StartColor(1.0f, 0.68f, 0.12f);
  const FLinearColor EndColor(0.48f, 1.0f, 0.62f);
}

TSharedRef<SWidget> UMagicPatternWidget::RebuildWidget()
{
  // WBP Designer에 루트가 있으면 그 레이아웃을 사용
  if (ClueGlobe.IsValid())
  {
    return SNew(SBorder)
      .BorderImage(FCoreStyle::Get().GetBrush("NoBrush"))
      .Padding(0.0f);
  }

  if (GetRootWidget())
  {
    return Super::RebuildWidget();
  }

  return SNew(SBorder)
    .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
    .BorderBackgroundColor(FLinearColor(0.015f, 0.025f, 0.06f, 0.94f))
    .Padding(0.0f);
}

bool UMagicPatternWidget::OpenBoard(AMagicPatternBoard* Board)
{
  APlayerController* PC = GetOwningPlayer();
  if (!PC || !PC->IsLocalController() || !IsValid(Board)
    || !Board->CanInteract() || IsInViewport())
  {
    return false;
  }

  SubmissionFeedback = FText::GetEmpty();
  TargetBoard = Board;
  bSubmissionPending = false;
  EnteredNodes.Reset();

  //위젯을 화면에 붙인 뒤 키보드 포커스를 넘기기
  SetIsFocusable(true);
  if (!AddToPlayerScreen(50))
  {
    TargetBoard.Reset();
    return false;
  }
  
  FInputModeUIOnly InputMode;
  InputMode.SetWidgetToFocus(TakeWidget());
  InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);

  //위젯을 소유하는 컨트롤러에 입력 모드와 커서를 함께 설정
  PC->SetInputMode(InputMode);
  PC->SetShowMouseCursor(true);
  return true;
}

bool UMagicPatternWidget::OpenClue(AConstellationGlobe* Globe)
{
  if (IsInViewport() || !IsValid(Globe) || Globe->GetAlignedTracePattern().IsNone())
  {
    return false;
  }

  ClueGlobe = Globe;
  ForceVolatile(true);
  SetVisibility(ESlateVisibility::HitTestInvisible);
  return AddToPlayerScreen(49);
}

int32 UMagicPatternWidget::GetGridSize() const
{
  if (const AMagicPatternBoard* Board = TargetBoard.Get())
  {
    return Board->GetGridSize();
  }
  return ClueGlobe.IsValid() ? ConstellationTrace::GridSize : 4;
}

void UMagicPatternWidget::CloseBoard()
{
  if (UWorld* World = GetWorld())
  {
    World->GetTimerManager().ClearTimer(SuccessCloseTimer);
  }
  SubmissionFeedback = FText::GetEmpty();
  bSubmissionPending = false;
  bIsDrawing = false;
  EnteredNodes.Reset();
  TargetBoard.Reset();

  if (APlayerController* PC = GetOwningPlayer())
  {
    //닫은 뒤 마우스 시정과 캐릭터 이동 다시 사용 가능
    PC->SetInputMode(FInputModeGameOnly());
    PC->SetShowMouseCursor(false);
  }

  RemoveFromParent();
}

FReply UMagicPatternWidget::NativeOnPreviewKeyDown(
  const FGeometry& Geometry, const FKeyEvent& Event)
{

  if (Event.GetKey() == EKeys::E)
  {
    if (Event.IsRepeat() || bSubmissionPending)
    {
      return FReply::Handled();
    }

    CloseBoard();
    return FReply::Handled().ReleaseMouseCapture();
  }

  return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FVector2D UMagicPatternWidget::GetDotCenter(
  const FGeometry& Geometry, int32 Node) const
{
  const FVector2D Size = Geometry.GetLocalSize();

  //작은 화면에서도 점판이 화면 안에 들어오도록 간격을 조절
  const int32 GridSize = GetGridSize();
  const double Extent = FMath::Min(Size.X, Size.Y);
  const double Spacing = GridSize == ConstellationTrace::GridSize
    ? FMath::Min(92.0, Extent / 7.5)
    : FMath::Min(MaxDotSpacing, Extent / 5.0);
  const int32 Row = Node / GridSize;
  const int32 Column = Node % GridSize;
  const double Middle = (GridSize - 1) * 0.5;

  return Size * 0.5 + FVector2D(
    (Column - Middle) * Spacing,
    (Row - Middle) * Spacing
  );
}

void UMagicPatternWidget::AddDotsAlongSegment(
  const FGeometry& Geometry,
  const FVector2D& From,
  const FVector2D& To)
{
  struct FDotHit
  {
    int32 Node;
    double AlongSegment;
  };

  const int32 GridSize = GetGridSize();
  const int32 DotCount = GridSize * GridSize;
  TArray<FDotHit, TInlineAllocator<ConstellationTrace::DotCount>> Hits;
  const FVector2D Segment = To - From;
  const double LengthSquared = Segment.SizeSquared();

  //화면이 작아져도 이웃한 점의 입력 범위가 겹치지 않게 함
  const double Spacing = (
    GetDotCenter(Geometry, 1) - GetDotCenter(Geometry, 0)
    ).Size();
  const double Radius = FMath::Min(HitRadius, Spacing * 0.4);

  for (int32 Node = 0; Node < DotCount; ++Node)
  {
    if (EnteredNodes.Contains(Node))
    {
      continue;
    }

    const FVector2D Center = GetDotCenter(Geometry, Node);

    //이동 구간에서 점의 중심과 가장 가까운 위치찾기
    double T = 0.0;
    if (LengthSquared > UE_SMALL_NUMBER)
    {
      T = FMath::Clamp(
        FVector2D::DotProduct(Center - From, Segment) / LengthSquared,
        0.0, 1.0
      );
    }

    const FVector2D Nearest = From + Segment * T;
    if ((Center - Nearest).SizeSquared() <= Radius * Radius)
    {
      Hits.Add({ Node, T });
    }
  }

  //한번의 마우스 이벤트에서 여러 점을 지나면 이동 방향대로 기록
  Hits.Sort([](const FDotHit& A, const FDotHit& B)
    {
      return A.AlongSegment < B.AlongSegment;
    });

  for (const FDotHit& Hit : Hits)
  {
    EnteredNodes.Add(Hit.Node);
    OnNodeConnected();
  }
}

FReply UMagicPatternWidget::NativeOnMouseButtonDown(
  const FGeometry& Geometry, const FPointerEvent& Event)
{
   if (bSubmissionPending)
   {
        return FReply::Handled();
   }

  if (Event.GetEffectingButton() != EKeys::LeftMouseButton || bIsDrawing)
  {
    return FReply::Unhandled();
  }

  EnteredNodes.Reset();

  //그릴 때 쓰는 좌표와 비교하기 위해 화면 좌표를 위젯 좌표로 변경
  CursorLocal = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
  AddDotsAlongSegment(Geometry, CursorLocal, CursorLocal);

  //빈 공간에서 누른 경우에는 시작점을 기록하지 않기
  if (EnteredNodes.IsEmpty())
  {
    return FReply::Handled();
  }

  bIsDrawing = true;

  return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UMagicPatternWidget::NativeOnMouseMove(
  const FGeometry& Geometry, const FPointerEvent& Event)
{
  if (!bIsDrawing)
  {
    return FReply::Unhandled();
  }

  const FVector2D NextCursor =
    Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());

  AddDotsAlongSegment(Geometry, CursorLocal, NextCursor);
  CursorLocal = NextCursor;
  return FReply::Handled();
}

FReply UMagicPatternWidget::NativeOnMouseButtonUp(
    const FGeometry& Geometry,
    const FPointerEvent& Event
)
{
    if (!bIsDrawing ||
        Event.GetEffectingButton() != EKeys::LeftMouseButton)
    {
        return FReply::Unhandled();
    }

    const FVector2D EndCursor =
        Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());

    AddDotsAlongSegment(Geometry, CursorLocal, EndCursor);
    bIsDrawing = false;

    AMagicPatternBoard* Board = TargetBoard.Get();

    APlayerController* PC = GetOwningPlayer();
    AArukielCharacter* Character =
        PC ? Cast<AArukielCharacter>(PC->GetPawn()) : nullptr;

    if (!IsValid(Board) || !Character)
    {
        CloseBoard();
        return FReply::Handled().ReleaseMouseCapture();
    }

    // 호스트에서는 결과가 즉시 올 수도 있어 요청 전에 설정
    SubmissionFeedback = FText::GetEmpty();
    bSubmissionPending = true;
    Character->SubmitMagicPattern(Board, EnteredNodes);

    return FReply::Handled().ReleaseMouseCapture();
}

void UMagicPatternWidget::NativeOnMouseCaptureLost(
  const FCaptureLostEvent& Event)
{
  Super::NativeOnMouseCaptureLost(Event);

  //창을 전환하는 등 드래그가 끊기면 진행 중인 입력을 취소
  if (bIsDrawing)
  {
    bIsDrawing = false;
    EnteredNodes.Reset();
  }
}

int32 UMagicPatternWidget::NativePaint(
  const FPaintArgs& Args,
  const FGeometry& Geometry,
  const FSlateRect& CullingRect,
  FSlateWindowElementList& DrawElements,
  int32 LayerId,
  const FWidgetStyle& Style,
  bool bParentEnabled) const
{
  //배경 위에 선을 그리고, 선 위에 점
  const int32 LineLayer = Super::NativePaint(
    Args, Geometry, CullingRect, DrawElements,
    LayerId, Style, bParentEnabled
  ) + 1;

  auto DrawLine = [&](int32 Layer, TArray<FVector2f> Points,
    const FLinearColor& Color, float Thickness)
    {
      FSlateDrawElement::MakeLines(
        DrawElements, Layer, Geometry.ToPaintGeometry(),
        MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness
      );
    };

  const int32 GridSize = GetGridSize();
  const int32 DotCount = GridSize * GridSize;
  const AConstellationGlobe* Globe = ClueGlobe.Get();
  const TConstArrayView<int32> ClueRoute = Globe
    ? ConstellationTrace::GetRoute(Globe->GetAlignedTracePattern()) : TConstArrayView<int32>();
  TArray<FVector2D, TInlineAllocator<ConstellationTrace::DotCount>> ClueCenters;
  if (Globe)
  {
    const APlayerController* PC = GetOwningPlayer();
    const ULocalPlayer* Player = PC ? PC->GetLocalPlayer() : nullptr;
    FSceneViewProjectionData Projection;
    if (ClueRoute.IsEmpty() || !Player || !Player->ViewportClient ||
        !Player->GetProjectionData(Player->ViewportClient->Viewport, Projection))
    {
      return LineLayer;
    }

    const FIntRect& PlayerRect = Projection.GetViewRect();
    if (PlayerRect.Width() <= 0 || PlayerRect.Height() <= 0)
    {
      return LineLayer;
    }

    // The player widget fills the unconstrained view. Projection still uses the rendered view,
    // so any aspect-ratio bars stay included without adding the PIE window's desktop position.
    const FMatrix WorldToView = Projection.ComputeViewProjectionMatrix();
    const FVector2D ViewOrigin(PlayerRect.Min);
    const FVector2D ViewToWidgetScale = Geometry.GetLocalSize() / FVector2D(PlayerRect.Size());
    for (int32 Node = 0; Node < DotCount; ++Node)
    {
      FVector2D PixelPosition;
      if (!FSceneView::ProjectWorldToScreen(Globe->GetAlignedGridWorldPosition(Node),
          Projection.GetConstrainedViewRect(), WorldToView, PixelPosition))
      {
        return LineLayer;
      }

      ClueCenters.Add((PixelPosition - ViewOrigin) * ViewToWidgetScale);
    }

    const FLinearColor GridColor(0.52f, 0.70f, 0.82f, 0.25f);
    for (int32 Index = 0; Index < GridSize; ++Index)
    {
      const int32 RowStart = Index * GridSize;
      DrawLine(LineLayer, {
          FVector2f(ClueCenters[RowStart]),
          FVector2f(ClueCenters[RowStart + GridSize - 1])
        }, GridColor, 1.0f);
      DrawLine(LineLayer, {
          FVector2f(ClueCenters[Index]),
          FVector2f(ClueCenters[DotCount - GridSize + Index])
        }, GridColor, 1.0f);
    }
  }

  if (EnteredNodes.Num() >= 2)
  {
    //기록된 점의 순서를 그대로 이으기
    TArray<FVector2f> Path;
    for (const int32 Node : EnteredNodes)
    {
      Path.Add(FVector2f(GetDotCenter(Geometry, Node)));
    }
    DrawLine(LineLayer, MoveTemp(Path), TrailColor, 3.0f);
  }

  if (bIsDrawing && !EnteredNodes.IsEmpty())
  {
    //마지막으로 연결한 점부터 커서까지 옅은 선을 표시
    DrawLine(LineLayer, {
        FVector2f(GetDotCenter(Geometry, EnteredNodes.Last())),
        FVector2f(CursorLocal)
      }, FLinearColor(0.0f, 0.85f, 1.0f, 0.35f), 2.0f);
  }

  int32 StartNode = INDEX_NONE;
  int32 EndNode = INDEX_NONE;
  const AMagicPatternBoard* Board = TargetBoard.Get();
  if (!ClueRoute.IsEmpty())
  {
    StartNode = ClueRoute[0];
    EndNode = ClueRoute.Last();
  }
  else if (Board)
  {
    Board->GetPatternEndpoints(StartNode, EndNode);
  }

  for (int32 Node = 0; Node < DotCount; ++Node)
  {
    const FVector2D Center = Globe ? ClueCenters[Node] : GetDotCenter(Geometry, Node);
    const bool bIsStart = StartNode == Node;
    const bool bIsEnd = EndNode == Node;
    const bool bIsEndpoint = bIsStart || bIsEnd;
    if (Globe && !bIsEndpoint && ClueRoute.Contains(Node))
    {
      continue;
    }

    const FLinearColor DotColor = Globe
      ? FLinearColor(0.69f, 0.83f, 0.94f, 0.55f)
      : (EnteredNodes.Contains(Node) ? TrailColor : FLinearColor::White);
    const FLinearColor Color = bIsStart ? StartColor : (bIsEnd ? EndColor : DotColor);
    const double DotRadius = bIsEndpoint ? 8.0 : (Globe ? 3.0 : 5.0);

    //텍스처 없이도 원형 점이 보이도록 함
    TArray<FVector2f> Circle;
    int32 Sides = 20;
    if (GridSize == ConstellationTrace::GridSize && (bIsStart || bIsEnd))
    {
      Sides = bIsStart ? 3 : 4;
    }
    for (int32 Step = 0; Step <= Sides; ++Step)
    {
      const double Angle = 2.0 * PI * Step / Sides - PI * 0.5;
      Circle.Add(FVector2f(Center + FVector2D(
        FMath::Cos(Angle), FMath::Sin(Angle)
      ) * DotRadius));
    }

    DrawLine(LineLayer + 2, MoveTemp(Circle), Color, Globe && !bIsEndpoint ? 1.5f : 3.0f);

    if (bIsStart || bIsEnd)
    {
      const FText Label = bIsStart
        ? NSLOCTEXT("MagicPattern", "PathStart", "\uCD9C\uBC1C")
        : NSLOCTEXT("MagicPattern", "PathEnd", "\uB3C4\uCC29");
      const FVector2D Position = Center + FVector2D(-13.0, -30.0);
      FSlateDrawElement::MakeText(
        DrawElements, LineLayer + 2,
        Geometry.ToPaintGeometry(FVector2f(48.0f, 20.0f),
          FSlateLayoutTransform(FVector2f(Position))),
        Label, FCoreStyle::GetDefaultFontStyle("Bold", 14),
        ESlateDrawEffect::None, Color);
    }
  }

  if (!SubmissionFeedback.IsEmpty())
  {
    const FVector2D Position = GetDotCenter(Geometry, DotCount - GridSize) + FVector2D(0.0, 24.0);
    const FLinearColor Color = bSubmissionPending
      ? FLinearColor(0.45f, 1.0f, 0.55f)
      : FLinearColor(1.0f, 0.55f, 0.48f);
    FSlateDrawElement::MakeText(
      DrawElements, LineLayer + 2,
      Geometry.ToPaintGeometry(FVector2f(220.0f, 28.0f),
        FSlateLayoutTransform(FVector2f(Position))),
      SubmissionFeedback, FCoreStyle::GetDefaultFontStyle("Bold", 18),
      ESlateDrawEffect::None, Color);
    return LineLayer + 2;
  }

  return LineLayer + 2;
}

void UMagicPatternWidget::HandleSubmissionResult(
    AMagicPatternBoard* Board,
    bool bSuccess
)
{
    if (!IsInViewport() ||
        !bSubmissionPending ||
        TargetBoard.Get() != Board)
    {
        return;
    }

    bSubmissionPending = false;
    OnPatternResult(bSuccess);

    if (!bSuccess)
    {
        SubmissionFeedback = NSLOCTEXT("MagicPattern", "Failed", "Wrong pattern. Try again.");
        EnteredNodes.Reset();
        InvalidateLayoutAndVolatility();
        return;
    }

    //성공 문구가 보이는 동안 입력을 막고 잠시 후 게임 조작
    SubmissionFeedback = NSLOCTEXT("MagicPattern", "Success", "Pattern solved!");
    bSubmissionPending = true;
    InvalidateLayoutAndVolatility();
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().SetTimer(
            SuccessCloseTimer, this, &UMagicPatternWidget::CloseBoard, 1.0f, false);
    }
    else
    {
        CloseBoard();
    }
}