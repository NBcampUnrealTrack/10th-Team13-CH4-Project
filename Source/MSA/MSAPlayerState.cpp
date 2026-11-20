#include "MSAPlayerState.h"
#include "Net/UnrealNetwork.h"

EPlayerWorld AMSAPlayerState::GetPlayerWorld()const
{
	return PlayerWorld;
}
void AMSAPlayerState::SetPlayerWorld(EPlayerWorld NewWorld)
{
	if (!HasAuthority())
	{
		return;
	}

	PlayerWorld = NewWorld;
}

void AMSAPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps)const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AMSAPlayerState, PlayerWorld);
}

void AMSAPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	if (AMSAPlayerState* NewState =
		Cast<AMSAPlayerState>(PlayerState))
	{
		NewState->PlayerWorld = PlayerWorld;
	}
}
