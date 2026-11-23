#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "TimerManager.h"
#include "PostClearDuelComponent.generated.h"

class AArukielCharacter;
class UAnimationAsset;
class UAnimMontage;
class UAnimSequence;
class UAudioComponent;
class USkeletalMeshComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EPostClearDuelPhase : uint8
{
	Inactive,
	Countdown,
	Active,
	Victory,
	Defeat,
	Cancelled
};

USTRUCT()
struct FPostClearDuelState
{
	GENERATED_BODY()

	UPROPERTY() EPostClearDuelPhase Phase = EPostClearDuelPhase::Inactive;
	UPROPERTY() TObjectPtr<AArukielCharacter> Rival;
	UPROPERTY() float Health = 420.f;
	UPROPERTY() float CountdownEndServerTime = 0.f;
};

/** The existing wizard only gains these combat actions when the server prepares an ending duel. */
UCLASS(ClassGroup=(Player))
class MSA_API UPostClearDuelComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPostClearDuelComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool PrepareDuel(AArukielCharacter* Rival, float CountdownEndServerTime);
	void StartDuel();
	void CancelDuel();

	UFUNCTION(BlueprintPure, Category="Duel") bool IsDuelMode() const { return State.Phase != EPostClearDuelPhase::Inactive; }
	UFUNCTION(BlueprintPure, Category="Duel") bool IsDuelActive() const { return State.Phase == EPostClearDuelPhase::Active; }
	UFUNCTION(BlueprintPure, Category="Duel") EPostClearDuelPhase GetPhase() const { return State.Phase; }
	UFUNCTION(BlueprintPure, Category="Duel") float GetHealth() const { return State.Health; }
	UFUNCTION(BlueprintPure, Category="Duel") float GetMaxHealth() const { return MaxHealth; }
	UFUNCTION(BlueprintPure, Category="Duel") AArukielCharacter* GetRival() const;
	UFUNCTION(BlueprintPure, Category="Duel") float GetCountdownEndServerTime() const { return State.CountdownEndServerTime; }

	UFUNCTION(BlueprintCallable, Category="Duel") void SetBeamHeld(bool bHeld);
	UFUNCTION(BlueprintCallable, Category="Duel") void TryMelee();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	static constexpr float MaxHealth = 420.f;
	AArukielCharacter* Wizard() const;
	UPostClearDuelComponent* RivalDuel() const;
	bool CanAttack() const;
	void FinishDuel(EPostClearDuelPhase Result);
	void ReceiveDuelDamage(AArukielCharacter& Attacker, float Amount);
	void UpdateCapsuleVisibilityResponse();
	void ClearServerAttacks();
	void EndServerBeam();
	void StopLocalBeam();
	void TickBeamDamage();
	void ResolveMelee();
	void PlayMeleeAnimation();
	void RestoreMeleeAnimation();
	void UpdateThirdPersonWand();
	void StopBodyMelee();
	void UpdatePuzzleAudio();
	void PlaySwingAudio(float StartTime);
	void StartBeamAudio(float StartTime);
	void StopBeamAudio();
	UAudioComponent* PlayCasterCue(USoundBase* Cue, float OwnerVolume, float RivalVolume, float StartTime);

	UFUNCTION() void OnRep_DuelState();
	UFUNCTION(Server, Reliable) void ServerSetBeamHeld(bool bHeld);
	UFUNCTION(Server, Reliable) void ServerTryMelee();
	UFUNCTION(Client, Reliable) void ClientStopBeam();
	UFUNCTION(Client, Reliable) void ClientPlayMelee();
	UFUNCTION(NetMulticast, Reliable) void MulticastPlayBodyMelee(double StartServerTime);
	UFUNCTION(NetMulticast, Reliable) void MulticastSetBeamAudio(bool bCasting, double StartServerTime);
	UFUNCTION(NetMulticast, Reliable) void MulticastPlayMeleeImpact(FVector_NetQuantize Contact);

	UPROPERTY(ReplicatedUsing=OnRep_DuelState) FPostClearDuelState State;
	UPROPERTY(EditDefaultsOnly, Category="Duel|Animation") TObjectPtr<UAnimSequence> BlueMelee;
	UPROPERTY(EditDefaultsOnly, Category="Duel|Animation") TObjectPtr<UAnimSequence> PinkMelee;
	UPROPERTY(EditDefaultsOnly, Category="Duel|Animation") TObjectPtr<UAnimSequence> BodyMelee;
	UPROPERTY(EditDefaultsOnly, Category="Duel|Animation") TObjectPtr<UStaticMesh> BlueBodyWand;
	UPROPERTY(EditDefaultsOnly, Category="Duel|Animation") TObjectPtr<UStaticMesh> PinkBodyWand;
	UPROPERTY(EditDefaultsOnly, Category="Duel|Audio") TObjectPtr<USoundBase> SwingCue;
	UPROPERTY(EditDefaultsOnly, Category="Duel|Audio") TObjectPtr<USoundBase> ImpactCue;
	UPROPERTY(EditDefaultsOnly, Category="Duel|Audio") TObjectPtr<USoundBase> ChargeCue;
	UPROPERTY(EditDefaultsOnly, Category="Duel|Audio") TObjectPtr<USoundBase> ReleaseCue;
	UPROPERTY(EditDefaultsOnly, Category="Duel|Audio") TObjectPtr<USoundBase> SustainCue;
	UPROPERTY(Transient) TObjectPtr<UAnimationAsset> PreviousArmsAnimation;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ThirdPersonWand;
	UPROPERTY(Transient) TMap<TObjectPtr<UAudioComponent>, TObjectPtr<USoundBase>> PuzzleAudioSounds;
	TWeakObjectPtr<USkeletalMeshComponent> SwingingArms;
	TWeakObjectPtr<UAnimMontage> BodyMeleeMontage;
	TWeakObjectPtr<UAudioComponent> ChargeAudio;
	TWeakObjectPtr<UAudioComponent> SustainAudio;
	TEnumAsByte<ECollisionResponse> PreviousVisibilityResponse = ECR_Ignore;
	FTimerHandle BeamTimer;
	FTimerHandle MeleeTimer;
	FTimerHandle RestoreArmsTimer;
	FTimerHandle SwingAudioTimer;
	FTimerHandle BeamAudioTimer;
	double BeamStartedAt = 0.0;
	double NextMeleeAt = 0.0;
	double NextBeamAt = 0.0;
	float PreviousArmsTime = 0.f;
	float PreviousArmsRate = 1.f;
	uint8 PreviousArmsMode = 0;
	bool bPreviousArmsPlaying = false;
	bool bPreviousArmsLooping = false;
	bool bPreviousArmsReverse = false;
	bool bVisibilityOverridden = false;
	bool bLocalBeamHeld = false;
	bool bServerBeamHeld = false;
};
