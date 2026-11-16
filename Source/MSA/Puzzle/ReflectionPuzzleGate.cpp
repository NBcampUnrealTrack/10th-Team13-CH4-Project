#include "ReflectionPuzzleGate.h"

#include "Net/UnrealNetwork.h"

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

	//정답 거울을 정해둔 경우: 거친 거울과 순서가 정확히 같아야 함
	if (!RequiredMirrors.IsEmpty())
	{
		if (PathMirrors.Num() != RequiredMirrors.Num())
		{
			return;
		}
		for (int32 Index = 0; Index < RequiredMirrors.Num(); ++Index)
		{
			if (PathMirrors[Index] != RequiredMirrors[Index].Get())
			{
				return;
			}
		}
	}

	bIsOpen = true;
	OnRep_IsOpen();
	ForceNetUpdate();
}

void AReflectionPuzzleGate::OnRep_IsOpen()
{
	if (!bIsOpen)
	{
		return;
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
