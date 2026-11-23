#include "PostClearDuelSubsystem.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "MSA/MSAPlayerController.h"
#include "MSA/MSAPlayerState.h"
#include "MSA/Player/ArukielCharacter.h"
#include "MSA/Puzzle/FinalPuzzleController.h"
#include "PostClearDuelComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogPostClearRound, Log, All);

namespace
{
	constexpr float ClearBannerTime = 2.25f;
	constexpr float CountdownTime = 3.f;
	const TCHAR* MainLevel = TEXT("/Game/Maps/L_MainLevel");

	bool FindFloorSpot(AArukielCharacter& Player, const FVector2D& Point,
		const FCollisionQueryParams& Query, FVector& Spot)
	{
		UWorld* World = Player.GetWorld();
		UCapsuleComponent* Capsule = Player.GetCapsuleComponent();
		FHitResult Floor;
		if (!World->LineTraceSingleByObjectType(Floor, FVector(Point, 250.f), FVector(Point, -180.f),
			FCollisionObjectQueryParams(ECC_WorldStatic), Query) || Floor.ImpactNormal.Z < .65f ||
			Floor.ImpactPoint.Z > 75.f)
		{
			return false;
		}

		Spot = Floor.ImpactPoint + FVector(0.f, 0.f, Capsule->GetScaledCapsuleHalfHeight() + 3.f);
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),
			Capsule->GetScaledCapsuleHalfHeight());
		return !World->OverlapBlockingTestByChannel(Spot, FQuat::Identity, Capsule->GetCollisionObjectType(),
			Shape, Query, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
	}

	void FaceOpponent(AArukielCharacter& Player, const FVector& Location, const FVector& Opponent)
	{
		const FRotator Rotation(0.f, (Opponent - Location).Rotation().Yaw, 0.f);
		Player.GetCharacterMovement()->StopMovementImmediately();
		Player.TeleportTo(Location, Rotation, false, true);
		if (APlayerController* Controller = Cast<APlayerController>(Player.GetController()))
		{
			Controller->SetControlRotation(Rotation);
			Controller->ClientSetRotation(Rotation, true);
		}
		Player.ForceNetUpdate();
	}

	bool PlaceInRealityLab(AArukielCharacter& Reality, AArukielCharacter& Mirror)
	{
		// The center aisle has room to approach and circle without crossing the closed portal.
		const FVector2D AisleCenters[] = {{1800.f, -1100.f}, {1800.f, -1240.f}, {1800.f, -980.f}};
		const FVector2D Separation(290.f, 0.f);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(PostClearArenaFloor), false);
		Query.AddIgnoredActor(&Reality);
		Query.AddIgnoredActor(&Mirror);
		for (const FVector2D& Center : AisleCenters)
		{
			FVector First;
			FVector Second;
			if (FindFloorSpot(Reality, Center + Separation, Query, First) &&
				FindFloorSpot(Mirror, Center - Separation, Query, Second))
			{
				FaceOpponent(Reality, First, Second);
				FaceOpponent(Mirror, Second, First);
				return true;
			}
		}
		return false;
	}
}

void UPostClearDuelSubsystem::AcknowledgeEnding(AMSAPlayerController& Controller, AFinalPuzzleController& Puzzle)
{
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || World->GetNetMode() == NM_Client || bPreparing || bDuelStarted ||
		!Controller.HasAuthority() || Controller.GetWorld() != World || Puzzle.GetWorld() != World ||
		UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) != MainLevel || !Puzzle.IsPuzzleSolved() ||
		(ClearedPuzzle.IsValid() && ClearedPuzzle.Get() != &Puzzle) || !IsValid(Controller.GetPawn()))
	{
		return;
	}

	ClearedPuzzle = &Puzzle;
	ReadyPlayers.Add(&Controller);
	AMSAPlayerController* Reality = nullptr;
	AMSAPlayerController* Mirror = nullptr;
	if (FindReadyPlayers(Reality, Mirror))
	{
		bPreparing = true;
		World->GetTimerManager().SetTimer(PreparationTimer, this, &UPostClearDuelSubsystem::BeginCountdown,
			ClearBannerTime, false);
	}
}

bool UPostClearDuelSubsystem::FindReadyPlayers(AMSAPlayerController*& Reality, AMSAPlayerController*& Mirror) const
{
	const AFinalPuzzleController* Puzzle = ClearedPuzzle.Get();
	const UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || !Puzzle || !Puzzle->IsPuzzleSolved())
	{
		return false;
	}

	for (const TWeakObjectPtr<AMSAPlayerController>& Ready : ReadyPlayers)
	{
		AMSAPlayerController* Controller = Ready.Get();
		const AArukielCharacter* Pawn = Controller ? Cast<AArukielCharacter>(Controller->GetPawn()) : nullptr;
		const AMSAPlayerState* State = Controller ? Controller->GetPlayerState<AMSAPlayerState>() : nullptr;
		if (!IsValid(Pawn) || !State || Pawn->GetWorld() != World || Pawn->GetController() != Controller)
		{
			continue;
		}
		if (State->GetPlayerWorld() == EPlayerWorld::Reality)
		{
			Reality = Controller;
		}
		else if (State->GetPlayerWorld() == EPlayerWorld::Mirror && Puzzle->HasPawnTraversedFinalPortal(Pawn))
		{
			Mirror = Controller;
		}
	}
	return Reality && Mirror;
}

void UPostClearDuelSubsystem::BeginCountdown()
{
	AMSAPlayerController* Reality = nullptr;
	AMSAPlayerController* Mirror = nullptr;
	if (!FindReadyPlayers(Reality, Mirror))
	{
		ResetPreparation();
		return;
	}

	AArukielCharacter* First = CastChecked<AArukielCharacter>(Reality->GetPawn());
	AArukielCharacter* Second = CastChecked<AArukielCharacter>(Mirror->GetPawn());
	First->ReleaseFinalPuzzleInput();
	Second->ReleaseFinalPuzzleInput();
	const bool bPlacedInAisle = PlaceInRealityLab(*First, *Second);
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const double ServerNow = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const float EndTime = static_cast<float>(ServerNow + CountdownTime);
	if (!First->PostClearDuel->PrepareDuel(Second, EndTime) ||
		!Second->PostClearDuel->PrepareDuel(First, EndTime))
	{
		ResetPreparation();
		return;
	}
	Reality->ClientShowPostClearDuel();
	Mirror->ClientShowPostClearDuel();
	UE_LOG(LogPostClearRound, Display, TEXT("POST_CLEAR_DUEL_COUNTDOWN aisle=%d"), bPlacedInAisle);
	GetWorld()->GetTimerManager().SetTimer(PreparationTimer, this, &UPostClearDuelSubsystem::BeginDuel,
		CountdownTime, false);
}

void UPostClearDuelSubsystem::BeginDuel()
{
	AMSAPlayerController* Reality = nullptr;
	AMSAPlayerController* Mirror = nullptr;
	if (!FindReadyPlayers(Reality, Mirror))
	{
		ResetPreparation();
		return;
	}

	AArukielCharacter* First = CastChecked<AArukielCharacter>(Reality->GetPawn());
	AArukielCharacter* Second = CastChecked<AArukielCharacter>(Mirror->GetPawn());
	if (First->PostClearDuel->GetRival() != Second || Second->PostClearDuel->GetRival() != First ||
		First->PostClearDuel->GetPhase() != EPostClearDuelPhase::Countdown ||
		Second->PostClearDuel->GetPhase() != EPostClearDuelPhase::Countdown)
	{
		ResetPreparation();
		return;
	}

	bDuelStarted = true;
	bPreparing = false;
	First->PostClearDuel->StartDuel();
	Second->PostClearDuel->StartDuel();
	UE_LOG(LogPostClearRound, Display, TEXT("POST_CLEAR_DUEL_START"));
}

void UPostClearDuelSubsystem::ResetPreparation()
{
	for (const TWeakObjectPtr<AMSAPlayerController>& Ready : ReadyPlayers)
	{
		if (AMSAPlayerController* Controller = Ready.Get())
		{
			if (AArukielCharacter* Pawn = Cast<AArukielCharacter>(Controller->GetPawn());
				Pawn && Pawn->PostClearDuel->GetPhase() == EPostClearDuelPhase::Countdown)
			{
				Pawn->PostClearDuel->CancelDuel();
			}
		}
	}
	ReadyPlayers.Reset();
	ClearedPuzzle.Reset();
	bPreparing = false;
}

void UPostClearDuelSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PreparationTimer);
	}
	Super::Deinitialize();
}
