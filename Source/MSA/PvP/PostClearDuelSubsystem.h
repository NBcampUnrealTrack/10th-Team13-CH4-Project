#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TimerManager.h"
#include "PostClearDuelSubsystem.generated.h"

class AFinalPuzzleController;
class AMSAPlayerController;

/** Coordinates a bonus duel after both players see the successful ending. */
UCLASS()
class MSA_API UPostClearDuelSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void AcknowledgeEnding(AMSAPlayerController& Controller, AFinalPuzzleController& Puzzle);
	virtual void Deinitialize() override;

private:
	bool FindReadyPlayers(AMSAPlayerController*& Reality, AMSAPlayerController*& Mirror) const;
	void BeginCountdown();
	void BeginDuel();
	void ResetPreparation();

	TWeakObjectPtr<AFinalPuzzleController> ClearedPuzzle;
	TSet<TWeakObjectPtr<AMSAPlayerController>> ReadyPlayers;
	FTimerHandle PreparationTimer;
	bool bPreparing = false;
	bool bDuelStarted = false;
};
