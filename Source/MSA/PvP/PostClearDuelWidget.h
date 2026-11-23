#pragma once

#include "Blueprint/UserWidget.h"
#include "PostClearDuelWidget.generated.h"

class UProgressBar;
class UTextBlock;
enum class EPostClearDuelPhase : uint8;

UCLASS()
class UPostClearDuelWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY(Transient) TObjectPtr<UProgressBar> OwnHealthBar;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> RivalHealthBar;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> OwnHealthLabel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> RivalHealthLabel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> Status;
	int32 LastOwnHealth = INDEX_NONE;
	int32 LastRivalHealth = INDEX_NONE;
	int32 LastCountdown = INDEX_NONE;
	TOptional<EPostClearDuelPhase> LastPhase;
};
