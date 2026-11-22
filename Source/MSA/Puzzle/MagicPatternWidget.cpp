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
#include "../UI/ItemNotificationWidgetBase.h"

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
  // WBP Designer¿¡ ·çÆ®°¡ ÀÖÀ¸¸é ±× ·¹ÀÌ¾Æ¿ôÀ» »ç¿ë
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

  TargetBoard = Board;
  bSubmissionPending = false;
  EnteredNodes.Reset();

  //À§Á¬À» È­¸é¿¡ ºÙÀÎ µÚ Å°º¸µå Æ÷Ä¿½º¸¦ ³Ñ±â±â
  SetIsFocusable(true);
  if (!AddToPlayerScreen(50))
  {
    TargetBoard.Reset();
    return false;
  }
  
  FInputModeUIOnly InputMode;
  InputMode.SetWidgetToFocus(TakeWidget());
  InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);

  //À§Á¬À» ¼ÒÀ¯ÇÏ´Â ÄÁÆ®·Ñ·¯¿¡ ÀÔ·Â ¸ðµå¿Í Ä¿¼­¸¦ ÇÔ²² ¼³Á¤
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
  bSubmissionPending = false;
  bIsDrawing = false;
  EnteredNodes.Reset();
  TargetBoard.Reset();

  if (APlayerController* PC = GetOwningPlayer())
  {
    //´ÝÀº µÚ ¸¶¿ì½º ½ÃÁ¤°ú Ä³¸¯ÅÍ ÀÌµ¿ ´Ù½Ã »ç¿ë °¡´É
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

  //ÀÛÀº È­¸é¿¡¼­µµ Á¡ÆÇÀÌ È­¸é ¾È¿¡ µé¾î¿Àµµ·Ï °£°ÝÀ» Á¶Àý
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

  //È­¸éÀÌ ÀÛ¾ÆÁ®µµ ÀÌ¿ôÇÑ Á¡ÀÇ ÀÔ·Â ¹üÀ§°¡ °ãÄ¡Áö ¾Ê°Ô ÇÔ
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

    //ÀÌµ¿ ±¸°£¿¡¼­ Á¡ÀÇ Áß½É°ú °¡Àå °¡±î¿î À§Ä¡Ã£±â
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

  //ÇÑ¹øÀÇ ¸¶¿ì½º ÀÌº¥Æ®¿¡¼­ ¿©·¯ Á¡À» Áö³ª¸é ÀÌµ¿ ¹æÇâ´ë·Î ±â·Ï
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

  //±×¸± ¶§ ¾²´Â ÁÂÇ¥¿Í ºñ±³ÇÏ±â À§ÇØ È­¸é ÁÂÇ¥¸¦ À§Á¬ ÁÂÇ¥·Î º¯°æ
  CursorLocal = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
  AddDotsAlongSegment(Geometry, CursorLocal, CursorLocal);

  //ºó °ø°£¿¡¼­ ´©¸¥ °æ¿ì¿¡´Â ½ÃÀÛÁ¡À» ±â·ÏÇÏÁö ¾Ê±â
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

    // È£½ºÆ®¿¡¼­´Â °á°ú°¡ Áï½Ã ¿Ã ¼öµµ ÀÖ¾î ¿äÃ» Àü¿¡ ¼³Á¤
    bSubmissionPending = true;
    Character->SubmitMagicPattern(Board, EnteredNodes);

    return FReply::Handled().ReleaseMouseCapture();
}

void UMagicPatternWidget::NativeOnMouseCaptureLost(
  const FCaptureLostEvent& Event)
{
  Super::NativeOnMouseCaptureLost(Event);

  //Ã¢À» ÀüÈ¯ÇÏ´Â µî µå·¡±×°¡ ²÷±â¸é ÁøÇà ÁßÀÎ ÀÔ·ÂÀ» Ãë¼Ò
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
  //¹è°æ À§¿¡ ¼±À» ±×¸®°í, ¼± À§¿¡ Á¡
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
    //±â·ÏµÈ Á¡ÀÇ ¼ø¼­¸¦ ±×´ë·Î ÀÌÀ¸±â
    TArray<FVector2f> Path;
    for (const int32 Node : EnteredNodes)
    {
      Path.Add(FVector2f(GetDotCenter(Geometry, Node)));
    }
    DrawLine(LineLayer, MoveTemp(Path), TrailColor, 3.0f);
  }

  if (bIsDrawing && !EnteredNodes.IsEmpty())
  {
    //¸¶Áö¸·À¸·Î ¿¬°áÇÑ Á¡ºÎÅÍ Ä¿¼­±îÁö ¿¶Àº ¼±À» Ç¥½Ã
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

    //ÅØ½ºÃ³ ¾øÀÌµµ ¿øÇü Á¡ÀÌ º¸ÀÌµµ·Ï ÇÔ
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
    UItemNotificationWidgetBase::NotifyPlayer(GetOwningPlayer(), bSuccess
        ? NSLOCTEXT("MagicPattern", "SuccessNotification", "ë³„ìžë¦¬ê°€ ì™„ì„±ëë‹¤!")
        : NSLOCTEXT("MagicPattern", "FailureNotification", "ë³„ìžë¦¬ ëª¨ì–‘ì´ í‹€ë ¸ë‹¤. ë‹¤ì‹œ ì‹œë„í•˜ìž."));

    if (!bSuccess)
    {
        EnteredNodes.Reset();
        InvalidateLayoutAndVolatility();
        return;
    }

    //¼º°ø ¹®±¸°¡ º¸ÀÌ´Â µ¿¾È ÀÔ·ÂÀ» ¸·°í Àá½Ã ÈÄ °ÔÀÓ Á¶ÀÛ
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