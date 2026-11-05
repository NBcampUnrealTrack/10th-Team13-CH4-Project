#include "MSAGameMode.h"
#include "MSAPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerStart.h"
#include "MSAPlayerController.h"
#include "EngineUtils.h"

AMSAGameMode::AMSAGameMode()
{
    PlayerStateClass = AMSAPlayerState::StaticClass();

    PlayerControllerClass = AMSAPlayerController::StaticClass();

    // 역할과 준비 상태가 정해진 뒤 직접 스폰할 예정
    bStartPlayersAsSpectators = true;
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

    UE_LOG(
        LogTemp,
        Log,
        TEXT("Player is waiting in the lobby.")
    );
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

void AMSAGameMode::TrySwapRoles(
    APlayerController* RequestingPlayer
)
{
    if (!RequestingPlayer || !GameState)
    {
        return;
    }

    TArray<AMSAPlayerState*> Players;

    for (APlayerState* State : GameState->PlayerArray)
    {
        AMSAPlayerState* MSAState =
            Cast<AMSAPlayerState>(State);

        if (MSAState)
        {
            Players.Add(MSAState);
        }
    }

    // 두 사람이 있어야 서로 교대 가능
    if (Players.Num() != 2)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot swap roles: two players are required.")
        );
        return;
    }

    // 실제 참가 중인 플레이어의 요청인지 확인
    AMSAPlayerState* RequestingState =
        RequestingPlayer->GetPlayerState<AMSAPlayerState>();

    if (!Players.Contains(RequestingState))
    {
        return;
    }

    // 현재 단계에서는 캐릭터 스폰 전의 교대만 허용
    for (AMSAPlayerState* State : Players)
    {
        APlayerController* PC =
            Cast<APlayerController>(State->GetOwner());

        if (!PC || PC->GetPawn())
        {
            UE_LOG(
                LogTemp,
                Warning,
                TEXT("Cannot swap roles: players must be in the lobby.")
            );
            return;
        }
    }

    const EPlayerWorld FirstWorld =
        Players[0]->GetPlayerWorld();

    const EPlayerWorld SecondWorld =
        Players[1]->GetPlayerWorld();

    // 현실 한 명, 거울 한 명으로 배정됐는지 확인
    const bool bValidPair =
        (FirstWorld == EPlayerWorld::Reality &&
            SecondWorld == EPlayerWorld::Mirror) ||
        (FirstWorld == EPlayerWorld::Mirror &&
            SecondWorld == EPlayerWorld::Reality);

    if (!bValidPair)
    {
        return;
    }

    Players[0]->SetPlayerWorld(SecondWorld);
    Players[1]->SetPlayerWorld(FirstWorld);

    UE_LOG(LogTemp, Log, TEXT("Player world roles swapped."));
}