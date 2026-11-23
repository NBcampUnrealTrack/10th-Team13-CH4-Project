// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "MSATypes.h"
#include "MSAPlayerController.generated.h"


class AFinalPuzzleController;
class UDiaryStoryWidget;
class ULevelSequence;
class UPostClearDuelWidget;

UCLASS()
class MSA_API AMSAPlayerController : public APlayerController
{
	GENERATED_BODY()
	

public:
	UFUNCTION(BluePrintCallable, Category = "Lobby")
	void RequestSwapRoles();
	UFUNCTION(BlueprintCallable, Category = "Lobby")
	void ConfirmWorldRole(EPlayerWorld DesiredWorld);
	UFUNCTION(BlueprintCallable, Category = "Intro")
	void RequestIntroSkip();

	// 테스트용 아이템 지급
	UFUNCTION(Exec)
	void GiveTestLenses();
	void ShowClearNotification(TSubclassOf<class UUserWidget> WidgetClass);
	void HideClearNotification();
	void NotifyPostClearEnding(AFinalPuzzleController& Puzzle);
	UFUNCTION(Client, Reliable)
	void ClientShowPostClearDuel();
	bool HasDiaryOverlay() const { return DiaryOverlay != nullptr; }
	void StartDiaryEnding(AFinalPuzzleController& Puzzle, const TSoftObjectPtr<ULevelSequence>& Sequence);
	UFUNCTION(Client, Reliable)
	void ClientReadDiaryPage(uint8 PageIndex, uint8 ReadCount);
	UFUNCTION(Client, Reliable)
	void ClientOfferDiaryChoice(AFinalPuzzleController* Puzzle);
	UFUNCTION(Client, Reliable)
	void ClientShowDrawerNotification(const FText& Message, EPlayerWorld DrawerWorld);
	virtual void PreClientTravel(
		const FString& PendingURL,
		ETravelType TravelType,
		bool bIsSeamlessTravel
	) override;

protected:
	virtual void SetupInputComponent() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void UpdateCameraManager(float DeltaSeconds) override;
	virtual void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents) override;
	UFUNCTION(BlueprintImplementableEvent, Category = "Lobby")
	void OnBeforeMapTravel();

private:
	UPROPERTY()
	TObjectPtr<UDiaryStoryWidget> DiaryOverlay;
	bool bDiaryEndingStarted = false;
	void ShowDiaryOverlay(UDiaryStoryWidget& Widget);
	void CloseDiaryOverlay();
	UFUNCTION(Server, Reliable)
	void ServerResolveDiaryChoice(AFinalPuzzleController* Puzzle, bool bRescue);
	UFUNCTION(Client, Reliable)
	void ClientConfirmDiaryRescue();

	TWeakObjectPtr<UUserWidget> ClearNotification;

	UPROPERTY(Transient)
	TObjectPtr<UPostClearDuelWidget> PostClearDuelOverlay;
	void ClosePostClearDuelOverlay();
	UFUNCTION(Server, Reliable)
	void ServerAcknowledgePostClearEnding(AFinalPuzzleController* Puzzle);

	// 테스트용 아이템 지급
	UFUNCTION(Server, Reliable)
	void ServerGiveTestLenses();

	UFUNCTION(Server, Reliable)
	void ServerRequestSwapRoles();
	UFUNCTION(Server, Reliable)
	void ServerConfirmWorldRole(EPlayerWorld DesiredWorld);
	UFUNCTION(Server, Reliable)
	void ServerRequestIntroSkip();
	void ConfirmRealityForTest();
	void ConfirmMirrorForTest();
};
