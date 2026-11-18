#include "IntroSequenceDirector.h"
#include "IntroConsoleVariableScope.h"

#include "MSA/MSAGameMode.h"
#include "MSA/MSAPlayerState.h"
#include "MSA/MSATypes.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/LightComponent.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "EngineUtils.h"
#include "LevelSequence.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "MovieScenePossessable.h"
#include "Net/UnrealNetwork.h"

namespace
{
	const FName ActiveIntroTag(TEXT("ArukielIntro.Active"));
	const FName MirrorLampTag(TEXT("ArukielLamp.Mirror"));
	bool IsMainWorld(const UWorld* World)
	{
		return World && UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) == TEXT("/Game/MainLevel/Maps/MainLevel");
	}
}

void UIntroLevelSequencePlayer::ClearIntroSequence()
{
	Stop();
	TearDown();
	Sequence = nullptr;
}

AIntroSequenceDirector::AIntroSequenceDirector(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UIntroLevelSequencePlayer>(TEXT("AnimationPlayer")))
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	bAlwaysRelevant = true;
	SetReplicatePlayback(true);
	PlaybackSettings.bAutoPlay = false;
	PlaybackSettings.bPauseAtEnd = false;
	PlaybackSettings.LoopCount.Value = 0;
	// The director owns local input/HUD state, avoiding stacked sequence input locks.
	PlaybackSettings.bDisableMovementInput = false;
	PlaybackSettings.bDisableLookAtInput = false;
	PlaybackSettings.bHidePlayer = false;
	PlaybackSettings.bHideHud = false;
	ScopedConsoleVariables.Add(TEXT("r.VolumetricFog.StartDistance"));
}

bool AIntroSequenceDirector::IsMainIntroBlocking(const UWorld* World)
{
	if (!IsMainWorld(World) || !World->URL.HasOption(TEXT("PlayIntro")))
	{
		return false;
	}
	for (TActorIterator<AIntroSequenceDirector> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (IsValid(*It) && !It->IsActorBeingDestroyed())
		{
			return !It->bMainIntroCompleted;
		}
	}
	// Loading/actor initialization must not accidentally spawn a pawn before the director exists.
	return true;
}

void AIntroSequenceDirector::BeginPlay()
{
	bIsMainIntroFlow = IsMainWorld(GetWorld()) && GetWorld()->URL.HasOption(TEXT("PlayIntro"));
	bDirectorEnabled = !IsMainWorld(GetWorld()) || bIsMainIntroFlow;
	// Authored defaults must not race the two-player readiness barrier.
	PlaybackSettings.bAutoPlay = false;
	PlaybackSettings.bPauseAtEnd = false;
	PlaybackSettings.LoopCount.Value = 0;
	PlaybackSettings.bDisableMovementInput = false;
	PlaybackSettings.bDisableLookAtInput = false;
	PlaybackSettings.bHidePlayer = false;
	PlaybackSettings.bHideHud = false;
	if (ULevelSequencePlayer* Player = GetSequencePlayer())
	{
		Player->SetPlaybackSettings(PlaybackSettings);
	}
	Super::BeginPlay();
	if (!bDirectorEnabled || bMainIntroCompleted)
	{
		SetActorTickEnabled(false);
		return;
	}
	if (bIsMainIntroFlow && !BeginMainIntro())
	{
		return;
	}
	PrepareLocalViews();
	if (ULevelSequencePlayer* Player = GetSequencePlayer())
	{
		Player->OnPlay.AddUniqueDynamic(this, &AIntroSequenceDirector::OnSequenceStarted);
		Player->OnFinished.AddUniqueDynamic(this, &AIntroSequenceDirector::OnSequenceFinished);
		if (Player->IsPlaying())
		{
			OnSequenceStarted();
		}
	}
}

bool AIntroSequenceDirector::CaptureRequiredStreamingState()
{
	RequiredStreams.Reset();
	const FName Packages[] = { PerformanceLevelPackage, IntroDecorLevelPackage };
	for (FName Package : Packages)
	{
		ULevelStreaming* Found = nullptr;
		for (ULevelStreaming* Streaming : GetWorld()->GetStreamingLevels())
		{
			if (Streaming && UWorld::RemovePIEPrefix(Streaming->GetWorldAssetPackageName()) == Package.ToString())
			{
				Found = Streaming;
				break;
			}
		}
		if (!Found)
		{
			return false;
		}
		FStreamState& State = RequiredStreams.AddDefaulted_GetRef();
		State.Streaming = Found;
		State.RestoreFlags = (Found->ShouldBeLoaded() ? 1 : 0) | (Found->GetShouldBeVisibleFlag() ? 2 : 0);
	}
	if (HasAuthority())
	{
		RequiredStreamingRestoreFlags.Reset();
		for (const FStreamState& State : RequiredStreams)
		{
			RequiredStreamingRestoreFlags.Add(State.RestoreFlags);
		}
	}
	return true;
}

bool AIntroSequenceDirector::BeginMainIntro()
{
	GetWorld()->GetWorldSettings()->Tags.AddUnique(ActiveIntroTag);
	PrepareLocalViews();
	FIntroConsoleVariableScope::Acquire(this, ScopedConsoleVariables);
	ApplySceneOverrides();
	if (!CaptureRequiredStreamingState())
	{
		FailIntro(TEXT("MainLevel is missing its authored performance or Reality decor streaming level."));
		return false;
	}
	ULevelSequence* SequenceAsset = MainIntroSequence.LoadSynchronous();
	if (!SequenceAsset)
	{
		FailIntro(TEXT("MainIntroSequence could not be loaded."));
		return false;
	}
	SetSequence(SequenceAsset);
	if (HasAuthority())
	{
		for (const FStreamState& State : RequiredStreams)
		{
			State.Streaming->SetShouldBeLoaded(true);
			State.Streaming->SetShouldBeVisible(true);
		}
		NotifyReadyClientsOfRequiredStreaming();
		ForceNetUpdate();
	}
	return true;
}

void AIntroSequenceDirector::NotifyReadyClientsOfRequiredStreaming()
{
	if (!HasAuthority())
	{
		return;
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!IsValid(PC) || !PC->HasClientLoadedCurrentWorld() || StreamingNotifiedControllers.Contains(PC))
		{
			continue;
		}
		for (const FStreamState& State : RequiredStreams)
		{
			if (ULevelStreaming* Streaming = State.Streaming.Get())
			{
				PC->LevelStreamingStatusChanged(Streaming, true, true, false, false, INDEX_NONE);
			}
		}
		StreamingNotifiedControllers.Add(PC);
	}
}

void AIntroSequenceDirector::ApplySceneOverrides()
{
	for (const TSoftObjectPtr<AActor>& Reference : ActorsToHide)
	{
		AActor* Actor = Reference.Get();
		if (IsValid(Actor) && Actor->GetWorld() == GetWorld() &&
			!HiddenActors.ContainsByPredicate([Actor](const FHiddenActorState& State) { return State.Actor.Get() == Actor; }))
		{
			HiddenActors.Add({ Actor, Actor->IsHidden() });
			Actor->SetActorHiddenInGame(true);
		}
	}
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(MirrorLampTag))
		{
			continue;
		}
		const TInlineComponentArray<ULightComponent*> Lights(*It);
		for (ULightComponent* Light : Lights)
		{
			if (IsValid(Light) && !HiddenLights.ContainsByPredicate([Light](const FLightState& State) { return State.Light.Get() == Light; }))
			{
				HiddenLights.Add({ Light, Light->IsVisible() });
				Light->SetVisibility(false, false);
			}
		}
	}
}

void AIntroSequenceDirector::RestoreSceneOverrides()
{
	for (const FHiddenActorState& State : HiddenActors)
	{
		if (State.Actor.IsValid())
		{
			State.Actor->SetActorHiddenInGame(State.bWasHidden);
		}
	}
	for (const FLightState& State : HiddenLights)
	{
		if (State.Light.IsValid())
		{
			State.Light->SetVisibility(State.bWasVisible, false);
		}
	}
	HiddenActors.Reset();
	HiddenLights.Reset();
}

void AIntroSequenceDirector::CleanupMainIntro(bool bKeepBlack)
{
	if (!bIsMainIntroFlow || bMainIntroCleanupDone)
	{
		return;
	}
	bMainIntroCleanupDone = true;
	if (ULevelSequencePlayer* Player = GetSequencePlayer())
	{
		Player->OnPlay.RemoveDynamic(this, &AIntroSequenceDirector::OnSequenceStarted);
		Player->OnFinished.RemoveDynamic(this, &AIntroSequenceDirector::OnSequenceFinished);
		Player->Stop();
		ResetBindings();
		SetSequence(nullptr);
		if (UIntroLevelSequencePlayer* IntroPlayer = Cast<UIntroLevelSequencePlayer>(Player))
		{
			IntroPlayer->ClearIntroSequence();
		}
		else
		{
			Player->TearDown();
			UE_LOG(LogTemp, Warning, TEXT("Intro player is not UIntroLevelSequencePlayer; completed asset may stay resident."));
		}
	}
	RestoreSceneOverrides();
	FIntroConsoleVariableScope::Release(this);
	for (int32 Index = 0; Index < RequiredStreams.Num(); ++Index)
	{
		const FStreamState& State = RequiredStreams[Index];
		if (State.Streaming.IsValid())
		{
			const uint8 Flags = RequiredStreamingRestoreFlags.IsValidIndex(Index)
				? RequiredStreamingRestoreFlags[Index] : (HasAuthority() ? State.RestoreFlags : 0);
			State.Streaming->SetShouldBeVisible((Flags & 2) != 0);
			State.Streaming->SetShouldBeLoaded((Flags & 1) != 0);
			if (HasAuthority())
			{
				for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
				{
					if (APlayerController* PC = It->Get())
					{
						PC->LevelStreamingStatusChanged(State.Streaming.Get(), (Flags & 1) != 0,
							(Flags & 2) != 0, false, false, INDEX_NONE);
					}
				}
			}
		}
	}
	StreamingNotifiedControllers.Reset();
	RestoreLocalViews(bKeepBlack);
	GetWorld()->GetWorldSettings()->Tags.Remove(ActiveIntroTag);
}

void AIntroSequenceDirector::CompleteMainIntro()
{
	if (!HasAuthority() || bMainIntroCompleted || bFailed)
	{
		return;
	}
	bMainIntroCompleted = true;
	CleanupMainIntro(true);
	ForceNetUpdate();
	if (AMSAGameMode* Mode = GetWorld()->GetAuthGameMode<AMSAGameMode>())
	{
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			Mode->HandleStartingNewPlayer(It->Get());
		}
	}
	UE_LOG(LogTemp, Log, TEXT("INTRO_MAIN_COMPLETE: same MainLevel retained; real player spawning released."));
}

void AIntroSequenceDirector::OnRep_MainIntroCompleted()
{
	if (bMainIntroCompleted)
	{
		CleanupMainIntro(true);
	}
}

bool AIntroSequenceDirector::PrepareEditorBindingValidation()
{
#if WITH_EDITOR
	if (GetWorld() && !GetWorld()->IsGameWorld() && GetSequence() && GetSequencePlayer())
	{
		GetSequencePlayer()->Initialize(GetSequence(), GetLevel(), CameraSettings);
		return true;
	}
#endif
	return false;
}

bool AIntroSequenceDirector::RebindEditorActor(FGuid BindingId, AActor* Target)
{
#if WITH_EDITOR
	UWorld* World = GetWorld();
	ULevelSequence* Sequence = GetSequence();
	if (!World || World->IsGameWorld() || !IsValid(Target) || Target->GetWorld() != World ||
		!BindingId.IsValid() || !Sequence ||
		!Sequence->GetOutermost()->GetName().StartsWith(TEXT("/Game/Cinematics/IntroOptimized/")))
	{
		return false;
	}
	UMovieScene* MovieScene = Sequence->GetMovieScene();
	FMovieScenePossessable* Possessable = MovieScene ? MovieScene->FindPossessable(BindingId) : nullptr;
	// Child/component bindings keep their existing parent and relative binding context.
	if (!Possessable || Possessable->GetParent().IsValid() ||
		(Possessable->GetPossessedObjectClass() && !Target->IsA(Possessable->GetPossessedObjectClass())))
	{
		return false;
	}
	Sequence->Modify();
	MovieScene->Modify();
	Sequence->UnbindPossessableObjects(BindingId);
	Sequence->BindPossessableObject(BindingId, *Target, World);
	Sequence->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

AActor* AIntroSequenceDirector::SpawnEditorActorDirect(UWorld* World, TSubclassOf<AActor> ActorClass, FTransform Transform)
{
#if WITH_EDITOR
	if (!IsValid(World) || World->IsGameWorld() || !World->PersistentLevel || !ActorClass ||
		ActorClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
	{
		return nullptr;
	}
	FActorSpawnParameters Parameters;
	Parameters.OverrideLevel = World->PersistentLevel;
	Parameters.ObjectFlags = RF_Transactional;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<AActor>(ActorClass.Get(), Transform, Parameters);
#else
	return nullptr;
#endif
}

bool AIntroSequenceDirector::ArePlayersAndLevelsReady() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	TArray<FName> VisiblePackages;
	for (const ULevelStreaming* Streaming : World->GetStreamingLevels())
	{
		// Role-local decoration intentionally has no shared replication/visibility ack.
		if (!IsValid(Streaming) || Streaming->bClientOnlyVisible)
		{
			continue;
		}
		if (Streaming->ShouldBeLoaded() && !Streaming->IsLevelLoaded())
		{
			return false;
		}
		if (Streaming->ShouldBeVisible())
		{
			if (!Streaming->IsLevelVisible() || !Streaming->GetLoadedLevel())
			{
				return false;
			}
			VisiblePackages.Add(Streaming->GetLoadedLevel()->GetOutermost()->GetFName());
		}
	}
	const bool bStandalone = World->GetNetMode() == NM_Standalone;
	int32 PlayerCount = 0;
	int32 RealityCount = 0;
	int32 MirrorCount = 0;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!IsValid(PC) || !PC->HasClientLoadedCurrentWorld())
		{
			return false;
		}
		++PlayerCount;
		const AMSAPlayerState* State = PC->GetPlayerState<AMSAPlayerState>();
		if (!State)
		{
			return false;
		}
		RealityCount += State->GetPlayerWorld() == EPlayerWorld::Reality;
		MirrorCount += State->GetPlayerWorld() == EPlayerWorld::Mirror;
		if (const UNetConnection* Connection = PC->GetNetConnection())
		{
			for (FName Package : VisiblePackages)
			{
				if (!Connection->ClientVisibleLevelNames.Contains(Package))
				{
					return false;
				}
			}
		}
	}
	// Opening this map directly is a one-player cinematic preview, not a lobby session.
	return bStandalone ? PlayerCount == 1 : PlayerCount == 2 && RealityCount == 1 && MirrorCount == 1;
}

void AIntroSequenceDirector::PrepareLocalViews()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!IsValid(PC) || !PC->IsLocalController() || !PC->PlayerCameraManager)
		{
			continue;
		}
		if (LocalViews.ContainsByPredicate([PC](const FLocalViewState& State) { return State.Controller.Get() == PC; }))
		{
			continue;
		}
		FLocalViewState& State = LocalViews.AddDefaulted_GetRef();
		State.Controller = PC;
		State.Camera = PC->PlayerCameraManager;
		State.bAutoManageCamera = PC->bAutoManageActiveCameraTarget;
		State.bClientSimulatingCamera = PC->PlayerCameraManager->bClientSimulatingViewTarget;
		State.bWasCinematic = PC->bCinematicMode;
		State.bShowMouseCursor = PC->bShowMouseCursor;
		if (PC->GetHUD())
		{
			State.bShowHUD = PC->GetHUD()->bShowHUD;
		}
		PC->bAutoManageActiveCameraTarget = false;
		PC->PlayerCameraManager->bClientSimulatingViewTarget = true;
		PC->SetCinematicMode(true, true, true, true, true);
		PC->bShowMouseCursor = false;
		PC->PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
	}
}

void AIntroSequenceDirector::StartLocalPresentation()
{
	PrepareLocalViews();
	for (FLocalViewState& State : LocalViews)
	{
		APlayerController* PC = State.Controller.Get();
		if (!PC || State.bPresentationStarted)
		{
			continue;
		}
		State.bPresentationStarted = true;
		TArray<UUserWidget*> Widgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, Widgets, UUserWidget::StaticClass(), true);
		for (UUserWidget* Widget : Widgets)
		{
			if (!Widget || Widget->GetOwningPlayer() != PC)
			{
				continue;
			}
			const FString ClassPath = Widget->GetClass()->GetPathName();
			if (ClassPath.StartsWith(TEXT("/Game/UI/WBP_Loading.")) ||
				ClassPath.StartsWith(TEXT("/Game/UI/WBP_CharacterSelect.")) ||
				ClassPath.StartsWith(TEXT("/Game/UI/WBP_MainMenu.")))
			{
				Widget->RemoveFromParent();
			}
		}
		UWidgetBlueprintLibrary::SetInputMode_GameOnly(PC);
		PC->bShowMouseCursor = false;
		if (State.Camera.IsValid())
		{
			// Release our waiting fade once. Subsequent fade values belong to the sequence track.
			State.Camera->StopCameraFade();
		}
	}
}

void AIntroSequenceDirector::HoldLocalViewsBlack()
{
	for (const FLocalViewState& State : LocalViews)
	{
		if (State.Camera.IsValid())
		{
			State.Camera->SetManualCameraFade(1.f, FLinearColor::Black, false);
		}
	}
}

void AIntroSequenceDirector::ReleaseLocalViewTargets()
{
	for (const FLocalViewState& State : LocalViews)
	{
		APlayerController* PC = State.Controller.Get();
		if (!IsValid(PC) || !PC->GetWorld())
		{
			continue;
		}
		APawn* Pawn = PC->GetPawn();
		AActor* Target = IsValid(Pawn) && !Pawn->IsActorBeingDestroyed() && Pawn->GetWorld() == PC->GetWorld()
			? static_cast<AActor*>(Pawn) : static_cast<AActor*>(PC);
		if (APlayerCameraManager* Camera = PC->PlayerCameraManager)
		{
			// SetViewTarget returns early when the requested target is already pending,
			// even with a zero blend. Clear that entire pending reference before the cut.
			Camera->PendingViewTarget = FTViewTarget();
		}
		PC->SetViewTargetWithBlend(Target, 0.f);
	}
}

void AIntroSequenceDirector::RestoreLocalViews(bool bKeepBlack)
{
	// The controller survives seamless travel; never retain an intro camera/old level.
	ReleaseLocalViewTargets();
	for (const FLocalViewState& State : LocalViews)
	{
		if (APlayerController* PC = State.Controller.Get())
		{
			PC->SetCinematicMode(State.bWasCinematic, false, false, true, true);
			PC->bAutoManageActiveCameraTarget = State.bAutoManageCamera;
			PC->bShowMouseCursor = bKeepBlack ? false : State.bShowMouseCursor;
			if (PC->GetHUD())
			{
				PC->GetHUD()->bShowHUD = State.bShowHUD;
			}
		}
		if (State.Camera.IsValid())
		{
			State.Camera->bClientSimulatingViewTarget = State.bClientSimulatingCamera;
			if (bKeepBlack)
			{
				State.Camera->SetManualCameraFade(1.f, FLinearColor::Black, false);
			}
			else
			{
				State.Camera->StopCameraFade();
			}
		}
	}
	LocalViews.Reset();
}

void AIntroSequenceDirector::OnSequenceStarted()
{
	if (!bLocalPlaybackStarted && !bFailed)
	{
		bLocalPlaybackStarted = true;
		StartLocalPresentation();
	}
}

void AIntroSequenceDirector::OnSequenceFinished()
{
	HoldLocalViewsBlack();
	ReleaseLocalViewTargets();
	if (!HasAuthority() || !bPlaybackRequested || bTravelStarted || bStandalonePreviewComplete || bFailed)
	{
		return;
	}
	if (bIsMainIntroFlow)
	{
		CompleteMainIntro();
		return;
	}
	if (GetNetMode() == NM_Standalone)
	{
		APlayerController* PreviewController = GetWorld()->GetFirstPlayerController();
		const AMSAPlayerState* PreviewState = PreviewController
			? PreviewController->GetPlayerState<AMSAPlayerState>() : nullptr;
		if (PreviewState && PreviewState->GetPlayerWorld() == EPlayerWorld::Unassigned)
		{
			bStandalonePreviewComplete = true;
			UE_LOG(LogTemp, Log, TEXT("INTRO_PREVIEW_COMPLETE: unassigned standalone preview stays in the intro map; no gameplay travel."));
			return;
		}
	}
	bTravelStarted = true;
	if (!GetWorld()->ServerTravel(TEXT("/Game/MainLevel/Maps/MainLevel?PlaySpawnTour=1")))
	{
		FailIntro(TEXT("ServerTravel to MainLevel failed; intro remains black. Check map availability and network travel logs."));
	}
}

void AIntroSequenceDirector::FailIntro(const TCHAR* Reason)
{
	if (bFailed)
	{
		return;
	}
	bFailed = true;
	ForceNetUpdate();
	if (ULevelSequencePlayer* Player = GetSequencePlayer())
	{
		Player->Pause();
	}
	HoldLocalViewsBlack();
	CleanupMainIntro(true);
	UE_LOG(LogTemp, Error, TEXT("INTRO_FAILED [%s]: %s No automatic gameplay start; leave/rejoin the session after correcting the error."),
		*GetName(), Reason);
}

void AIntroSequenceDirector::OnRep_Failed()
{
	if (bFailed)
	{
		if (ULevelSequencePlayer* Player = GetSequencePlayer())
		{
			Player->Pause();
		}
		HoldLocalViewsBlack();
		CleanupMainIntro(true);
		UE_LOG(LogTemp, Error, TEXT("INTRO_FAILED: server stopped the intro; leave/rejoin after checking server logs."));
	}
}

void AIntroSequenceDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bDirectorEnabled || bMainIntroCompleted || bMainIntroCleanupDone)
	{
		return;
	}
	PrepareLocalViews();
	if (bIsMainIntroFlow)
	{
		ApplySceneOverrides();
		NotifyReadyClientsOfRequiredStreaming();
	}
	ULevelSequencePlayer* Player = GetSequencePlayer();
	if (Player && Player->IsPlaying() && !bLocalPlaybackStarted)
	{
		OnSequenceStarted();
	}
	if (bFailed)
	{
		HoldLocalViewsBlack();
		return;
	}
	if (bStandalonePreviewComplete)
	{
		HoldLocalViewsBlack();
		return;
	}
	if (bLocalPlaybackStarted)
	{
		StartLocalPresentation();
	}
	if (!HasAuthority() || bTravelStarted)
	{
		return;
	}
	const float SafeDelta = FMath::Max(0.f, DeltaSeconds);
	if (!bPlaybackRequested)
	{
		WaitingSeconds += SafeDelta;
		if (WaitingSeconds > FMath::Max(5.f, ReadinessTimeoutSeconds))
		{
			FailIntro(TEXT("Timed out waiting for both roles, loaded client worlds, visible streaming levels, or the sequence asset."));
			return;
		}
		if (!GetSequence() || !Player || !ArePlayersAndLevelsReady())
		{
			WarmupSeconds = 0.f;
			return;
		}
		WarmupSeconds += SafeDelta;
		if (WarmupSeconds < FMath::Max(0.f, ReadyWarmupSeconds))
		{
			return;
		}
		const double Duration = Player->GetDuration().AsSeconds();
		if (!FMath::IsFinite(Duration) || Duration <= 0.0)
		{
			FailIntro(TEXT("The intro sequence has no valid positive playback duration."));
			return;
		}
		PlaybackDeadline = static_cast<float>(Duration / FMath::Max(.01f, FMath::Abs(Player->GetPlayRate())))
			+ FMath::Max(5.f, PlaybackTimeoutPadding);
		bPlaybackRequested = true;
		Player->Play();
		UE_LOG(LogTemp, Log, TEXT("INTRO_STARTED: loaded-world/streaming barrier passed, duration %.2fs."), Duration);
	}
	else
	{
		PlaybackSeconds += SafeDelta;
		if (PlaybackSeconds > PlaybackDeadline)
		{
			FailIntro(TEXT("Sequence completion watchdog expired. Check playback, duration, and OnFinished before restarting the session."));
		}
	}
}

void AIntroSequenceDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CleanupMainIntro(false);
	if (ULevelSequencePlayer* Player = GetSequencePlayer())
	{
		Player->OnPlay.RemoveDynamic(this, &AIntroSequenceDirector::OnSequenceStarted);
		Player->OnFinished.RemoveDynamic(this, &AIntroSequenceDirector::OnSequenceFinished);
	}
	Super::EndPlay(EndPlayReason);
	RestoreLocalViews();
}

void AIntroSequenceDirector::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AIntroSequenceDirector, bFailed);
	DOREPLIFETIME(AIntroSequenceDirector, RequiredStreamingRestoreFlags);
	DOREPLIFETIME(AIntroSequenceDirector, bMainIntroCompleted);
}
