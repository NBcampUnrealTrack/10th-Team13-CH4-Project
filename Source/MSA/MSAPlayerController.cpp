#include "MSAPlayerController.h"

#include "MSAGameMode.h"
#include "Engine/World.h"
#include "Puzzle/FinalPuzzleInteractionComponent.h"


void AMSAPlayerController::RequestSwapRoles()
{
    // 이 PC의 플레이어만 요청을 보냄
    if (!IsLocalController())
    {
        return;
    }

    ServerRequestSwapRoles();
}

void AMSAPlayerController::ServerRequestSwapRoles_Implementation()
{
    UWorld* World = GetWorld();

    if (!World)
    {
        return;
    }

    AMSAGameMode* GameMode =
        World->GetAuthGameMode<AMSAGameMode>();

    if (!GameMode)
    {
        return;
    }

    GameMode->TrySwapRoles(this);
}

void AMSAPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();

    if (!InputComponent)
    {
        return;
    }

    InputComponent->BindKey(
        EKeys::One, IE_Pressed, this,
        &AMSAPlayerController::ConfirmRealityForTest
    );

    InputComponent->BindKey(
        EKeys::Two, IE_Pressed, this,
        &AMSAPlayerController::ConfirmMirrorForTest
    );
}

void AMSAPlayerController::ConfirmWorldRole(EPlayerWorld DesiredWorld)
{
    if (IsLocalController())
    {
        ServerConfirmWorldRole(DesiredWorld);
    }
}

void AMSAPlayerController::ServerConfirmWorldRole_Implementation(
    EPlayerWorld DesiredWorld
)
{
    if (UWorld* World = GetWorld())
    {
        if (AMSAGameMode* GameMode =
            World->GetAuthGameMode<AMSAGameMode>())
        {
            GameMode->TryConfirmWorldRole(this, DesiredWorld);
        }
    }
}

void AMSAPlayerController::ConfirmRealityForTest()
{
    ConfirmWorldRole(EPlayerWorld::Reality);
}

void AMSAPlayerController::ConfirmMirrorForTest()
{
    ConfirmWorldRole(EPlayerWorld::Mirror);
}

void AMSAPlayerController::PreClientTravel(
    const FString& PendingURL,
    ETravelType TravelType,
    bool bIsSeamlessTravel
)
{
    if (IsLocalController())
    {
        OnBeforeMapTravel();
    }

    Super::PreClientTravel(
        PendingURL,
        TravelType,
        bIsSeamlessTravel
    );
}

// 테스트용 아이템 지급
void AMSAPlayerController::GiveTestLenses()
{
#if WITH_EDITOR
    if (IsLocalController() && GetWorld() && GetWorld()->WorldType == EWorldType::PIE)
    {
        ServerGiveTestLenses();
    }
#endif
}

// 테스트용 아이템 지급
void AMSAPlayerController::ServerGiveTestLenses_Implementation()
{
#if WITH_EDITOR
    if (!GetWorld() || GetWorld()->WorldType != EWorldType::PIE)
    {
        return;
    }

    APawn* PlayerPawn = GetPawn();
    UFinalPuzzleInteractionComponent* Interaction = PlayerPawn
        ? PlayerPawn->FindComponentByClass<UFinalPuzzleInteractionComponent>() : nullptr;
    if (Interaction && Interaction->TryGiveTestLenses())
    {
        ClientMessage(TEXT("Test lenses ready: Star, Moon, Sun."));
    }
    else
    {
        ClientMessage(TEXT("GiveTestLenses requires a Reality player with enough free inventory slots."));
    }
#endif
}
