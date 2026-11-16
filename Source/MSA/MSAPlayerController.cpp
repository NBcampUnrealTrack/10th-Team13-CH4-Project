#include "MSAPlayerController.h"

#include "MSAGameMode.h"
#include "Engine/World.h"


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