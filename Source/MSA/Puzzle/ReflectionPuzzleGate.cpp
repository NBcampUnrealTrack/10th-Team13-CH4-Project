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

void AReflectionPuzzleGate::EvaluateHit(const FHitResult& Hit)
{
	const AActor* HitActor = Hit.GetActor();
	if (!HasAuthority() || bIsOpen || Hit.bStartPenetrating ||
		!IsValid(RealityBoard) || !IsValid(MirrorBoard) || RealityBoard == MirrorBoard ||
		(HitActor != RealityBoard.Get() && HitActor != MirrorBoard.Get()))
	{
		return;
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
