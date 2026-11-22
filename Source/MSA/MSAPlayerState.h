#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "MSATypes.h"
#include "MSAPlayerState.generated.h"



UCLASS()
class MSA_API AMSAPlayerState : public APlayerState
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintPure, Category = "Player|World")
	EPlayerWorld GetPlayerWorld() const;
	void SetPlayerWorld(EPlayerWorld NewWorld);
	bool RecordDiaryPage(uint8 PageIndex);
	bool HasReadAllDiaryPages() const;
	uint8 GetDiaryPageCount() const;

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps
	) const override;
	virtual void CopyProperties(APlayerState* PlayerState) override;
	
private:
	UPROPERTY(Replicated)
	uint8 DiaryPageMask = 0;

	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category = "Player|World", meta = (AllowPrivateAccess = "true"))
	EPlayerWorld PlayerWorld = EPlayerWorld::Unassigned;


};
