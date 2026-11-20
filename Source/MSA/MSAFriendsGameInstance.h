#pragma once

#include "CoreMinimal.h"
#include "AdvancedFriendsGameInstance.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "MSAFriendsGameInstance.generated.h"


UCLASS()
class MSA_API UMSAFriendsGameInstance : public UAdvancedFriendsGameInstance
{
	GENERATED_BODY()
public:
	virtual void Init() override;

	UFUNCTION(BlueprintCallable, Category = "Online|Session")
	void HostSession();
	UFUNCTION(BlueprintCallable, Category = "Online|Session")
	void LeaveSession();
	virtual void Shutdown() override;
	

private:
	void HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful);
	FDelegateHandle CreateSessionCompleteDelegateHandle;

	void HandleSessionInviteAccepted(
		bool bWasSuccessful,
		int32 LocalUserNum,
		TSharedPtr<const FUniqueNetId> UserId,
		const FOnlineSessionSearchResult& InviteResult
	);

	FDelegateHandle InviteAcceptedDelegateHandle;
	void JoinInvitedSession(
		int32 LocalUserNum,
		const FOnlineSessionSearchResult& InviteResult
	);

	void HandleJoinSessionComplete(
		FName SessionName,
		EOnJoinSessionCompleteResult::Type Result
	);

	FDelegateHandle JoinSessionCompleteDelegateHandle;

	int32 JoiningLocalUserNum = INDEX_NONE;

	void HandleDestroySessionComplete(
		FName SessionName,
		bool bwasSuccessful
	);

	void ReturnToTestMap();

	FDelegateHandle DestroySessionCompleteDelegateHandle;

	bool bIsLeavingSession = false;
};
