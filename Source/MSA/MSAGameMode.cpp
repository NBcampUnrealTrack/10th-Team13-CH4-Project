#include "MSAGameMode.h"
#include "Puzzle/FinalPuzzleController.h"
#include "MSAPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerStart.h"
#include "MSAPlayerController.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
    bool ShouldUseStreamedRoomMap()
    {
        const TCHAR* CommandLine = FCommandLine::Get();
        if (FParse::Param(CommandLine, TEXT("MSACombinedPresentation")))
        {
            return true;
        }
        FString Variant;
        return FParse::Value(CommandLine, TEXT("MSARoomBenchVariant="), Variant)
            && Variant == TEXT("stream");
    }
}

AMSAGameMode::AMSAGameMode()
{
    PlayerStateClass = AMSAPlayerState::StaticClass();

    PlayerControllerClass = AMSAPlayerController::StaticClass();

    // 역할과 준비 상태가 정해진 뒤 직접 스폰할 예정
    bStartPlayersAsSpectators = true;
    bUseSeamlessTravel = true;
}

void AMSAGameMode::HandleStartingNewPlayer_Implementation(
    APlayerController* NewPlayer
)
{
    if (!NewPlayer)
    {
        return;
    }

    const FString CurrentMap =
        UGameplayStatics::GetCurrentLevelName(this, true);

    const bool bIsStreamedRoomMap = ShouldUseStreamedRoomMap()
        && CurrentMap == TEXT("MainLevel_DecorStream_AB");
    if (CurrentMap != TEXT("MainLevel") && !bIsStreamedRoomMap)
    {
        UE_LOG(
            LogTemp,
            Log,
            TEXT("Waiting for world role selection.")
        );
        return;
    }

    const AMSAPlayerState* MSAState =
        NewPlayer->GetPlayerState<AMSAPlayerState>();

    if (!MSAState ||
        MSAState->GetPlayerWorld() == EPlayerWorld::Unassigned)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Cannot spawn: world role is unassigned.")
        );
        return;
    }

    if (!NewPlayer->GetPawn())
    {
        RestartPlayer(NewPlayer);
    }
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

void AMSAGameMode::TryConfirmWorldRole(
    APlayerController* RequestingPlayer,
    EPlayerWorld DesiredWorld
)
{
    UE_LOG(
        LogTemp,
        Warning,
        TEXT("Role request: Controller=%s / Role=%d / Pawn=%s / Players=%d"),
        *GetNameSafe(RequestingPlayer),
        static_cast<int32>(DesiredWorld),
        *GetNameSafe(
            RequestingPlayer ? RequestingPlayer->GetPawn() : nullptr
        ),
        GameState ? GameState->PlayerArray.Num() : -1
    );
    if (!RequestingPlayer || !GameState || RequestingPlayer->GetPawn())
    {
        return;
    }

    AMSAPlayerState* RequestingState =
        RequestingPlayer->GetPlayerState<AMSAPlayerState>();

    if (!RequestingState ||
        !GameState->PlayerArray.Contains(RequestingState))
    {
        return;
    }

    // Unassigned는 게임 시작 전 선택 취소에 사용한다.
    if (DesiredWorld == EPlayerWorld::Unassigned)
    {
        RequestingState->SetPlayerWorld(EPlayerWorld::Unassigned);
        return;
    }

    if (DesiredWorld != EPlayerWorld::Reality &&
        DesiredWorld != EPlayerWorld::Mirror)
    {
        return;
    }

    APlayerController* OtherPlayer = nullptr;

    for (APlayerState* State : GameState->PlayerArray)
    {
        AMSAPlayerState* OtherState = Cast<AMSAPlayerState>(State);
        if (!OtherState || OtherState == RequestingState)
        {
            continue;
        }

        if (OtherState->GetPlayerWorld() == DesiredWorld)
        {
            UE_LOG(LogTemp, Warning, TEXT("World role is already taken."));
            return;
        }

        if (OtherState->GetPlayerWorld() != EPlayerWorld::Unassigned)
        {
            OtherPlayer = Cast<APlayerController>(OtherState->GetOwner());
        }
    }

    RequestingState->SetPlayerWorld(DesiredWorld);

    UE_LOG(
        LogTemp,
        Log,
        TEXT("World role confirmed: %s"),
        DesiredWorld == EPlayerWorld::Reality
        ? TEXT("Reality")
        : TEXT("Mirror")
    );

    if (GameState->PlayerArray.Num() != 2 ||
        !OtherPlayer || OtherPlayer->GetPawn())
    {
        return;
    }

    if (bTravelToMainStarted || !GetWorld())
    {
        return;
    }

    bTravelToMainStarted = true;

    const TCHAR* DestinationMap = ShouldUseStreamedRoomMap()
        ? TEXT("/Game/MainLevel/Maps/MainLevel_DecorStream_AB")
        : TEXT("/Game/MainLevel/Maps/MainLevel");
    const bool bTravelStarted = GetWorld()->ServerTravel(DestinationMap);

    if (!bTravelStarted)
    {
        bTravelToMainStarted = false;

        UE_LOG(
            LogTemp,
            Error,
            TEXT("Failed to start travel to MainLevel.")
        );
    }
}

bool AMSAGameMode::PlayerCanRestart_Implementation(
    APlayerController* Player
)
{
    if (!GameState || GameState->PlayerArray.Num() != 2)
    {
        return false;
    }

    for (APlayerState* State : GameState->PlayerArray)
    {
        const AMSAPlayerState* MSAState =
            Cast<AMSAPlayerState>(State);

        if (!MSAState ||
            MSAState->GetPlayerWorld() == EPlayerWorld::Unassigned)
        {
            return false;
        }
    }

    return Super::PlayerCanRestart_Implementation(Player);
}
void AMSAGameMode::CompleteFinalPuzzle(AFinalPuzzleController* Puzzle)
{
    if (bFinalPuzzleComplete || !IsValid(Puzzle) || Puzzle->GetWorld() != GetWorld() || !Puzzle->IsPuzzleSolved()) return;
    bFinalPuzzleComplete = true;
    OnFinalPuzzleComplete();
}
