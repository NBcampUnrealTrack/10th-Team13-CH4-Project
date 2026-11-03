#include "MSAGameMode.h"
#include "MSAPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"

AMSAGameMode::AMSAGameMode()
{
	PlayerStateClass = AMSAPlayerState::StaticClass();
}

void AMSAGameMode::HandleStartingNewPlayer_Implementation(
    APlayerController* NewPlayer
)
{
    if (!NewPlayer || !GameState)
    {
        return;
    }

    AMSAPlayerState* MSAState =
        NewPlayer->GetPlayerState<AMSAPlayerState>();

    if (!MSAState)
    {
        UE_LOG(LogTemp, Error, TEXT("MSAPlayerState is missing."));
        return;
    }

    if (MSAState->GetPlayerWorld() == EPlayerWorld::Unassigned)
    {
        bool bRealityTaken = false;
        bool bMirrorTaken = false;

        for (APlayerState* OtherState : GameState->PlayerArray)
        {
            const AMSAPlayerState* OtherMSAState =
                Cast<AMSAPlayerState>(OtherState);

            if (!OtherMSAState || OtherMSAState == MSAState)
            {
                continue;
            }

            if (OtherMSAState->GetPlayerWorld() == EPlayerWorld::Reality)
            {
                bRealityTaken = true;
            }
            else if (OtherMSAState->GetPlayerWorld() == EPlayerWorld::Mirror)
            {
                bMirrorTaken = true;
            }
        }

        if (!bRealityTaken)
        {
            MSAState->SetPlayerWorld(EPlayerWorld::Reality);
        }
        else if (!bMirrorTaken)
        {
            MSAState->SetPlayerWorld(EPlayerWorld::Mirror);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Both world roles are occupied."));
            return;
        }
    }

    UE_LOG(
        LogTemp,
        Log,
        TEXT("Assigned world: %s"),
        MSAState->GetPlayerWorld() == EPlayerWorld::Reality
        ? TEXT("Reality")
        : TEXT("Mirror")
    );

    Super::HandleStartingNewPlayer_Implementation(NewPlayer);
}

AActor* AMSAGameMode::ChoosePlayerStart_Implementation(
    AController* Player
)
{
    if (!Player)
    {
        return nullptr;
    }

    const AMSAPlayerState* MSAState =
        Player->GetPlayerState<AMSAPlayerState>();

    if (!MSAState)
    {
        UE_LOG(LogTemp, Error, TEXT("Cannot choose start: MSAPlayerState is missing."));
        return nullptr;
    }

    FName RequiredTag;

    switch (MSAState->GetPlayerWorld())
    {
    case EPlayerWorld::Reality:
        RequiredTag = FName(TEXT("Reality"));
        break;

    case EPlayerWorld::Mirror:
        RequiredTag = FName(TEXT("Mirror"));
        break;

    default:
        return Super::ChoosePlayerStart_Implementation(Player);
    }

    for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
    {
        APlayerStart* Start = *It;

        if (Start->PlayerStartTag == RequiredTag)
        {
            UE_LOG(
                LogTemp,
                Log,
                TEXT("Selected start: %s / Tag: %s"),
                *Start->GetName(),
                *RequiredTag.ToString()
            );

            return Start;
        }
    }

    UE_LOG(
        LogTemp,
        Error,
        TEXT("PlayerStart not found for tag: %s"),
        *RequiredTag.ToString()
    );

    return nullptr;
}

AActor* AMSAGameMode::FindPlayerStart_Implementation(
    AController* Player,
    const FString& IncomingName
)
{
    const AMSAPlayerState* MSAState =
        Player ? Player->GetPlayerState<AMSAPlayerState>() : nullptr;

    if (MSAState &&
        MSAState->GetPlayerWorld() != EPlayerWorld::Unassigned)
    {
        return ChoosePlayerStart_Implementation(Player);
    }

    return Super::FindPlayerStart_Implementation(Player, IncomingName);
}