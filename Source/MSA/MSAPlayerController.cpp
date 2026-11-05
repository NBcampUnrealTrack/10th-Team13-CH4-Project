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
        EKeys::R,
        IE_Pressed,
        this,
        &AMSAPlayerController::RequestSwapRoles
    );
}