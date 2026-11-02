#include "LightEmitter.h"

#include "Components/ArrowComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"

ALightEmitter::ALightEmitter()
{
 	//경로 갱신을 위한 Tick 활성화
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	BeamOrigin = CreateDefaultSubobject<UArrowComponent>(TEXT("BeamOrigin"));
	BeamOrigin->SetupAttachment(SceneRoot);

}

void ALightEmitter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	//매프레임 현재 위치와 방향을 기준으로 경오 계산
	UpdateBeam();

}

void ALightEmitter::UpdateBeam()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector Start = BeamOrigin->GetComponentLocation();

	const FVector Direction = BeamOrigin->GetForwardVector();

	const FVector End = Start + Direction * MaxDistance;

	//자신은 충돌 검사 제외
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);

	//충돌 지점, 방향, 충돌 액터 결과 저장
	FHitResult Hit;

	//물체 검사
	const bool bHit = World->LineTraceSingleByChannel(
		Hit,
		Start,
		End,
		ECC_Visibility,
		QueryParams
	);

	//충돌 했다면 표면에서 멈추고 아니면 최대거리까지 표시
	const FVector BeamEnd = bHit ? Hit.ImpactPoint : End;

	//디버그 표시를 꺼도 경로 계산 가능
	if (bDrawDebug)
	{
		DrawDebugLine(World, Start, BeamEnd, FColor::Red, false, -1.f, 0, 2.f);

		//충돌한 경우 충돌 위치 노란색 표시
		if (bHit)
		{
			DrawDebugSphere(World, BeamEnd, 8.f, 12, FColor::Yellow, false, -1.f);
		}
	}
	
}

