// Fill out your copyright notice in the Description page of Project Settings.


#include "MSAFriendsGameInstance.h"
#include "MSAFriendsGameInstance.h"
#include "OnlineSubsystem.h"

void UMSAFriendsGameInstance::Init()
{
    Super::Init();

    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    if (!OnlineSubsystem)
    {
        UE_LOG(LogTemp, Warning, TEXT("Online subsystem is unavailable."));
        return;
    }

    UE_LOG(
        LogTemp,
        Display,
        TEXT("Active online subsystem: %s"),
        *OnlineSubsystem->GetSubsystemName().ToString()
    );
}