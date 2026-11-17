#pragma once

#include "Blueprint/UserWidget.h"
#include "ReversedMessagePuzzle.h"
#include "ReversedMirrorMessagePuzzle.generated.h"

class APlayerController;
class AStaticMeshActor;
class UTexture2D;

UCLASS()
class UReversedMirrorClueView : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetContent(UUserWidget* Widget) { Content = Widget; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	UPROPERTY()
	TObjectPtr<UUserWidget> Content;
};

UCLASS()
class MSA_API AReversedMirrorMessagePuzzle : public AReversedMessagePuzzle
{
	GENERATED_BODY()

public:
	AReversedMirrorMessagePuzzle();

	static AReversedMessagePuzzle* FindInteractionTarget(UWorld* World, const FHitResult& Hit);
	bool MatchesInteraction(const FHitResult& Hit, bool bShowClue) const;
	bool OpenClue(APlayerController* PlayerController) const;

	//현실세계 독서대에서 상호작용했을때 양피지 이미지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversed Mirror Puzzle")
	TObjectPtr<UTexture2D> ClueTexture;

protected:
	virtual void BeginPlay() override;
	virtual void ApplySolvedState() override;

private:
	TWeakObjectPtr<AStaticMeshActor> Lectern;
	TWeakObjectPtr<AStaticMeshActor> Book;
	TWeakObjectPtr<AStaticMeshActor> Cabinet;
	TWeakObjectPtr<AStaticMeshActor> Drawer;
	FVector DrawerOpenLocation = FVector::ZeroVector;
};
