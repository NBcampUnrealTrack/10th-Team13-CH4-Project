// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "MSATypes.h"
#include "MSAPlayerController.generated.h"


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
	UFUNCTION(Client, Reliable)
	void ClientShowDrawerNotification(const FText& Message, EPlayerWorld DrawerWorld);
	virtual void PreClientTravel(
		const FString& PendingURL,
		ETravelType TravelType,
		bool bIsSeamlessTravel
	) override;

protected:
	virtual void SetupInputComponent() override;
	virtual void UpdateCameraManager(float DeltaSeconds) override;
	virtual void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents) override;
	UFUNCTION(BlueprintImplementableEvent, Category = "Lobby")
	void OnBeforeMapTravel();

private:
	TWeakObjectPtr<UUserWidget> ClearNotification;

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
