#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PuzzleRewardDrawer.generated.h"

class APickupItem;

UCLASS()
class MSA_API APuzzleRewardDrawer : public AActor
{
	GENERATED_BODY()

public:
	APuzzleRewardDrawer();
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Reward")
	void OpenReward();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY(EditInstanceOnly, Category = "Reward")
	TObjectPtr<AActor> Drawer;

	UPROPERTY(EditInstanceOnly, Category = "Reward")
	TSubclassOf<APickupItem> RewardClass;

	UPROPERTY(EditInstanceOnly, Category = "Reward")
	FText OpenNotification;

	//서랍 이동은 월드 좌표, 보상 배치는 이 액터의 트랜스폼을 사용
	UPROPERTY(EditInstanceOnly, Category = "Reward")
	FVector OpenOffset = FVector(0.0, 30.0, 0.0);

	// Height from the drawer's lower mesh bound to the bottom of the displayed reward.
	UPROPERTY(EditInstanceOnly, Category = "Reward", meta = (ClampMin = "0", Units = "cm"))
	float RewardBottomOffset = 2.0f;

	// Distance inward from the open drawer's front bounds. Zero uses the automatic placement.
	UPROPERTY(EditInstanceOnly, Category = "Reward", meta = (ClampMin = "0", Units = "cm"))
	float RewardInsetFromFront = 0.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Open)
	bool bOpen = false;

	bool bRewardSpawned = false;
	bool bDrawerMoved = false;
	FVector ClosedLocation = FVector::ZeroVector;

	UFUNCTION()
	void OnRep_Open();

	void CloseAfterPickup();
	void NotifyDrawerWorld() const;
};
