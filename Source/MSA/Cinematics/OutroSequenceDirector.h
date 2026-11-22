#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "Engine/LevelStreamingDynamic.h"
#include "MSA/Environment/FinalPortalLayout.h"
#include "Subsystems/WorldSubsystem.h"
#include "OutroSequenceDirector.generated.h"

class AHUD;
class ACharacter;
class AFinalPuzzleController;
class ALevelSequenceActor;
class APlayerController;
class APawn;
struct FStreamableHandle;
class UCapsuleComponent;
class ULevelSequence;
class ULightComponent;
class UUserWidget;

UCLASS(Transient)
class UOutroLocalStreamingLevel : public ULevelStreamingDynamic
{
	GENERATED_BODY()

	virtual bool CanReplicateStreamingStatus() const override { return false; }
};

/** Presents the local ending and coordinates its server-owned portal crossing. */
UCLASS()
class UOutroSequenceDirector : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	bool TryPlay(FSimpleDelegate OnFinished, const FSoftObjectPath& BadEndingPath = FSoftObjectPath(),
		AFinalPuzzleController* HiddenEndingPuzzle = nullptr);
	bool OpenFinalPortal(AFinalPuzzleController& Puzzle);
	void OnPortalTravelerArrived(APawn& Pawn);
	virtual bool IsTickable() const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

private:
	UFUNCTION() void HandleFinished();
	UFUNCTION() void HandleStopped();
	void RequestOutroSequence(const FSoftObjectPath& Path);
	void OnOutroSequenceLoaded(FSoftObjectPath Path);
	bool StartOutro(APlayerController& Controller);
	void HoldLocalView(APlayerController& Controller);
	void TickPortalTraversal(AFinalPuzzleController& Puzzle);
	bool CrossPortal(AFinalPuzzleController& Puzzle, APlayerController& Controller, ACharacter& Character,
		const FVector& Previous, const FVector& Current);
	void SetPortalCollisionBypass(UCapsuleComponent* Capsule);
	void LoadRealityDecor(bool bMakeVisible = true);
	void SwitchToRealityLighting(bool bKeepMirrorLights = false);
	void KeepRealityPresentation(bool bReleaseMirrorDecor = false);
	void RestoreRoomPresentation();
	void FinishPlayback(bool bShowClear, bool bCompleted);

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;
	UPROPERTY(Transient)
	TObjectPtr<ULevelSequence> PreparedSequence;
	TSharedPtr<FStreamableHandle> OutroSequenceLoad;
	FSoftObjectPath OutroSequencePath;
	TWeakObjectPtr<ULevelStreamingDynamic> RealityDecor;
	TWeakObjectPtr<APlayerController> LocalController;
	TWeakObjectPtr<APawn> LocalPawn;
	TWeakObjectPtr<APawn> PortalTraveler;
	TWeakObjectPtr<AHUD> HiddenHUD;
	TArray<TWeakObjectPtr<APawn>> HiddenPawns;
	TMap<TWeakObjectPtr<UUserWidget>, ESlateVisibility> HiddenWidgets;
	TMap<TWeakObjectPtr<ULightComponent>, bool> SavedLightVisibility;
	FSimpleDelegate ClearScreen;
	FFinalPortalLayout PortalLayout;
	TWeakObjectPtr<AFinalPuzzleController> OpenPortalPuzzle;
	TWeakObjectPtr<AFinalPuzzleController> BadEndingPuzzle;
	TWeakObjectPtr<ACharacter> ApproachingCharacter;
	TWeakObjectPtr<UCapsuleComponent> BypassingCapsule;
	FVector LastPortalPosition = FVector::ZeroVector;
	double ReunionTime = 0.0;
	bool bRestoreControllerInput = false;
	bool bRestorePawnInput = false;
	bool bAutoManageViewTarget = false;
	bool bClientSimulatingViewTarget = false;
	bool bShowMouseCursor = false;
	bool bMirror = false;
	bool bBadEnding = false;
	bool bRealityDecorAlreadyVisible = false;
	bool bRealityLightingActive = false;
	bool bPlaybackEnded = false;
	bool bPlaybackCompleted = false;
	bool bWaitingForSequence = false;
};
