#include "OutroSequenceDirector.h"

#include "MSA/MSAPlayerState.h"
#include "MSA/Player/ArukielCharacter.h"
#include "MSA/Puzzle/FinalPuzzleController.h"
#include "MSA/Environment/FinalPortalView.h"
#include "MSA/Puzzle/FinalPuzzleInteractionComponent.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Compilation/MovieSceneCompiledDataManager.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieScene.h"
#include "ProfilingDebugging/CsvProfiler.h"

DEFINE_LOG_CATEGORY_STATIC(LogOutro, Log, All);

namespace
{
	const TCHAR* MainLevelPackage = TEXT("/Game/Maps/L_MainLevel");
	const TCHAR* RealityDecorPackage = TEXT("/Game/Maps/L_MainLevel_Decor_Reality");
	const TCHAR* MirrorDecorPackage = TEXT("/Game/Maps/L_MainLevel_Decor_Mirror");
	const FName RealityLightTag(TEXT("ArukielLamp.Reality"));
	const FName MirrorLightTag(TEXT("ArukielLamp.Mirror"));
	const FName RoomLampTag(TEXT("ArukielRoomLamp"));
	const FName FixtureLightTag(TEXT("ArukielFixtureLight"));
	constexpr double DefaultReunionTime = 9.6;

	FSoftObjectPath GetOutroSequencePath(bool bMirror)
	{
		return FSoftObjectPath(bMirror
			? TEXT("/Game/Cinematics/Outro/LS_Outro_Mirror.LS_Outro_Mirror")
			: TEXT("/Game/Cinematics/Outro/LS_Outro_Reality.LS_Outro_Reality"));
	}

	double GetSequenceMarkSeconds(const UMovieScene& Scene, const TCHAR* Label, double Fallback)
	{
		const int32 Mark = Scene.FindMarkedFrameByLabel(Label);
		return Mark == INDEX_NONE ? Fallback
			: Scene.GetTickResolution().AsSeconds(Scene.GetMarkedFrames()[Mark].FrameNumber);
	}

	bool FitsPortalOpening(const FFinalPortalLayout& Layout, const FVector& Local, const UCapsuleComponent& Capsule)
	{
		// The lower edge of the glass sits above the walkable floor. Keep the capsule
		// center in the aperture, with clearance for its width and headroom.
		return FMath::Abs(Local.Y) + Capsule.GetScaledCapsuleRadius() <= Layout.HalfWidth
			&& Local.Z >= -Layout.HalfHeight
			&& Local.Z + Capsule.GetScaledCapsuleHalfHeight() <= Layout.HalfHeight;
	}

	void ReleasePuzzleView(APawn& Pawn)
	{
		if (AArukielCharacter* Player = Cast<AArukielCharacter>(&Pawn))
		{
			Player->ReleaseFinalPuzzleInput();
			return;
		}
		if (UFinalPuzzleInteractionComponent* Interaction = Pawn.FindComponentByClass<UFinalPuzzleInteractionComponent>())
		{
			if (Interaction->IsViewingLens())
			{
				Interaction->EndLensView();
			}
			if (Interaction->IsViewingBoard())
			{
				Interaction->EndBoardView();
			}
			Interaction->SetLightInput(false);
		}
	}
}

bool UOutroSequenceDirector::TryPlay(FSimpleDelegate OnFinished, const FSoftObjectPath& BadEndingPath,
	AFinalPuzzleController* HiddenEndingPuzzle)
{
	if (IsValid(SequenceActor) || bWaitingForSequence)
	{
		return true;
	}

	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) != MainLevelPackage)
	{
		return false;
	}
	UGameInstance* Instance = World->GetGameInstance();
	APlayerController* Controller = Instance ? Instance->GetFirstLocalPlayerController(World) : nullptr;
	if (!Controller || Controller->GetWorld() != World || !Controller->GetPawn() || !Controller->PlayerCameraManager)
	{
		return false;
	}
	const AMSAPlayerState* State = Controller->GetPlayerState<AMSAPlayerState>();
	if (!State || State->GetPlayerWorld() == EPlayerWorld::Unassigned)
	{
		return false;
	}

	bMirror = State->GetPlayerWorld() == EPlayerWorld::Mirror;
	bBadEnding = !BadEndingPath.IsNull();
	BadEndingPuzzle = HiddenEndingPuzzle;
	if (bBadEnding && bMirror)
	{
		LoadRealityDecor();
	}
	RequestOutroSequence(bBadEnding ? BadEndingPath : GetOutroSequencePath(bMirror));
	ClearScreen = MoveTemp(OnFinished);
	if (PreparedSequence)
	{
		if (StartOutro(*Controller))
		{
			return true;
		}
	}
	else if (OutroSequenceLoad.IsValid())
	{
		bWaitingForSequence = true;
		HoldLocalView(*Controller);
		// Keep the last gameplay frame covered while the selected outro loads.
		Controller->PlayerCameraManager->SetManualCameraFade(1.f,
			bBadEnding ? FLinearColor::Black : FLinearColor::White, false);
		return true;
	}
	if (bBadEnding)
	{
		RestoreRoomPresentation();
		BadEndingPuzzle.Reset();
	}
	else if (PortalTraveler.Get() == Controller->GetPawn())
	{
		KeepRealityPresentation(true);
	}
	ClearScreen.Unbind();
	return false;
}

void UOutroSequenceDirector::RequestOutroSequence(const FSoftObjectPath& Path)
{
	if (OutroSequencePath == Path)
	{
		return;
	}
	if (OutroSequenceLoad.IsValid())
	{
		OutroSequenceLoad->CancelHandle();
	}
	OutroSequencePath = Path;
	PreparedSequence = nullptr;
	OutroSequenceLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
		FStreamableDelegate::CreateUObject(this, &UOutroSequenceDirector::OnOutroSequenceLoaded, Path));
}

void UOutroSequenceDirector::OnOutroSequenceLoaded(FSoftObjectPath Path)
{
	CSV_SCOPED_TIMING_STAT_EXCLUSIVE(PortalOutroPreload);
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || OutroSequencePath != Path)
	{
		return;
	}
	PreparedSequence = Cast<ULevelSequence>(Path.ResolveObject());
	OutroSequenceLoad.Reset();
	if (PreparedSequence)
	{
#if WITH_EDITOR
		const auto NetworkMask = World->GetNetMode() == NM_Client
			? EMovieSceneServerClientMask::Client : EMovieSceneServerClientMask::All;
		UMovieSceneCompiledDataManager* Manager = UMovieSceneCompiledDataManager::GetPrecompiledData(NetworkMask);
#else
		UMovieSceneCompiledDataManager* Manager = UMovieSceneCompiledDataManager::GetPrecompiledData();
#endif
		if (Manager->IsDirty(PreparedSequence))
		{
			Manager->Compile(PreparedSequence);
		}
		UE_LOG(LogOutro, Display, TEXT("OUTRO_PREPARED sequence=%s"), *PreparedSequence->GetName());
	}
	else
	{
		UE_LOG(LogOutro, Warning, TEXT("Could not preload outro sequence %s."), *Path.ToString());
	}
	if (bWaitingForSequence)
	{
		bWaitingForSequence = false;
		APlayerController* Controller = LocalController.Get();
		if (!Controller || !StartOutro(*Controller))
		{
			FinishPlayback(true, false);
		}
	}
}

bool UOutroSequenceDirector::StartOutro(APlayerController& Controller)
{
	CSV_SCOPED_TIMING_STAT_EXCLUSIVE(PortalOutroStart);
	ULevelSequence* Sequence = PreparedSequence;
	if (!Sequence)
	{
		return false;
	}

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bPauseAtEnd = true;
	ALevelSequenceActor* Actor = nullptr;
	ULevelSequencePlayer* Player = ULevelSequencePlayer::CreateLevelSequencePlayer(&Controller, Sequence, Settings, Actor);
	const UMovieScene* Scene = Sequence->GetMovieScene();
	ReunionTime = !bBadEnding && Scene
		? GetSequenceMarkSeconds(*Scene, TEXT("Reality reunion"), DefaultReunionTime)
		: DefaultReunionTime;
	if (!Player || !Actor || Player->GetEndTime().AsSeconds() <=
		(bBadEnding ? Player->GetStartTime().AsSeconds() : ReunionTime))
	{
		if (Actor)
		{
			Actor->Destroy();
		}
		UE_LOG(LogOutro, Warning, TEXT("Invalid playback range in %s."), *Sequence->GetName());
		return false;
	}
	Actor->SetReplicatePlayback(false);
	Player->SetCompletionModeOverride(EMovieSceneCompletionModeOverride::ForceRestoreState);
	SequenceActor = Actor;
	bPlaybackEnded = false;
	bPlaybackCompleted = false;
	if (!LocalController.IsValid())
	{
		HoldLocalView(Controller);
	}
	if (bMirror)
	{
		LoadRealityDecor();
		if (bBadEnding)
		{
			SwitchToRealityLighting(true);
		}
	}
	if (AFinalPuzzleController* Puzzle = BadEndingPuzzle.Get(); bBadEnding && Puzzle)
	{
		if (UFinalPortalView* Glass = GetWorld()->GetSubsystem<UFinalPortalView>())
		{
			Glass->ShowHiddenEndingGlass(*Puzzle);
		}
	}

	Player->OnFinished.AddUniqueDynamic(this, &UOutroSequenceDirector::HandleFinished);
	Player->OnStop.AddUniqueDynamic(this, &UOutroSequenceDirector::HandleStopped);
	if (!bBadEnding)
	{
		CSV_SCOPED_TIMING_STAT_EXCLUSIVE(PortalOutroFirstEvaluation);
		Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(static_cast<float>(ReunionTime), EUpdatePositionMethod::Jump));
	}
	UE_LOG(LogOutro, Display, TEXT("OUTRO_STARTED role=%s sequence=%s hidden=%d"),
		bMirror ? TEXT("Mirror") : TEXT("Reality"), *Sequence->GetName(), bBadEnding);
	Player->Play();
	return true;
}

bool UOutroSequenceDirector::OpenFinalPortal(AFinalPuzzleController& Puzzle)
{
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || Puzzle.GetWorld() != World || !Puzzle.IsPuzzleSolved()
		|| UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) != MainLevelPackage
		|| !FFinalPortalLayout::Resolve(Puzzle, PortalLayout))
	{
		return false;
	}
	OpenPortalPuzzle = &Puzzle;
	if (UGameInstance* Instance = World->GetGameInstance())
	{
		if (APlayerController* Controller = Instance->GetFirstLocalPlayerController(World))
		{
			if (const AMSAPlayerState* State = Controller->GetPlayerState<AMSAPlayerState>();
				State && State->GetPlayerWorld() != EPlayerWorld::Unassigned)
			{
				const bool bForMirror = State->GetPlayerWorld() == EPlayerWorld::Mirror;
				RequestOutroSequence(GetOutroSequencePath(bForMirror));
				if (bForMirror)
				{
					LoadRealityDecor(false);
				}
			}
			if (APawn* Pawn = Controller->GetPawn())
			{
				ReleasePuzzleView(*Pawn);
			}
		}
	}
	UE_LOG(LogOutro, Display, TEXT("OUTRO_PORTAL_OPEN"));
	return true;
}

void UOutroSequenceDirector::TickPortalTraversal(AFinalPuzzleController& Puzzle)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Controller = It->Get();
		const AMSAPlayerState* State = Controller ? Controller->GetPlayerState<AMSAPlayerState>() : nullptr;
		ACharacter* Character = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
		if (!State || State->GetPlayerWorld() != EPlayerWorld::Mirror || !Character)
		{
			continue;
		}

		UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
		const FVector Current = Character->GetActorLocation();
		const FVector Local = PortalLayout.Mirror.InverseTransformPositionNoScale(Current);
		const double BypassDistance = 2.0 * Capsule->GetScaledCapsuleRadius() + 30.0;
		SetPortalCollisionBypass(FMath::Abs(Local.X) <= BypassDistance && FitsPortalOpening(PortalLayout, Local, *Capsule)
			? Capsule : nullptr);

		if (ApproachingCharacter.Get() != Character)
		{
			ApproachingCharacter = Character;
			LastPortalPosition = Current;
		}
		if (Puzzle.HasAuthority())
		{
			CrossPortal(Puzzle, *Controller, *Character, LastPortalPosition, Current);
		}
		LastPortalPosition = Character->GetActorLocation();
		return;
	}
	SetPortalCollisionBypass(nullptr);
	ApproachingCharacter.Reset();
}

bool UOutroSequenceDirector::CrossPortal(AFinalPuzzleController& Puzzle, APlayerController& Controller,
	ACharacter& Character, const FVector& Previous, const FVector& Current)
{
	const FTransform& Entry = PortalLayout.Mirror;
	const FTransform& Exit = PortalLayout.Reality;
	const FVector LocalPrevious = Entry.InverseTransformPositionNoScale(Previous);
	const FVector LocalCurrent = Entry.InverseTransformPositionNoScale(Current);
	const UCapsuleComponent& Capsule = *Character.GetCapsuleComponent();
	const double Radius = Capsule.GetScaledCapsuleRadius();
	// Contact occurs when the front of the moving capsule reaches the entry plane.
	const double PreviousFront = LocalPrevious.X - Radius;
	const double CurrentFront = LocalCurrent.X - Radius;
	if (PreviousFront <= 0.0 || CurrentFront > 0.0)
	{
		return false;
	}
	const double Fraction = PreviousFront / (PreviousFront - CurrentFront);
	if (!FitsPortalOpening(PortalLayout, FMath::Lerp(LocalPrevious, LocalCurrent, Fraction), Capsule))
	{
		return false;
	}

	FVector Landing = FFinalPortalLayout::TransformPosition(Entry, Exit, Current);
	const FVector ExitNormal = Exit.GetUnitAxis(EAxis::X);
	const double ExitDistance = FVector::DotProduct(Landing - Exit.GetLocation(), ExitNormal);
	const double Clearance = Radius + 3.0;
	Landing += ExitNormal * FMath::Max(Clearance - ExitDistance, 0.0);
	Landing.Z += 0.5;
	const FRotator Body = FFinalPortalLayout::TransformRotation(Entry, Exit, Character.GetActorQuat()).Rotator();
	const FRotator Aim = FFinalPortalLayout::TransformRotation(Entry, Exit, Controller.GetControlRotation().Quaternion()).Rotator();
	UCharacterMovementComponent& Movement = *Character.GetCharacterMovement();
	const FVector Velocity = FFinalPortalLayout::TransformVector(Entry, Exit, Movement.Velocity);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(FinalPortalExit), false, &Character);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, Capsule.GetScaledCapsuleHalfHeight());
	const FCollisionResponseParams Response(Capsule.GetCollisionResponseToChannels());
	if (GetWorld()->OverlapBlockingTestByChannel(Landing, Body.Quaternion(), Capsule.GetCollisionObjectType(), Shape, Query, Response)
		|| !Character.TeleportTo(Landing, Body))
	{
		Character.TeleportTo(Previous, Character.GetActorRotation(), false, true);
		Movement.Velocity = FVector::VectorPlaneProject(Movement.Velocity, Entry.GetUnitAxis(EAxis::X));
		if (!Controller.IsLocalController())
		{
			Controller.ClientSetLocation(Character.GetActorLocation(), Controller.GetControlRotation());
		}
		UE_LOG(LogOutro, Verbose, TEXT("OUTRO_PORTAL_BLOCKED pawn=%s"), *Character.GetName());
		return false;
	}

	Movement.Velocity = Velocity;
	Controller.SetControlRotation(Aim);
	if (!Controller.IsLocalController())
	{
		Controller.ClientSetLocation(Character.GetActorLocation(), Aim);
	}
	Character.ForceNetUpdate();
	CSV_EVENT_GLOBAL(TEXT("FinalPortalCrossed"));
	UE_LOG(LogOutro, Display, TEXT("OUTRO_PORTAL_CROSSED role=Mirror pawn=%s position=%s speed=%.1f"),
		*Character.GetName(), *Character.GetActorLocation().ToCompactString(), Velocity.Size());
	Puzzle.RecordFinalPortalTraveler(Character);
	return true;
}

void UOutroSequenceDirector::SetPortalCollisionBypass(UCapsuleComponent* Capsule)
{
	if (BypassingCapsule.Get() == Capsule)
	{
		return;
	}
	UStaticMeshComponent* MirrorMesh = PortalLayout.MirrorMesh;
	if (IsValid(MirrorMesh))
	{
		if (UCapsuleComponent* Previous = BypassingCapsule.Get())
		{
			Previous->IgnoreComponentWhenMoving(MirrorMesh, false);
		}
		if (Capsule && !Capsule->GetMoveIgnoreComponents().Contains(MirrorMesh))
		{
			Capsule->IgnoreComponentWhenMoving(MirrorMesh, true);
			BypassingCapsule = Capsule;
			return;
		}
	}
	BypassingCapsule.Reset();
}

void UOutroSequenceDirector::OnPortalTravelerArrived(APawn& Pawn)
{
	SetPortalCollisionBypass(nullptr);
	OpenPortalPuzzle.Reset();
	ApproachingCharacter.Reset();
	UWorld* World = GetWorld();
	UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	APlayerController* Controller = Instance ? Instance->GetFirstLocalPlayerController(World) : nullptr;
	if (!Controller || Controller->GetPawn() != &Pawn || World->bIsTearingDown)
	{
		return;
	}
	PortalTraveler = &Pawn;
	if (!IsValid(SequenceActor))
	{
		KeepRealityPresentation();
	}
}

void UOutroSequenceDirector::HoldLocalView(APlayerController& Controller)
{
	APawn* Pawn = Controller.GetPawn();
	ReleasePuzzleView(*Pawn);

	LocalController = &Controller;
	LocalPawn = Pawn;
	bRestoreControllerInput = Controller.InputEnabled();
	bRestorePawnInput = Pawn->InputEnabled();
	bAutoManageViewTarget = Controller.bAutoManageActiveCameraTarget;
	bClientSimulatingViewTarget = Controller.PlayerCameraManager->bClientSimulatingViewTarget;
	bShowMouseCursor = Controller.bShowMouseCursor;
	Controller.bAutoManageActiveCameraTarget = false;
	Controller.PlayerCameraManager->bClientSimulatingViewTarget = true;
	Controller.PlayerCameraManager->PendingViewTarget = FTViewTarget();
	Controller.SetViewTarget(Pawn);
	Controller.FlushPressedKeys();
	Controller.SetIgnoreMoveInput(true);
	Controller.SetIgnoreLookInput(true);
	Controller.DisableInput(&Controller);
	Pawn->DisableInput(&Controller);
	Controller.SetShowMouseCursor(false);

	// Actor visibility is replicated. Hide the live wizards only in this player's render view.
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* LivePawn = *It;
		if (LivePawn->GetPlayerState() && !Controller.HiddenActors.Contains(LivePawn))
		{
			HiddenPawns.Add(LivePawn);
			Controller.HiddenActors.Add(LivePawn);
		}
	}
	if (AHUD* HUD = Controller.GetHUD(); HUD && HUD->bShowHUD)
	{
		HiddenHUD = HUD;
		HUD->bShowHUD = false;
	}
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&Controller, Widgets, UUserWidget::StaticClass(), true);
	for (UUserWidget* Widget : Widgets)
	{
		if (Widget && (!Widget->GetOwningPlayer() || Widget->GetOwningPlayer() == &Controller) && Widget->IsVisible())
		{
			HiddenWidgets.Add(Widget, Widget->GetVisibility());
			Widget->SetVisibility(ESlateVisibility::Hidden);
		}
	}
}

void UOutroSequenceDirector::LoadRealityDecor(bool bMakeVisible)
{
	CSV_SCOPED_TIMING_STAT_EXCLUSIVE(PortalOutroDecor);
	if (ULevelStreamingDynamic* Decor = RealityDecor.Get())
	{
		if (bMakeVisible)
		{
			Decor->SetShouldBeVisible(true);
		}
		return;
	}
	if (bRealityDecorAlreadyVisible)
	{
		return;
	}
	UWorld* World = GetWorld();
	for (const ULevelStreaming* Level : World->GetStreamingLevels())
	{
		if (Level && Level->IsLevelVisible() && (Level->PackageNameToLoad == FName(RealityDecorPackage) ||
			UWorld::RemovePIEPrefix(Level->GetWorldAssetPackageName()) == RealityDecorPackage))
		{
			bRealityDecorAlreadyVisible = true;
			return;
		}
	}

	ULevelStreamingDynamic::FLoadLevelInstanceParams Params(World, RealityDecorPackage, FTransform::Identity);
	Params.OptionalLevelStreamingClass = UOutroLocalStreamingLevel::StaticClass();
	Params.bInitiallyVisible = bMakeVisible;
	Params.LevelStreamingCreatedCallback = [](ULevelStreaming* Level) { Level->bClientOnlyVisible = true; };
	bool bRequested = false;
	RealityDecor = ULevelStreamingDynamic::LoadLevelInstance(Params, bRequested);
	if (!bRequested)
	{
		UE_LOG(LogOutro, Warning, TEXT("Could not preload Reality decor for the reunion."));
	}
}

void UOutroSequenceDirector::SwitchToRealityLighting(bool bKeepMirrorLights)
{
	CSV_SCOPED_TIMING_STAT_EXCLUSIVE(PortalOutroRoomLighting);
	bRealityLightingActive = true;
	for (AActor* Actor : GetWorld()->PersistentLevel->Actors)
	{
		if (!IsValid(Actor) || Actor->GetIsReplicated() || !Actor->ActorHasTag(RoomLampTag))
		{
			continue;
		}
		const bool bRealityLight = Actor->ActorHasTag(RealityLightTag);
		if (!bRealityLight && (bKeepMirrorLights || !Actor->ActorHasTag(MirrorLightTag)))
		{
			continue;
		}
		const TInlineComponentArray<ULightComponent*> Lights(Actor);
		for (ULightComponent* Light : Lights)
		{
			if (Light->ComponentHasTag(FixtureLightTag) && Light->IsVisible() != bRealityLight)
			{
				SavedLightVisibility.Add(Light, Light->IsVisible());
				Light->SetVisibility(bRealityLight, false);
			}
		}
	}
	const ULevelStreamingDynamic* Decor = RealityDecor.Get();
	UE_LOG(LogOutro, Display, TEXT("OUTRO_REUNION role=Mirror fixture_changes=%d decor_ready=%d"),
		SavedLightVisibility.Num(), bRealityDecorAlreadyVisible || (Decor && Decor->IsLevelVisible()));
}

void UOutroSequenceDirector::KeepRealityPresentation(bool bReleaseMirrorDecor)
{
	LoadRealityDecor();
	if (!bRealityLightingActive)
	{
		SwitchToRealityLighting();
	}
	const FName Source(MirrorDecorPackage);
	for (ULevelStreaming* Level : GetWorld()->GetStreamingLevels())
	{
		if (Level && Level->bClientOnlyVisible && Level->PackageNameToLoad == Source)
		{
			Level->SetShouldBeVisible(false);
			// Unloading a streamed level can trigger a full collection the next frame.
			// Hide the old room now and release its package once the outro has finished.
			if (bReleaseMirrorDecor)
			{
				CSV_EVENT_GLOBAL(TEXT("FinalPortalReleaseMirrorDecor"));
				Level->SetShouldBeLoaded(false);
				Level->SetIsRequestingUnloadAndRemoval(true);
			}
		}
	}
}

void UOutroSequenceDirector::RestoreRoomPresentation()
{
	if (ULevelStreamingDynamic* Decor = RealityDecor.Get())
	{
		Decor->SetShouldBeVisible(false);
		Decor->SetShouldBeLoaded(false);
		Decor->SetIsRequestingUnloadAndRemoval(true);
	}
	RealityDecor.Reset();
	bRealityDecorAlreadyVisible = false;
	for (const auto& Entry : SavedLightVisibility)
	{
		if (ULightComponent* Light = Entry.Key.Get())
		{
			Light->SetVisibility(Entry.Value, false);
		}
	}
	SavedLightVisibility.Reset();
	bRealityLightingActive = false;
}

bool UOutroSequenceDirector::IsTickable() const
{
	return SequenceActor != nullptr || OpenPortalPuzzle.IsValid() || BypassingCapsule.IsValid();
}

void UOutroSequenceDirector::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (AFinalPuzzleController* Puzzle = OpenPortalPuzzle.Get(); Puzzle && Puzzle->IsFinalPortalOpen() && !GetWorld()->bIsTearingDown)
	{
		TickPortalTraversal(*Puzzle);
	}
	else
	{
		SetPortalCollisionBypass(nullptr);
	}
	if (!SequenceActor)
	{
		return;
	}
	if (!LocalController.IsValid() || GetWorld()->bIsTearingDown)
	{
		FinishPlayback(false, false);
		return;
	}
	if (bPlaybackEnded || !IsValid(SequenceActor))
	{
		FinishPlayback(true, bPlaybackCompleted);
		return;
	}
	if (bMirror && !bBadEnding && !bRealityLightingActive)
	{
		const ULevelSequencePlayer* Player = SequenceActor->GetSequencePlayer();
		if (Player && Player->GetCurrentTime().AsSeconds() >= ReunionTime)
		{
			SwitchToRealityLighting();
		}
	}
}

TStatId UOutroSequenceDirector::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UOutroSequenceDirector, STATGROUP_Tickables);
}

void UOutroSequenceDirector::HandleFinished()
{
	bPlaybackEnded = true;
	bPlaybackCompleted = true;
}

void UOutroSequenceDirector::HandleStopped()
{
	// Restore the view only after the player has returned from its stop/finish evaluation.
	bPlaybackEnded = true;
}

void UOutroSequenceDirector::FinishPlayback(bool bShowClear, bool bCompleted)
{
	ALevelSequenceActor* Actor = SequenceActor;
	SequenceActor = nullptr;
	PreparedSequence = nullptr;
	bWaitingForSequence = false;
	if (bBadEnding)
	{
		if (UFinalPortalView* Glass = GetWorld()->GetSubsystem<UFinalPortalView>())
		{
			Glass->RestoreHiddenEndingGlass();
		}
		BadEndingPuzzle.Reset();
	}
	if (IsValid(Actor))
	{
		if (ULevelSequencePlayer* Player = Actor->GetSequencePlayer())
		{
			Player->OnFinished.RemoveDynamic(this, &UOutroSequenceDirector::HandleFinished);
			Player->OnStop.RemoveDynamic(this, &UOutroSequenceDirector::HandleStopped);
			Player->Stop();
		}
		Actor->Destroy();
	}
	if (bShowClear && !bBadEnding && PortalTraveler.IsValid() && PortalTraveler == LocalPawn)
	{
		KeepRealityPresentation(true);
	}
	else
	{
		RestoreRoomPresentation();
	}

	if (APlayerController* Controller = LocalController.Get())
	{
		for (const TWeakObjectPtr<APawn>& Pawn : HiddenPawns)
		{
			if (Pawn.IsValid())
			{
				Controller->HiddenActors.Remove(Pawn.Get());
			}
		}
		APlayerCameraManager* Camera = Controller->PlayerCameraManager;
		if (Camera)
		{
			Camera->PendingViewTarget = FTViewTarget();
		}
		APawn* Pawn = Controller->GetPawn();
		Controller->SetViewTarget(Pawn ? static_cast<AActor*>(Pawn) : Controller);
		Controller->bAutoManageActiveCameraTarget = bAutoManageViewTarget;
		if (Camera)
		{
			Camera->bClientSimulatingViewTarget = bClientSimulatingViewTarget;
			if (bCompleted)
			{
				Camera->StartCameraFade(1.f, 0.f, 1.f, FLinearColor::Black, false, false);
			}
			else
			{
				Camera->StopCameraFade();
			}
		}
		Controller->FlushPressedKeys();
		Controller->SetIgnoreMoveInput(false);
		Controller->SetIgnoreLookInput(false);
		Controller->SetShowMouseCursor(bShowMouseCursor);
		if (bRestoreControllerInput)
		{
			Controller->EnableInput(Controller);
		}
		if (bRestorePawnInput && Pawn && LocalPawn.Get() == Pawn)
		{
			Pawn->EnableInput(Controller);
		}
	}
	if (AHUD* HUD = HiddenHUD.Get())
	{
		HUD->bShowHUD = true;
	}
	for (const auto& Entry : HiddenWidgets)
	{
		if (UUserWidget* Widget = Entry.Key.Get())
		{
			Widget->SetVisibility(Entry.Value);
		}
	}
	LocalController.Reset();
	LocalPawn.Reset();
	HiddenHUD.Reset();
	HiddenPawns.Reset();
	HiddenWidgets.Reset();

	FSimpleDelegate Completion = MoveTemp(ClearScreen);
	if (bShowClear && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		UE_LOG(LogOutro, Display, TEXT("OUTRO_ENDED role=%s completed=%d"), bMirror ? TEXT("Mirror") : TEXT("Reality"), bCompleted);
		Completion.ExecuteIfBound();
	}
}

void UOutroSequenceDirector::Deinitialize()
{
	SetPortalCollisionBypass(nullptr);
	OpenPortalPuzzle.Reset();
	if (OutroSequenceLoad.IsValid())
	{
		OutroSequenceLoad->CancelHandle();
		OutroSequenceLoad.Reset();
	}
	FinishPlayback(false, false);
	Super::Deinitialize();
}
