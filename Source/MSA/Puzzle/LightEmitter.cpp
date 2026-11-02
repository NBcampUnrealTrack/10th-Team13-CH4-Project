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

	//좌우 회전 담당 축
	AimPivot = CreateDefaultSubobject<USceneComponent>(TEXT("AimPivot"));
	AimPivot->SetupAttachment(SceneRoot);


	//AimPivot 회전하면 빛 발사 위치 방향 변경
	BeamOrigin = CreateDefaultSubobject<UArrowComponent>(TEXT("BeamOrigin"));
	BeamOrigin->SetupAttachment(AimPivot);

}

void ALightEmitter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	//발사 방향 먼저 변경
	UpdateAim(DeltaTime);

	//매프레임 현재 위치와 방향을 기준으로 경오 계산
	UpdateBeam();

}

void ALightEmitter::BeginControl()
{
	TurnInput = 0.f;
	bIsControlled = true;
}

void ALightEmitter::EndControl()
{
	TurnInput = 0.f;
	bIsControlled = false;
}

void ALightEmitter::SetTurnInput(float Value)
{
	//조작 중일때만 입력 저장
	TurnInput = bIsControlled 
		? FMath::Clamp(Value, -1.f, 1.f) 
		: 0.f;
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

void ALightEmitter::UpdateAim(float DeltaTime)
{
	//조작중이 아니거나 회전축이 없으면 return
	if (!bIsControlled || !AimPivot)
	{
		return;
	}

	//입력이 없으면 현재 방향 유지
	if (FMath::IsNearlyZero(TurnInput))
	{
		return;
	}

	//회전
	const float YawDelta = TurnInput * RotationSpeed * DeltaTime;

	//회전 각도 제한
	CurrentYaw = FMath::Clamp(CurrentYaw + YawDelta, -MaxLeftAngle, MaxRightAngle);

	AimPivot->SetRelativeRotation(FRotator(0.f, CurrentYaw, 0.f));
}

