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
