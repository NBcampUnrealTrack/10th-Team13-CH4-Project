// Fill out your copyright notice in the Description page of Project Settings.


#include "MSAFriendsGameInstance.h"
#include "OnlineSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "OnlineSessionSettings.h"

namespace
{
    const FName LobbyMap(TEXT("/Game/TestLevelFinal/L_Lobby"));
}

void UMSAFriendsGameInstance::Init()
{
    bAutoJoinSessionOnAcceptedUserInviteReceived = false;
    bAutoTravelOnAcceptedUserInviteReceived = false;

    Super::Init();

    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    if (!OnlineSubsystem)
    {
        return;
    }

    IOnlineSessionPtr SessionInterface =
        OnlineSubsystem->GetSessionInterface();

    if (!SessionInterface.IsValid())
    {
        return;
    }

    InviteAcceptedDelegateHandle =
        SessionInterface->AddOnSessionUserInviteAcceptedDelegate_Handle(
            FOnSessionUserInviteAcceptedDelegate::CreateUObject(
                this,
                &UMSAFriendsGameInstance::HandleSessionInviteAccepted
            )
        );
}

void UMSAFriendsGameInstance::HostSession()
{

    if (bIsLeavingSession)
    {
        return;
    } 

    if (CreateSessionCompleteDelegateHandle.IsValid())
    {
        return;
    }

    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    if (!OnlineSubsystem)
    {
        return;
    }

    IOnlineSessionPtr SessionInterface =
        OnlineSubsystem->GetSessionInterface();

    if (!SessionInterface.IsValid())
    {
        return;
    }

    if (SessionInterface->GetNamedSession(NAME_GameSession))
    {
        return;
    }

    FOnlineSessionSettings SessionSettings;

    SessionSettings.bIsLANMatch = false;
    SessionSettings.NumPublicConnections = 2;
    SessionSettings.NumPrivateConnections = 0;

    SessionSettings.bIsDedicated = false;
    SessionSettings.bShouldAdvertise = true;
    SessionSettings.bAllowInvites = true;
    SessionSettings.bAllowJoinInProgress = true;

    SessionSettings.bUsesPresence = true;
    SessionSettings.bAllowJoinViaPresence = true;
    SessionSettings.bAllowJoinViaPresenceFriendsOnly = true;
    SessionSettings.bUseLobbiesIfAvailable = true;

    CreateSessionCompleteDelegateHandle =
        SessionInterface->AddOnCreateSessionCompleteDelegate_Handle(
            FOnCreateSessionCompleteDelegate::CreateUObject(
                this,
                &UMSAFriendsGameInstance::HandleCreateSessionComplete
            )
        );

    const bool bRequestStarted = SessionInterface->CreateSession(
        0,
        NAME_GameSession,
        SessionSettings
    );

    if (!bRequestStarted)
    {
        SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(
            CreateSessionCompleteDelegateHandle
        );

        CreateSessionCompleteDelegateHandle.Reset();

        return;
    }
}

void UMSAFriendsGameInstance::HandleCreateSessionComplete(
    FName SessionName,
    bool bWasSuccessful
)
{
    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    if (OnlineSubsystem)
    {
        IOnlineSessionPtr SessionInterface =
            OnlineSubsystem->GetSessionInterface();

        if (SessionInterface.IsValid())
        {
            SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(
                CreateSessionCompleteDelegateHandle
            );
        }
    }

    CreateSessionCompleteDelegateHandle.Reset();

    if (!bWasSuccessful)
    {
        return;
    }

    UGameplayStatics::OpenLevel(
        this,
        LobbyMap,
        true,
        TEXT("listen")
    );
}

void UMSAFriendsGameInstance::HandleSessionInviteAccepted(
    bool bWasSuccessful,
    int32 LocalUserNum,
    TSharedPtr<const FUniqueNetId> UserId,
    const FOnlineSessionSearchResult& InviteResult
)
{
    if (!bWasSuccessful || !InviteResult.IsValid())
    {
        return;
    }

    JoinInvitedSession(LocalUserNum, InviteResult);
}

void UMSAFriendsGameInstance::JoinInvitedSession(
    int32 LocalUserNum,
    const FOnlineSessionSearchResult& InviteResult
)
{

    if (bIsLeavingSession)
    {
        return;
    }

    if (CreateSessionCompleteDelegateHandle.IsValid() ||
        JoinSessionCompleteDelegateHandle.IsValid())
    {
        return;
    }

    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    if (!OnlineSubsystem)
    {
        return;
    }

    IOnlineSessionPtr SessionInterface =
        OnlineSubsystem->GetSessionInterface();

    if (!SessionInterface.IsValid())
    {
        return;
    }

    if (SessionInterface->GetNamedSession(NAME_GameSession))
    {
        return;
    }

    JoiningLocalUserNum = LocalUserNum;

    JoinSessionCompleteDelegateHandle =
        SessionInterface->AddOnJoinSessionCompleteDelegate_Handle(
            FOnJoinSessionCompleteDelegate::CreateUObject(
                this,
                &UMSAFriendsGameInstance::HandleJoinSessionComplete
            )
        );

    const bool bRequestStarted = SessionInterface->JoinSession(
        LocalUserNum,
        NAME_GameSession,
        InviteResult
    );

    if (!bRequestStarted)
    {
        SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(
            JoinSessionCompleteDelegateHandle
        );

        JoinSessionCompleteDelegateHandle.Reset();
        JoiningLocalUserNum = INDEX_NONE;
    }
}

void UMSAFriendsGameInstance::HandleJoinSessionComplete(
    FName SessionName,
    EOnJoinSessionCompleteResult::Type Result
)
{
    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    IOnlineSessionPtr SessionInterface =
        OnlineSubsystem
        ? OnlineSubsystem->GetSessionInterface()
        : nullptr;

    if (SessionInterface.IsValid())
    {
        SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(
            JoinSessionCompleteDelegateHandle
        );
    }

    JoinSessionCompleteDelegateHandle.Reset();

    const int32 LocalUserNum = JoiningLocalUserNum;
    JoiningLocalUserNum = INDEX_NONE;

    if (Result != EOnJoinSessionCompleteResult::Success)
    {
        return;
    }

    if (!SessionInterface.IsValid())
    {
        return;
    }

    FString ConnectString;

    if (!SessionInterface->GetResolvedConnectString(
        SessionName,
        ConnectString
    ) || ConnectString.IsEmpty())
    {
        return;
    }

    APlayerController* PlayerController =
        UGameplayStatics::GetPlayerController(this, LocalUserNum);

    if (!PlayerController)
    {
        return;
    }

    PlayerController->ClientTravel(
        ConnectString,
        TRAVEL_Absolute
    );
}
void UMSAFriendsGameInstance::LeaveSession()
{
    if (bIsLeavingSession)
    {
        return;
    }

    // 방 생성이나 참가 처리가 끝난 뒤에 나갈 수 있도록 제한
    if (CreateSessionCompleteDelegateHandle.IsValid() ||
        JoinSessionCompleteDelegateHandle.IsValid())
    {
        return;
    }

    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    IOnlineSessionPtr SessionInterface =
        OnlineSubsystem
        ? OnlineSubsystem->GetSessionInterface()
        : nullptr;

    if (!SessionInterface.IsValid())
    {
        return;
    }

    // 정리할 세션이 없으면 바로 테스트 맵으로 복귀
    if (!SessionInterface->GetNamedSession(NAME_GameSession))
    {
        ReturnToTestMap();
        return;
    }

    bIsLeavingSession = true;

    DestroySessionCompleteDelegateHandle =
        SessionInterface->AddOnDestroySessionCompleteDelegate_Handle(
            FOnDestroySessionCompleteDelegate::CreateUObject(
                this,
                &UMSAFriendsGameInstance::HandleDestroySessionComplete
            )
        );

    const bool bRequestStarted =
        SessionInterface->DestroySession(NAME_GameSession);

    if (!bRequestStarted)
    {
        SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(
            DestroySessionCompleteDelegateHandle
        );

        DestroySessionCompleteDelegateHandle.Reset();
        bIsLeavingSession = false;
    }
}

void UMSAFriendsGameInstance::HandleDestroySessionComplete(
    FName SessionName,
    bool bWasSuccessful
)
{
    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    if (OnlineSubsystem)
    {
        IOnlineSessionPtr SessionInterface =
            OnlineSubsystem->GetSessionInterface();

        if (SessionInterface.IsValid())
        {
            SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(
                DestroySessionCompleteDelegateHandle
            );
        }
    }

    DestroySessionCompleteDelegateHandle.Reset();
    bIsLeavingSession = false;

    if (!bWasSuccessful)
    {
        // 실패했을 때는 로그를 확인하고 다시 시도
        return;
    }

    ReturnToTestMap();
}

void UMSAFriendsGameInstance::ReturnToTestMap()
{
    JoiningLocalUserNum = INDEX_NONE;

    UGameplayStatics::OpenLevel(
        this,
        LobbyMap,
        true,
        TEXT("")
    );
}

void UMSAFriendsGameInstance::Shutdown()
{
    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    if (OnlineSubsystem)
    {
        IOnlineSessionPtr SessionInterface =
            OnlineSubsystem->GetSessionInterface();

        if (SessionInterface.IsValid())
        {
            SessionInterface->ClearOnSessionUserInviteAcceptedDelegate_Handle(
                InviteAcceptedDelegateHandle
            );

            SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(
                CreateSessionCompleteDelegateHandle
            );

            SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(
                JoinSessionCompleteDelegateHandle
            );

            SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(
                DestroySessionCompleteDelegateHandle
            );
        }
    }

    InviteAcceptedDelegateHandle.Reset();
    CreateSessionCompleteDelegateHandle.Reset();
    JoinSessionCompleteDelegateHandle.Reset();
    DestroySessionCompleteDelegateHandle.Reset();
    bIsLeavingSession = false;

    JoiningLocalUserNum = INDEX_NONE;

    Super::Shutdown();
}