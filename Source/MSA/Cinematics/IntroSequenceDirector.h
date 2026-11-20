#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "IntroSequenceDirector.generated.h"

class APlayerController;
class APlayerCameraManager;
class UInputComponent;
class ULevelStreaming;
class ULightComponent;
class UTextBlock;

UCLASS()
class UIntroSkipPrompt : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetVoteCount(uint8 Count);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Label;

	uint8 VoteCount = 0;
};

/** The persistent director releases the completed sequence's strong asset reference. */
UCLASS()
class MSA_API UIntroLevelSequencePlayer : public ULevelSequencePlayer
{
	GENERATED_BODY()
public:
	void ClearIntroSequence();
};

/** Standalone-previewable, server-started intro with the engine's travel readiness barrier. */
UCLASS(Blueprintable)
class MSA_API AIntroSequenceDirector : public ALevelSequenceActor
{
	GENERATED_BODY()

public:
	explicit AIntroSequenceDirector(const FObjectInitializer& ObjectInitializer);
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** MainLevel keeps real pawns out of the scene until the replicated intro completes. */
	static bool IsMainIntroBlocking(const UWorld* World);
	/** Register a vote from the server-owned controller that received a local player's request. */
	static void RequestMainIntroSkip(APlayerController& Controller);
	/** Resolve authored camera/actor bindings without playing the cinematic. */
	UFUNCTION(BlueprintCallable, Category="Intro|Editor", meta=(DevelopmentOnly))
	bool PrepareEditorBindingValidation();
	/** Rewrite an actor reference only on the duplicated IntroOptimized sequence. */
	UFUNCTION(BlueprintCallable, Category="Intro|Editor", meta=(DevelopmentOnly))
	bool RebindEditorActor(FGuid BindingId, AActor* Target);
	/** Spawn directly into an editor world without viewport placement or Sequencer UI. */
	UFUNCTION(BlueprintCallable, Category="Intro|Editor", meta=(DevelopmentOnly))
	static AActor* SpawnEditorActorDirect(UWorld* World, TSubclassOf<AActor> ActorClass, FTransform Transform);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Intro", meta=(ClampMin="0.0", Units="s"))
	float ReadyWarmupSeconds = .5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Intro", meta=(ClampMin="5.0", Units="s"))
	float ReadinessTimeoutSeconds = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Intro", meta=(ClampMin="5.0", Units="s"))
	float PlaybackTimeoutPadding = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Intro|Main Level")
	TSoftObjectPtr<ULevelSequence> MainIntroSequence;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Intro|Main Level")
	FName PerformanceLevelPackage = TEXT("/Game/Cinematics/Maps/L_MainLevel_IntroPerformance");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Intro|Main Level")
	FName IntroDecorLevelPackage = TEXT("/Game/MainLevel/Maps/MainLevel_Decor_Reality");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Intro|Main Level")
	TArray<TSoftObjectPtr<AActor>> ActorsToHide;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Intro|Main Level")
	TArray<FName> ScopedConsoleVariables;

private:
	struct FLocalViewState
	{
		TWeakObjectPtr<APlayerController> Controller;
		TWeakObjectPtr<APlayerCameraManager> Camera;
		TWeakObjectPtr<UInputComponent> SkipInput;
		TWeakObjectPtr<UIntroSkipPrompt> SkipPrompt;
		bool bAutoManageCamera = true;
		bool bClientSimulatingCamera = false;
		bool bWasCinematic = false;
		bool bShowMouseCursor = false;
		bool bShowHUD = true;
		bool bPresentationStarted = false;
	};
	struct FStreamState
	{
		TWeakObjectPtr<ULevelStreaming> Streaming;
		uint8 RestoreFlags = 0;
	};
	struct FHiddenActorState
	{
		TWeakObjectPtr<AActor> Actor;
		bool bWasHidden = false;
	};
	struct FLightState
	{
		TWeakObjectPtr<ULightComponent> Light;
		bool bWasVisible = false;
	};

	UFUNCTION() void OnSequenceStarted();
	UFUNCTION() void OnSequenceFinished();
	UFUNCTION() void OnRep_Failed();
	UFUNCTION() void OnRep_MainIntroCompleted();
	UFUNCTION() void OnRep_IntroSkipVoteCount();
	bool BeginMainIntro();
	bool CaptureRequiredStreamingState();
	void NotifyReadyClientsOfRequiredStreaming();
	void ApplySceneOverrides();
	void RestoreSceneOverrides();
	void CleanupMainIntro(bool bKeepBlack);
	void CompleteMainIntro();
	bool ArePlayersAndLevelsReady() const;
	void PrepareLocalViews();
	void StartLocalPresentation();
	void AddLocalSkipControls(APlayerController& Controller, FLocalViewState& View);
	bool UpdateIntroSkipVotes();
	void HoldLocalViewsBlack();
	void ReleaseLocalViewTargets();
	void RestoreLocalViews(bool bKeepBlack = false);
	void FailIntro();

	TArray<FLocalViewState> LocalViews;
	TArray<FStreamState> RequiredStreams;
	TSet<TWeakObjectPtr<APlayerController>> StreamingNotifiedControllers;
	TSet<TWeakObjectPtr<APlayerController>> IntroSkipVoters;
	TArray<FHiddenActorState> HiddenActors;
	TArray<FLightState> HiddenLights;
	float WaitingSeconds = 0.f;
	float WarmupSeconds = 0.f;
	float PlaybackSeconds = 0.f;
	float PlaybackDeadline = 0.f;
	bool bPlaybackRequested = false;
	bool bLocalPlaybackStarted = false;
	bool bTravelStarted = false;
	bool bStandalonePreviewComplete = false;
	bool bDirectorEnabled = true;
	bool bIsMainIntroFlow = false;
	bool bMainIntroCleanupDone = false;
	UPROPERTY(Replicated)
	TArray<uint8> RequiredStreamingRestoreFlags;
	UPROPERTY(ReplicatedUsing=OnRep_MainIntroCompleted)
	bool bMainIntroCompleted = false;
	UPROPERTY(ReplicatedUsing=OnRep_IntroSkipVoteCount)
	uint8 IntroSkipVoteCount = 0;
	UPROPERTY(ReplicatedUsing=OnRep_Failed)
	bool bFailed = false;
};
