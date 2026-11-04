// Fill out your copyright notice in the Description page of Project Settings.


#include "MSAFriendsGameInstance.h"
#include "OnlineSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "OnlineSessionSettings.h"

void UMSAFriendsGameInstance::Init()
{
    bAutoJoinSessionOnAcceptedUserInviteReceived = false;
    bAutoTravelOnAcceptedUserInviteReceived = false;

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

    IOnlineSessionPtr SessionInterface =
        OnlineSubsystem->GetSessionInterface();

    if (!SessionInterface.IsValid())
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot bind invites: session interface is unavailable.")
        );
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
    if (CreateSessionCompleteDelegateHandle.IsValid())
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("A session creation request is already in progress.")
        );
        return;
    }

    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    if (!OnlineSubsystem)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot host: online subsystem is unavailable.")
        );
        return;
    }

    IOnlineSessionPtr SessionInterface =
        OnlineSubsystem->GetSessionInterface();

    if (!SessionInterface.IsValid())
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot host: session interface is unavailable.")
        );
        return;
    }

    if (SessionInterface->GetNamedSession(NAME_GameSession))
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot host: a game session already exists.")
        );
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

        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Failed to start the session creation request.")
        );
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

    UE_LOG(
        LogTemp,
        Display,
        TEXT("Session creation completed: %s / Success: %s"),
        *SessionName.ToString(),
        bWasSuccessful ? TEXT("true") : TEXT("false")
    );

    if (!bWasSuccessful)
    {
        return;
    }

    UGameplayStatics::OpenLevel(
        this,
        FName(TEXT("/Game/TestMap/Maps/L_ArukielTestMap")),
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
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Session invite acceptance failed or result is invalid.")
        );
        return;
    }

    UE_LOG(
        LogTemp,
        Display,
        TEXT("Session invite accepted: LocalUserNum=%d"),
        LocalUserNum
    );
    JoinInvitedSession(LocalUserNum, InviteResult);
}

void UMSAFriendsGameInstance::JoinInvitedSession(
    int32 LocalUserNum,
    const FOnlineSessionSearchResult& InviteResult
)
{
    if (CreateSessionCompleteDelegateHandle.IsValid() ||
        JoinSessionCompleteDelegateHandle.IsValid())
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot join: a session request is already in progress.")
        );
        return;
    }

    IOnlineSubsystem* OnlineSubsystem = IOnlineSubsystem::Get();

    if (!OnlineSubsystem)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot join: online subsystem is unavailable.")
        );
        return;
    }

    IOnlineSessionPtr SessionInterface =
        OnlineSubsystem->GetSessionInterface();

    if (!SessionInterface.IsValid())
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot join: session interface is unavailable.")
        );
        return;
    }

    if (SessionInterface->GetNamedSession(NAME_GameSession))
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot join: a game session already exists.")
        );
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

        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Failed to start the session join request.")
        );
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
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Session join failed: %s / Result=%d"),
            *SessionName.ToString(),
            static_cast<int32>(Result)
        );
        return;
    }

    if (!SessionInterface.IsValid())
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot travel: session interface is unavailable.")
        );
        return;
    }

    FString ConnectString;

    if (!SessionInterface->GetResolvedConnectString(
        SessionName,
        ConnectString
    ) || ConnectString.IsEmpty())
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot travel: failed to resolve the host address.")
        );
        return;
    }

    APlayerController* PlayerController =
        UGameplayStatics::GetPlayerController(this, LocalUserNum);

    if (!PlayerController)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot travel: local player controller is unavailable.")
        );
        return;
    }

    UE_LOG(
        LogTemp,
        Display,
        TEXT("Session join succeeded. Travelling to host.")
    );

    PlayerController->ClientTravel(
        ConnectString,
        TRAVEL_Absolute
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
        }
    }

    InviteAcceptedDelegateHandle.Reset();
    CreateSessionCompleteDelegateHandle.Reset();
    JoinSessionCompleteDelegateHandle.Reset();

    JoiningLocalUserNum = INDEX_NONE;

    Super::Shutdown();
}