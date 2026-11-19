#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MagicPatternWidget.generated.h"

class AMagicPatternBoard;
class AConstellationGlobe;

UCLASS()
class MSA_API UMagicPatternWidget : public UUserWidget
{
	GENERATED_BODY()
	

public:
	bool OpenBoard(AMagicPatternBoard* Board);
	bool OpenClue(AConstellationGlobe* Globe);

	void CloseBoard();

    void HandleSubmissionResult(
        AMagicPatternBoard* Board,
        bool bSuccess
    );

protected:
  virtual TSharedRef<SWidget> RebuildWidget() override;

  virtual FReply NativeOnPreviewKeyDown(
    const FGeometry& Geometry, const FKeyEvent& Event) override;

  virtual FReply NativeOnMouseButtonDown(
    const FGeometry& Geometry, const FPointerEvent& Event) override;

  virtual FReply NativeOnMouseMove(
    const FGeometry& Geometry, const FPointerEvent& Event) override;

  virtual FReply NativeOnMouseButtonUp(
    const FGeometry& Geometry, const FPointerEvent& Event) override;

  virtual void NativeOnMouseCaptureLost(
    const FCaptureLostEvent& Event) override;

  virtual int32 NativePaint(
    const FPaintArgs& Args,
    const FGeometry& Geometry,
    const FSlateRect& CullingRect,
    FSlateWindowElementList& DrawElements,
    int32 LayerId,
    const FWidgetStyle& Style,
    bool bParentEnabled) const override;
  UFUNCTION(BlueprintImplementableEvent, Category = "MagicPattern|Audio")
  void OnNodeConnected();
  UFUNCTION(BlueprintImplementableEvent, Category = "MagicPattern|Audio")
  void OnPatternResult(bool bSuccess);

private:
  TWeakObjectPtr<AMagicPatternBoard> TargetBoard;
  TWeakObjectPtr<AConstellationGlobe> ClueGlobe;

  int32 GetGridSize() const;

  //왼쪽 위부터 0 ~ 15
  TArray<int32> EnteredNodes;

  FVector2D CursorLocal = FVector2D::ZeroVector;

  bool bIsDrawing = false;

  FVector2D GetDotCenter(const FGeometry& Geometry, int32 Node) const;

  //마우스 이동구간이 통과한 점을 지나간 순서대로 기록
  void AddDotsAlongSegment(
    const FGeometry& Geometry,
    const FVector2D& From,
    const FVector2D& To);

  bool bSubmissionPending = false;

  //결과 문구를 표시하고 성공하면 잠시 뒤 판을 닫기
  FText SubmissionFeedback;
  FTimerHandle SuccessCloseTimer;
};
