#pragma once

#include "Blueprint/UserWidget.h"
#include "Engine/TimerHandle.h"
#include "ArrowBookshelfPuzzle.h"
#include "BookshelfInputWidget.generated.h"

class UTextBlock;
class UTexture2D;

UCLASS()
class UBookshelfInputWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	explicit UBookshelfInputWidget(const FObjectInitializer& ObjectInitializer);
	bool Open(AArrowBookshelfPuzzle* Puzzle);
	bool ShowResult(AArrowBookshelfPuzzle* Puzzle, bool bCorrect);
	void Close();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	void Enter(EBookshelfArrow Arrow);
	void UpdateSequence();
	UFUNCTION() void EnterUp();
	UFUNCTION() void EnterRight();
	UFUNCTION() void EnterDown();
	UFUNCTION() void EnterLeft();
	void ResetSubmission();

	UPROPERTY() TObjectPtr<UTexture2D> Background;
	UPROPERTY() TObjectPtr<UTextBlock> SequenceText;
	UPROPERTY() TObjectPtr<UTextBlock> ResultText;
	TWeakObjectPtr<AArrowBookshelfPuzzle> Target;
	TArray<EBookshelfArrow> Sequence;
	FTimerHandle SubmissionTimeout;
	bool bAwaitingResult = false;
};
