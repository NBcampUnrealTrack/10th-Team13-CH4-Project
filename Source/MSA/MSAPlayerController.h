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
	virtual void PreClientTravel(
		const FString& PendingURL,
		ETravelType TravelType,
		bool bIsSeamlessTravel
	) override;

protected:
	virtual void SetupInputComponent() override;
	UFUNCTION(BlueprintImplementableEvent, Category = "Lobby")
	void OnBeforeMapTravel();

private:
	UFUNCTION(Server, Reliable)
	void ServerRequestSwapRoles();
	UFUNCTION(Server, Reliable)
	void ServerConfirmWorldRole(EPlayerWorld DesiredWorld);
	void ConfirmRealityForTest();
	void ConfirmMirrorForTest();
};
