#pragma once

#include "ReversedMessagePuzzle.h"
#include "ReversedMirrorMessagePuzzle.generated.h"

class UTexture2D;

UCLASS()
class MSA_API AReversedMirrorMessagePuzzle : public AReversedMessagePuzzle
{
	GENERATED_BODY()

public:
	AReversedMirrorMessagePuzzle();

	//현실세계 독서대에서 상호작용했을때 양피지 이미지
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversed Mirror Puzzle")
	TObjectPtr<UTexture2D> ClueTexture;
};
