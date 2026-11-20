#include "PuzzleRewardDrawer.h"

#include "../Player/PickupItem.h"
#include "../MSAPlayerController.h"
#include "../MSAPlayerState.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

APuzzleRewardDrawer::APuzzleRewardDrawer()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RewardSpawn")));
	bReplicates = true;
	bAlwaysRelevant = true;
}

void APuzzleRewardDrawer::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(APuzzleRewardDrawer, bOpen);
}

void APuzzleRewardDrawer::OpenReward()
{
	if (!HasAuthority() || bRewardSpawned || !IsValid(Drawer) || !RewardClass)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APickupItem* Reward = GetWorld()->SpawnActor<APickupItem>(RewardClass, GetActorTransform(), SpawnParams);
	if (!IsValid(Reward))
	{
		return;
	}

	//렌즈 BP마다 피벗이 달라 실제 메시 경계를 기준으로 열린 서랍에 배치
	FVector DrawerCenter, DrawerExtent;
	Drawer->GetActorBounds(false, DrawerCenter, DrawerExtent);
	FVector LensCenter, LensExtent;
	Reward->GetActorBounds(false, LensCenter, LensExtent);
	const FVector OpenDirection = OpenOffset.GetSafeNormal2D();
	const double OpenTravel = OpenOffset.Size2D();
	const double LensDepth = 2.0 * FVector::DotProduct(LensExtent, OpenDirection.GetAbs());
	if (OpenTravel > UE_SMALL_NUMBER && LensDepth > UE_SMALL_NUMBER)
	{
		const double FitScale = FMath::Min(1.0, OpenTravel * 0.65 / LensDepth);
		Reward->SetActorScale3D(Reward->GetActorScale3D() * FitScale);
		Reward->GetActorBounds(false, LensCenter, LensExtent);

		//본체 밖으로 드러나는 서랍 구간의 중앙에 렌즈가 오도록 맞추기
		const double DrawerHalfDepth = FVector::DotProduct(DrawerExtent, OpenDirection.GetAbs());
		const double FrontInset = RewardInsetFromFront > 0.f
			? RewardInsetFromFront
			: OpenTravel * 0.5 + FMath::Min(2.0, OpenTravel * 0.15);
		FVector DisplayCenter = DrawerCenter +
			OpenDirection * (DrawerHalfDepth + OpenTravel - FrontInset);
		DisplayCenter.Z = DrawerCenter.Z - DrawerExtent.Z + RewardBottomOffset + LensExtent.Z;
		Reward->SetActorLocation(Reward->GetActorLocation() + DisplayCenter - LensCenter);
	}

	//획득에 성공했을 때만 닫고, 이미 생성한 렌즈는 다시 생성 X
	Reward->OnPickedUp.AddUObject(this, &APuzzleRewardDrawer::CloseAfterPickup);
	bRewardSpawned = true;
	bOpen = true;
	OnRep_Open();
	NotifyDrawerWorld();
	ForceNetUpdate();
}

void APuzzleRewardDrawer::CloseAfterPickup()
{
	bOpen = false;
	OnRep_Open();
	ForceNetUpdate();
}

void APuzzleRewardDrawer::OnRep_Open()
{
	if (!IsValid(Drawer) || bDrawerMoved == bOpen)
	{
		return;
	}

	if (bOpen)
	{
		ClosedLocation = Drawer->GetActorLocation();
	}
	Drawer->SetActorLocation(bOpen ? ClosedLocation + OpenOffset : ClosedLocation);
	bDrawerMoved = bOpen;
}

void APuzzleRewardDrawer::NotifyDrawerWorld() const
{
	if (OpenNotification.IsEmpty())
	{
		return;
	}

	const FVector Location = Drawer->GetActorLocation();
	EPlayerWorld DrawerWorld = EPlayerWorld::Unassigned;
	double ClosestStart = TNumericLimits<double>::Max();
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		const EPlayerWorld StartWorld = It->PlayerStartTag == TEXT("Reality") ? EPlayerWorld::Reality
			: It->PlayerStartTag == TEXT("Mirror") ? EPlayerWorld::Mirror : EPlayerWorld::Unassigned;
		const double Distance = FVector::DistSquared2D(It->GetActorLocation(), Location);
		if (StartWorld != EPlayerWorld::Unassigned && Distance < ClosestStart)
		{
			DrawerWorld = StartWorld;
			ClosestStart = Distance;
		}
	}

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AMSAPlayerController* PC = Cast<AMSAPlayerController>(It->Get());
		const AMSAPlayerState* State = PC ? PC->GetPlayerState<AMSAPlayerState>() : nullptr;
		const bool bMatchingWorld = DrawerWorld != EPlayerWorld::Unassigned &&
			State && State->GetPlayerWorld() == DrawerWorld;
		if (PC && (bMatchingWorld || (DrawerWorld == EPlayerWorld::Unassigned && GetNetMode() == NM_Standalone)))
		{
			PC->ClientShowDrawerNotification(OpenNotification, DrawerWorld);
		}
	}
}
