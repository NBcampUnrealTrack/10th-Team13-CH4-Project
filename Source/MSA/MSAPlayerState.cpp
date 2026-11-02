#include "MSAPlayerState.h"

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
