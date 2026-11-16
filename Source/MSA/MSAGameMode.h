#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MSATypes.h"
#include "MSAGameMode.generated.h"


UCLASS()
class MSA_API AMSAGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMSAGameMode();
	void CompleteFinalPuzzle(class AFinalPuzzleController* Puzzle);
	UFUNCTION(BlueprintPure, Category="Game|Ending")
	bool IsFinalPuzzleComplete() const { return bFinalPuzzleComplete; }
	UFUNCTION(BlueprintImplementableEvent, Category="Game|Ending")
	void OnFinalPuzzleComplete();
private:
	bool bFinalPuzzleComplete = false;
	bool bTravelToMainStarted = false;
public:
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;

	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual AActor* FindPlayerStart_Implementation(AController* Player,const FString& IncomingName) override;
	void TrySwapRoles(APlayerController* RequestingPlyer);
	void TryConfirmWorldRole(
		APlayerController* RequestingPlayer,
		EPlayerWorld DesiredWorld
	);
	virtual bool PlayerCanRestart_Implementation(
		APlayerController* Player
	) override;
};