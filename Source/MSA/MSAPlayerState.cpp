#include "MSAPlayerState.h"
#include "Environment/TornDiaryPage.h"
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
	DOREPLIFETIME_CONDITION(AMSAPlayerState, DiaryPageMask, COND_OwnerOnly);
}

void AMSAPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	if (AMSAPlayerState* NewState =
		Cast<AMSAPlayerState>(PlayerState))
	{
		NewState->PlayerWorld = PlayerWorld;
		NewState->DiaryPageMask = DiaryPageMask;
	}
}

bool AMSAPlayerState::RecordDiaryPage(uint8 PageIndex)
{
	if (!HasAuthority() || PlayerWorld != EPlayerWorld::Reality || PageIndex >= ATornDiaryPage::PageCount)
	{
		return false;
	}
	DiaryPageMask |= 1 << PageIndex;
	ForceNetUpdate();
	return true;
}

bool AMSAPlayerState::HasReadAllDiaryPages() const
{
	return PlayerWorld == EPlayerWorld::Reality && DiaryPageMask == ATornDiaryPage::AllPages;
}

uint8 AMSAPlayerState::GetDiaryPageCount() const
{
	uint8 Count = 0;
	for (uint8 Index = 0; Index < ATornDiaryPage::PageCount; ++Index)
	{
		Count += (DiaryPageMask >> Index) & 1;
	}
	return Count;
}
