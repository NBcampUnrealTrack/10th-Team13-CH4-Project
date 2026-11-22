#include "ReflectionPuzzleGate.h"

#include "Engine/World.h"
#include "LightMirror.h"
#include "MSA/MSAPlayerController.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr double AimToleranceDegrees = 1.5;
	const FName OpticalTargetTag(TEXT("M4.OpticalBeamTarget"));
}

AReflectionPuzzleGate::AReflectionPuzzleGate()
{
	bReplicates = true;
	bAlwaysRelevant = true;
}

void AReflectionPuzzleGate::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AReflectionPuzzleGate, bIsOpen);
}

void AReflectionPuzzleGate::EvaluateHit(const FHitResult& Hit, TConstArrayView<const AActor*> PathMirrors)
{
	const AActor* HitActor = Hit.GetActor();
	if (!HasAuthority() || bIsOpen || Hit.bStartPenetrating ||
		!IsValid(RealityBoard) || !IsValid(MirrorBoard) || RealityBoard == MirrorBoard)
	{
		return;
	}
	const bool bHitTarget = IsValid(TargetActor)
		? HitActor == TargetActor.Get()
		: (HitActor == RealityBoard.Get() || HitActor == MirrorBoard.Get());
	if (!bHitTarget)
	{
		return;
	}

	if (!RequiredMirrors.IsEmpty() &&
		(PathMirrors.Num() != RequiredMirrors.Num() || !MatchesRequiredPathPrefix(PathMirrors)))
	{
		return;
	}

	bIsOpen = true;
	OnRep_IsOpen();
	ForceNetUpdate();

	const FText Message = NSLOCTEXT("ReflectionPuzzle", "GateOpened", "어디선가 무언가 열리는 소리가 들렸다.");
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AMSAPlayerController* Player = Cast<AMSAPlayerController>(It->Get()))
		{
			Player->ClientShowDrawerNotification(Message, EPlayerWorld::Unassigned);
		}
	}
}

bool AReflectionPuzzleGate::TryGuideBeam(TConstArrayView<const AActor*> PathMirrors, const FVector& Start,
	double Range, const FCollisionQueryParams& Query, bool bLevelRay, FVector& Direction, FHitResult& Hit) const
{
	if (bIsOpen || !IsValid(TargetActor) || !TargetActor->ActorHasTag(OpticalTargetTag) ||
		RequiredMirrors.IsEmpty() || !MatchesRequiredPathPrefix(PathMirrors))
	{
		return false;
	}

	const bool bIsFinalSegment = PathMirrors.Num() == RequiredMirrors.Num();
	const ALightMirror* NextMirror = bIsFinalSegment ? nullptr
		: Cast<ALightMirror>(RequiredMirrors[PathMirrors.Num()].Get());
	if (!bIsFinalSegment && (!IsValid(NextMirror) || !NextMirror->IsMirrorAttached()))
	{
		return false;
	}

	const auto ReachesNextOptic = [&](const FHitResult& Result, const FVector& Incoming)
	{
		if (!Result.bBlockingHit || Result.bStartPenetrating)
		{
			return false;
		}
		if (bIsFinalSegment)
		{
			return Result.GetActor() == TargetActor.Get();
		}
		FVector Reflected;
		return Result.GetActor() == NextMirror && NextMirror->IsMirrorSurface(Result.GetComponent()) &&
			NextMirror->CalculateReflection(Incoming, Result.ImpactNormal, Reflected);
	};

	if (ReachesNextOptic(Hit, Direction))
	{
		return false;
	}

	FVector Target = bIsFinalSegment ? TargetActor->GetActorLocation() : NextMirror->GetOpticalCenter();
	if (bLevelRay)
	{
		Target.Z = Start.Z;
	}
	const FVector GuidedDirection = (Target - Start).GetSafeNormal();
	const double MinDot = FMath::Cos(FMath::DegreesToRadians(AimToleranceDegrees));
	if (FVector::DotProduct(Direction, GuidedDirection) < MinDot)
	{
		return false;
	}

	// A near miss may aim at the center only when the intended surface is actually reachable.
	FHitResult GuidedHit;
	if (!GetWorld()->LineTraceSingleByChannel(GuidedHit, Start, Start + GuidedDirection * Range, ECC_Visibility, Query) ||
		!ReachesNextOptic(GuidedHit, GuidedDirection))
	{
		return false;
	}
	Direction = GuidedDirection;
	Hit = GuidedHit;
	return true;
}

bool AReflectionPuzzleGate::MatchesRequiredPathPrefix(TConstArrayView<const AActor*> PathMirrors) const
{
	if (PathMirrors.Num() > RequiredMirrors.Num())
	{
		return false;
	}
	for (int32 Index = 0; Index < PathMirrors.Num(); ++Index)
	{
		if (PathMirrors[Index] != RequiredMirrors[Index].Get())
		{
			return false;
		}
	}
	return true;
}

void AReflectionPuzzleGate::OnRep_IsOpen()
{
	if (!bIsOpen)
	{
		return;
	}

	if (IsValid(TargetActor) && TargetActor->ActorHasTag(OpticalTargetTag))
	{
		TargetActor->SetActorEnableCollision(false);
	}

	//양쪽 보드판의 표시와 충돌을 함께 꺼서 최종방 열기
	for (AActor* Board : { RealityBoard.Get(), MirrorBoard.Get() })
	{
		if (IsValid(Board))
		{
			Board->SetActorHiddenInGame(true);
			Board->SetActorEnableCollision(false);
		}
	}
}
