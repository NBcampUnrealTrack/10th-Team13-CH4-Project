#include "LightEmitter.h"
#include "FinalPuzzleController.h"
#include "ProjectorBeamVFXComponent.h"
#include "PuzzleRewardDrawer.h"
#include "../Player/PickupItem.h"
#include "TimerManager.h"
#include "Components/SphereComponent.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LightMirror.h"
#include "LightReceiver.h"
#include "ReflectionPuzzleGate.h"
#include "ConstellationGlobe.h"
#include "Net/UnrealNetwork.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"

ALightEmitter::ALightEmitter()
{
	bReplicates = true;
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
	FinalLightInput = CreateDefaultSubobject<USphereComponent>(TEXT("FinalLightInput"));
	FinalLightInput->SetupAttachment(AimPivot);
	FinalLightInput->SetSphereRadius(40.f);
	FinalLightInput->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FinalLightInput->SetCollisionResponseToAllChannels(ECR_Ignore);
	FinalLightInput->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

}

namespace
{
	constexpr int32 LensSlotCount = 3;
	constexpr float TutorialChargeDuration = 5.f;
	const FName ProjectorAssemblyTag(TEXT("M1_Projector"));

	//맵 인스턴스에서 메시가 비어 있어도 슬롯에 맞는 기존 렌즈를 표시
	const TCHAR* const DefaultLensMeshPaths[LensSlotCount] = {
		TEXT("/Game/MainLevel/Shared/Items/StaticMeshes/SM_LensStar.SM_LensStar"),
		TEXT("/Game/MainLevel/Shared/Items/StaticMeshes/SM_LensMoon.SM_LensMoon"),
		TEXT("/Game/MainLevel/Shared/Items/StaticMeshes/SM_LensSun.SM_LensSun"),
	};
}

ALightEmitter* ALightEmitter::FindPairedEmitter() const
{
	ALightEmitter* OtherEmitter = nullptr;
	for (TActorIterator<ALightEmitter> It(GetWorld()); It; ++It)
	{
		if (*It == this || It->bFinalPuzzleManaged)
		{
			continue;
		}

		// 다른 영사기가 여러 대라면 관계가 모호하므로 자동으로 연결하지 않습니다.
		if (OtherEmitter)
		{
			return nullptr;
		}
		OtherEmitter = *It;
	}

	// 레벨의 보드판에 연결된 영사기 한 대와 그 상대만 한 쌍으로 취급합니다.
	return OtherEmitter &&
		(IsValid(ReflectionPuzzleGate) != IsValid(OtherEmitter->ReflectionPuzzleGate))
		? OtherEmitter : nullptr;
}

void ALightEmitter::BeginPlay()
{
	Super::BeginPlay();

	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors, true, true);
	for (AActor* Attached : AttachedActors)
	{
		if (IsValid(Attached) && Attached->ActorHasTag(ProjectorAssemblyTag))
		{
			ProjectorOptics.Add(Attached);
		}
	}

	if (bFinalPuzzleManaged) return;
	PairedEmitter = FindPairedEmitter();
	if (!IsValid(ReflectionPuzzleGate) && !PairedEmitter.IsValid() && !bEnableStandaloneLensInteraction)
	{
		return;
	}

	//기존 영사기 BP에서 레일 위의 렌즈 메시를 찾기
	TArray<UStaticMeshComponent*> MeshComponents;
	GetComponents(MeshComponents);
	const int32 ActiveSlotCount = FMath::Clamp(LensInteractionSlotCount, 1, LensSlotCount);
	for (int32 Slot = 0; Slot < ActiveSlotCount; ++Slot)
	{
		const FName SlotName(*FString::Printf(TEXT("Lens_%02d"), Slot + 1));
		UStaticMeshComponent* const* Mesh = MeshComponents.FindByPredicate(
			[SlotName](const UStaticMeshComponent* Component)
			{
				return Component->GetFName() == SlotName;
			});
		if (!Mesh)
		{
			LensSlots.Reset();
			return;
		}
		if (!(*Mesh)->GetStaticMesh())
		{
			(*Mesh)->SetMobility(EComponentMobility::Movable);
			UStaticMesh* DefaultMesh = LoadObject<UStaticMesh>(nullptr, DefaultLensMeshPaths[Slot]);
			if (!DefaultMesh || !(*Mesh)->SetStaticMesh(DefaultMesh))
			{
				LensSlots.Reset();
				return;
			}
		}
		LensSlots.Add(*Mesh);
	}

	OnRep_AttachedLensMask();
}

void ALightEmitter::SetSharedLensPuzzle(AFinalPuzzleController* Puzzle)
{
	SharedLensPuzzle = Puzzle;
	if (Puzzle && Puzzle->GetSourceEmitter() == this)
	{
		const ALightEmitter* RealityEmitter = Puzzle->GetLensEmitter();
		if (BeamOrigin && IsValid(RealityEmitter) && RealityEmitter->BeamOrigin)
		{
			// 거울 쪽 광선이 고정 렌즈 거치대 밖에서 시작하도록 현실 쪽 발사구 위치를 복사
			BeamOrigin->SetRelativeLocation(RealityEmitter->BeamOrigin->GetRelativeLocation());
		}
	}
	AttachedLensMask = 0;
	OnRep_AttachedLensMask();
}

bool ALightEmitter::AreAllLensesAttached() const
{
	// 거울 쪽 M4 보드 판정은 현실 영사기에 꽂힌 렌즈 수를 확인
	if (const AFinalPuzzleController* Puzzle = SharedLensPuzzle.Get())
	{
		return Puzzle->HasAllLensesInstalled();
	}

	const uint8 FullLensMask = (1 << LensSlots.Num()) - 1;
	return !LensSlots.IsEmpty() && AttachedLensMask == FullLensMask;
}

bool ALightEmitter::IsLensAttached(int32 SlotIndex) const
{
	return LensSlots.IsValidIndex(SlotIndex) && (AttachedLensMask & (1 << SlotIndex)) != 0;
}

int32 ALightEmitter::GetAttachedLensCount() const
{
	int32 Count = 0;
	for (int32 Slot = 0; Slot < LensSlots.Num(); ++Slot)
	{
		Count += IsLensAttached(Slot) ? 1 : 0;
	}
	return Count;
}

int32 ALightEmitter::FindHitLensSlot(const FHitResult& Hit) const
{
	const UPrimitiveComponent* HitComponent = Hit.GetComponent();
	const bool bHitInteractionBox = HitComponent && HitComponent->IsA<UBoxComponent>();
	int32 ClosestSlot = INDEX_NONE;
	float ClosestTime = 1.0f;

	for (int32 Slot = 0; Slot < LensSlots.Num(); ++Slot)
	{
		if ((AttachedLensMask & (1 << Slot)) == 0)
		{
			continue;
		}

		const UStaticMeshComponent* Lens = LensSlots[Slot];
		if (Lens == HitComponent)
		{
			return Slot;
		}

		//영사기 상호작용 박스가 렌즈 앞에 있어도 조준선에 있는 렌즈를 찾기
		const UStaticMesh* Mesh = Lens->GetStaticMesh();
		if (!bHitInteractionBox || !Mesh)
		{
			continue;
		}

		const FTransform& Transform = Lens->GetComponentTransform();
		FVector Location;
		FVector Normal;
		float Time;
		if (FMath::LineExtentBoxIntersection(Mesh->GetBoundingBox(),
			Transform.InverseTransformPosition(Hit.TraceStart),
			Transform.InverseTransformPosition(Hit.TraceEnd), FVector::ZeroVector,
			Location, Normal, Time) && Time < ClosestTime)
		{
			ClosestTime = Time;
			ClosestSlot = Slot;
		}
	}
	return ClosestSlot;
}

bool ALightEmitter::CanInteractWithLens(const FHitResult& Hit) const
{
	//렌즈 장착 입력은 보드판에 연결된 영사기에서 받고 상대에는 상태를 표시
	return !SharedLensPuzzle.IsValid() && !LensSlots.IsEmpty() && IsValid(ReflectionPuzzleGate) && LensSlots.Num() == LensSlotCount &&
		(!AreAllLensesAttached() || FindHitLensSlot(Hit) != INDEX_NONE);
}

void ALightEmitter::InteractWithLens(const FHitResult& Hit)
{
	if (!HasAuthority() || !CanInteractWithLens(Hit))
	{
		return;
	}

	//장착된 렌즈를 직접 누르면 그 슬롯을 비우기
	const int32 HitSlot = FindHitLensSlot(Hit);
	if (HitSlot != INDEX_NONE)
	{
		AttachedLensMask &= ~(1 << HitSlot);
	}
	else
	{
		for (int32 Slot = 0; Slot < LensSlots.Num(); ++Slot)
		{
			const uint8 SlotBit = 1 << Slot;
			if ((AttachedLensMask & SlotBit) == 0)
			{
				AttachedLensMask |= SlotBit;
				break;
			}
		}
	}

	OnRep_AttachedLensMask();
	ForceNetUpdate();

	// 장착 결과를 상대 영사기에도 적용하고 각 영사기의 기존 복제를 사용합니다.
	if (ALightEmitter* OtherEmitter = PairedEmitter.Get())
	{
		OtherEmitter->AttachedLensMask = AttachedLensMask;
		OtherEmitter->OnRep_AttachedLensMask();
		OtherEmitter->ForceNetUpdate();
	}
}

void ALightEmitter::OnRep_AttachedLensMask()
{
	if (const AFinalPuzzleController* Puzzle = SharedLensPuzzle.Get())
	{
		if (Puzzle->GetLensEmitter() == this)
		{
			return;
		}
	}

	for (int32 Slot = 0; Slot < LensSlots.Num(); ++Slot)
	{
		UStaticMeshComponent* Lens = LensSlots[Slot];
		const bool bAttached = (AttachedLensMask & (1 << Slot)) != 0;
		Lens->SetVisibility(bAttached);
		Lens->SetHiddenInGame(!bAttached);
		Lens->SetCollisionResponseToAllChannels(ECR_Ignore);
		Lens->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Lens->SetCollisionEnabled(bAttached ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
}

void ALightEmitter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	//회전은 서버에서 계산
	if (HasAuthority())
	{
		UpdateAim(DeltaTime);
	}

	//각 PC에서 현재 방향에 맞는 빛 표시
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

void ALightEmitter::ChargeFromLightMagic()
{
	if (!HasAuthority() || !bUseTutorialCharge || bFinalPuzzleManaged)
	{
		return;
	}

	LastTutorialHitTime = GetWorld()->GetTimeSeconds();
	if (!bTutorialBeamActive)
	{
		bTutorialBeamActive = true;
		GetWorldTimerManager().SetTimer(
			TutorialBeamTimer, this, &ALightEmitter::ExpireTutorialBeam, TutorialChargeDuration, false);
		ForceNetUpdate();
	}
}

void ALightEmitter::ExpireTutorialBeam()
{
	const double SecondsRemaining = LastTutorialHitTime + TutorialChargeDuration - GetWorld()->GetTimeSeconds();
	if (SecondsRemaining > UE_KINDA_SMALL_NUMBER)
	{
		GetWorldTimerManager().SetTimer(
			TutorialBeamTimer, this, &ALightEmitter::ExpireTutorialBeam, SecondsRemaining, false);
		return;
	}

	StopTutorialBeam();
}

void ALightEmitter::StopTutorialBeam()
{
	GetWorldTimerManager().ClearTimer(TutorialBeamTimer);
	bTutorialBeamActive = false;
	UpdateReceiver(nullptr);
	ForceNetUpdate();
}

void ALightEmitter::UnlockTutorialAim()
{
	if (HasAuthority() && bUseTutorialCharge && !bTutorialAimUnlocked)
	{
		bTutorialAimUnlocked = true;
		OnRep_TutorialAimUnlocked();
		ForceNetUpdate();

		if (IsValid(TutorialRewardDrawer))
		{
			TutorialRewardDrawer->OpenReward();
			return;
		}

		//서버에서만 보상을 생성하고, 획득과 인벤토리 갱신은 기존 PickupItem에서 진행
		if (bTutorialDrawerOpened && TutorialRewardClass && IsValid(TutorialRewardMarker))
		{
			FTransform RewardTransform = TutorialRewardMarker->GetActorTransform();
			RewardTransform.AddToTranslation(TutorialDrawerOpenOffset);
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			GetWorld()->SpawnActor<APickupItem>(TutorialRewardClass, RewardTransform, SpawnParams);
		}
	}
}

bool ALightEmitter::SubmitTutorialSymbol(FName Symbol)
{
	if (!HasAuthority() || CanControlAim() || Symbol != TutorialAnswer)
	{
		return false;
	}

	UnlockTutorialAim();
	return true;
}

void ALightEmitter::OnRep_TutorialAimUnlocked()
{
	//복제 또는 같은 정답 이벤트가 반복돼도 서랍을 한 번만 이동
	if (bTutorialAimUnlocked && !IsValid(TutorialRewardDrawer) && !bTutorialDrawerOpened && IsValid(TutorialDrawer))
	{
		TutorialDrawer->AddActorWorldOffset(TutorialDrawerOpenOffset);
		bTutorialDrawerOpened = true;
	}
}

void ALightEmitter::UpdateBeam()
{
	UWorld* World = GetWorld();
	UProjectorBeamVFXComponent* BeamVFX = World && World->GetNetMode() != NM_DedicatedServer
		? FindComponentByClass<UProjectorBeamVFXComponent>() : nullptr;

	// 거울 영사기는 현실 영사기의 복제된 발사 상태와 같은 시간을 사용
	const AFinalPuzzleController* LensPuzzle = SharedLensPuzzle.Get();
	const ALightEmitter* TutorialSource = bUseTutorialCharge ? this
		: (LensPuzzle ? LensPuzzle->GetLensEmitter() : PairedEmitter.Get());
	const bool bTutorialBeam = !bFinalPuzzleManaged && TutorialSource &&
		TutorialSource->bUseTutorialCharge && !TutorialSource->bFinalPuzzleManaged;
	const AReflectionPuzzleGate* Gate = LensPuzzle ? LensPuzzle->ActivationGate.Get() : nullptr;
	const bool bWaitingForFinalMode = IsValid(Gate) && Gate->IsOpen();
	const bool bM4Ready = !bFinalPuzzleManaged && IsValid(Gate) && !bWaitingForFinalMode &&
		(!bTutorialBeam || TutorialSource->bTutorialAimUnlocked);
	const bool bBeamEnabled = bFinalPuzzleManaged ? bFinalBeamEnabled : !bWaitingForFinalMode &&
		(bTutorialBeam ? TutorialSource->bTutorialBeamActive : bM4Ready || !LensPuzzle);
	if (!World || !BeamOrigin || !bBeamEnabled)
	{
		if (BeamVFX)
		{
			BeamVFX->SetBeamPath({});
		}
		UpdateReceiver(nullptr);
		return;
	}

	ALightReceiver* CurrentReceiver = nullptr;

	// Use the same M4 path on the server and clients. Only the server opens the gate.
	const bool bCanOpenReflectionGate = LensPuzzle ? bM4Ready : AreAllLensesAttached();
	AReflectionPuzzleGate* PuzzleGate = bCanOpenReflectionGate ? ReflectionPuzzleGate.Get() : nullptr;

	//발사기 시작
	FVector Start = BeamOrigin->GetComponentLocation();
	FVector Direction = BeamOrigin->GetForwardVector();
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);
	FCollisionQueryParams OutgoingParams(QueryParams);
	bool bHasOptics = false;
	for (const TWeakObjectPtr<AActor>& Optic : ProjectorOptics)
	{
		if (const AActor* AttachedOptic = Optic.Get())
		{
			OutgoingParams.AddIgnoredActor(AttachedOptic);
			bHasOptics = true;
		}
	}
	if (bHasOptics)
	{
		// Keep the collision ray on the original optical axis through the rotating assembly.
		Start += Direction * FVector::DotProduct(AimPivot->GetComponentLocation() - Start, Direction);
	}

	const bool bUseVisualOutlet = AimPivot && !ProjectorVisualOutletOffset.IsZero();
	TArray<FVector, TInlineAllocator<10>> BeamPath;
	if (BeamVFX)
	{
		BeamPath.Add(bUseVisualOutlet
			? AimPivot->GetComponentTransform().TransformPosition(ProjectorVisualOutletOffset) : Start);
	}

	//전체 길이가 MaxDistance 넘지 않게
	float RemainingDistance = FMath::Max(0.f, MaxDistance);

	const int32 ReflectionLimit = FMath::Max(0, MaxReflections);

	//반사 관문의 정답 경로 검사용: 지금까지 거친 거울
	TArray<const AActor*, TInlineAllocator<8>> PathMirrors;
	ALightMirror* PreviousMirror = nullptr;
	FVector PreviousMirrorImpact = FVector::ZeroVector;

	for (int32 Bounce = 0; Bounce <= ReflectionLimit; ++Bounce)
	{
		if (RemainingDistance <= KINDA_SMALL_NUMBER)
		{
			break;
		}

		const FCollisionQueryParams& SegmentQuery = Bounce == 0 ? OutgoingParams : QueryParams;
		const FVector End = Start + Direction * RemainingDistance;
		FHitResult Hit;
		const bool bDirectHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, SegmentQuery);
		const bool bGuidedHit = IsValid(PuzzleGate) && PuzzleGate->TryGuideBeam(
			PathMirrors, Start, RemainingDistance, SegmentQuery, Bounce == 0, Direction, Hit);
		const bool bHit = bDirectHit || bGuidedHit;
		if (PreviousMirror)
		{
			PreviousMirror->RecordReflection(PreviousMirrorImpact, Direction);
			PreviousMirror = nullptr;
		}

		// Stop at the first blocking surface in the selected direction.
		const FVector BeamEnd = bHit ? Hit.ImpactPoint : End;
		if (BeamVFX)
		{
			if (Bounce == 0 && bUseVisualOutlet &&
				FVector::DotProduct(BeamEnd - BeamPath[0], Direction) <= 0.0)
			{
				BeamPath[0] = BeamEnd;
			}
			BeamPath.Add(BeamEnd);
		}

		//디버그 표시를 꺼도 경로 계산 가능
		if (!BeamVFX && (bDrawDebug || bM4Ready || (bTutorialBeam && TutorialSource != this)))
		{
			DrawDebugLine(World, Start, BeamEnd, FColor::Red, false, -1.f, 0, 2.f);

			//충돌한 위치 노란색 표시
			if (bHit)
			{
				DrawDebugSphere(World, BeamEnd, 8.f, 12, FColor::Yellow, false, -1.f);
			}
		}

		//아무것도 맞지 않으면 종료
		if (!bHit)
		{
			break;
		}

		if (IsValid(PuzzleGate))
		{
			PuzzleGate->EvaluateHit(Hit, PathMirrors);
		}

		if (ALightReceiver* Receiver = Cast<ALightReceiver>(Hit.GetActor()))
		{
			CurrentReceiver = Receiver;
			break;
		}

		//이동한 거리를 전체거리에서 차감
		RemainingDistance -= FVector::Distance(Start, BeamEnd);

		//거울과 수정구슬 모두 기존 최대 반사 횟수를 공유
		if (Bounce >= ReflectionLimit)
		{
			break;
		}

		FVector ReflectedDirection = FVector::ZeroVector;

		if (ALightMirror* Mirror = Cast<ALightMirror>(Hit.GetActor()))
		{
			//실제 거울판에 맞았을 때만 계산
			if (!Mirror->IsMirrorSurface(Hit.GetComponent()))
			{
				break;
			}

			//거울은 기존 앞면 판정과 반사 규칙 유지
			if (!Mirror->CalculateReflection(
				Direction, Hit.ImpactNormal, ReflectedDirection))
			{
				break;
			}
			PreviousMirror = Mirror;
			PreviousMirrorImpact = Hit.ImpactPoint;
			PathMirrors.Add(Mirror);
		}
		else if (Cast<AConstellationGlobe>(Hit.GetActor()))
		{
			//수정구슬의 지정된 구형 충돌체만 반사
			const UPrimitiveComponent* HitComponent = Hit.GetComponent();
			static const FName ReflectorTag(TEXT("CrystalReflector"));

			if (!HitComponent || !HitComponent->ComponentHasTag(ReflectorTag)
				|| Hit.bStartPenetrating)
			{
				break;
			}

			const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
			const double IncidentDot = FVector::DotProduct(Direction, Normal);

			//구체 바깥에서 표면으로 들어오는 빛만 반사
			if (IncidentDot >= -KINDA_SMALL_NUMBER)
			{
				break;
			}

			//충돌 지점의 법선을 기준으로 반사 방향 구하기
			ReflectedDirection =
				(Direction - 2.0 * IncidentDot * Normal).GetSafeNormal();
		}
		else
		{
			break;
		}

		Direction = ReflectedDirection;


		//같은 표면을 다시 맞지 않게 살짝이동
		const float Offset = FMath::Min(
			FMath::Max(0.01f, ReflectionOffset),
			FMath::Max(0.f, RemainingDistance)
		);
		Start = BeamEnd + Direction * Offset;
		RemainingDistance -= Offset;
	}
	if (PreviousMirror)
	{
		PreviousMirror->RecordReflection(PreviousMirrorImpact, Direction);
	}

	if (BeamVFX)
	{
		if (bTutorialBeam && !bM4Ready && IsValid(TutorialProjectionVisual) &&
			!TutorialProjectionVisual->IsHidden())
		{
			// Keep the puzzle trace and receiver logic intact. Aim the visible tutorial beam at the projected clue.
			const FVector TutorialPath[] = {BeamPath[0], TutorialProjectionVisual->GetActorLocation()};
			BeamVFX->SetBeamPath(TutorialPath);
		}
		else
		{
			BeamVFX->SetBeamPath(BeamPath);
		}
	}
	UpdateReceiver(CurrentReceiver);
}

void ALightEmitter::UpdateAim(float DeltaTime)
{
	if (!HasAuthority())
	{
		return;
	}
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

	OnRep_CurrentYaw();

	// 각 영사기는 레벨에 놓인 기본 방향을 기준으로 같은 조준 각도를 적용합니다.
	if (ALightEmitter* OtherEmitter = PairedEmitter.Get())
	{
		OtherEmitter->CurrentYaw = bReversePairedYaw ? -CurrentYaw : CurrentYaw;
		OtherEmitter->OnRep_CurrentYaw();
	}
}

void ALightEmitter::UpdateReceiver(ALightReceiver* CurrentReceiver)
{

	if (!HasAuthority())
	{
		return;
	}

	ALightReceiver* OldReceiver = PreviousReceiver.Get();

	if (OldReceiver == CurrentReceiver)
	{
		return;
	}

	//이탈 알림
	PreviousReceiver = CurrentReceiver;

	if (OldReceiver)
	{
		OldReceiver->SetLightSource(this, false);
	}

	//도달 알림
	if (CurrentReceiver)
	{
		CurrentReceiver->SetLightSource(this, true);
	}
}

void ALightEmitter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 발사기가 삭제되거나 레벨에서 제거될 때도 빛 이탈을 전달합니다.
	UpdateReceiver(nullptr);

	Super::EndPlay(EndPlayReason);
}

void ALightEmitter::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps
) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALightEmitter, bFinalBeamEnabled);
	DOREPLIFETIME(ALightEmitter, bTutorialBeamActive);
	DOREPLIFETIME(ALightEmitter, bTutorialAimUnlocked);
	DOREPLIFETIME(ALightEmitter, TutorialAnswer);
	DOREPLIFETIME(ALightEmitter, CurrentYaw);
	DOREPLIFETIME(ALightEmitter, AttachedLensMask);
}

void ALightEmitter::OnRep_CurrentYaw()
{
	if (AimPivot)
	{
		AimPivot->SetRelativeRotation(
			FRotator(0.f, CurrentYaw, 0.f)
		);
	}
}

void ALightEmitter::SetFinalBeamEnabled(bool bEnabled)
{
	if (!HasAuthority() || !bFinalPuzzleManaged || bFinalBeamEnabled == bEnabled) return;
	bFinalBeamEnabled = bEnabled;
	if (!bEnabled) UpdateReceiver(nullptr);
	ForceNetUpdate();
}

void ALightEmitter::EnterFinalPuzzleMode(bool bMirrorSide)
{
	// M4 짝·보드판·렌즈 레일 연결 해제
	bFinalPuzzleManaged = true;
	bFinalMirrorSide = bMirrorSide;
	PairedEmitter.Reset();
	ReflectionPuzzleGate = nullptr;
	for (UStaticMeshComponent* Lens : LensSlots)
	{
		if (!Lens) continue;
		Lens->SetVisibility(false);
		Lens->SetHiddenInGame(true);
		Lens->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	LensSlots.Reset();
	if (HasAuthority())
	{
		AttachedLensMask = 0;
		StopTutorialBeam();
		SetFinalBeamEnabled(false);
	}
}

void ALightEmitter::LinkFinalAim(ALightEmitter* OtherEmitter, bool bReverseYaw)
{
	if (!HasAuthority() || !bFinalPuzzleManaged || !IsValid(OtherEmitter) ||
		OtherEmitter == this || !OtherEmitter->bFinalPuzzleManaged)
	{
		return;
	}

	PairedEmitter = OtherEmitter;
	OtherEmitter->PairedEmitter = this;
	bReversePairedYaw = bReverseYaw;
	OtherEmitter->bReversePairedYaw = bReverseYaw;
	OtherEmitter->CurrentYaw = bReverseYaw ? -CurrentYaw : CurrentYaw;
	OtherEmitter->OnRep_CurrentYaw();
	OtherEmitter->ForceNetUpdate();
}

void ALightEmitter::SetTutorialPattern(FName Pattern)
{
	if (!HasAuthority() || !bUseTutorialCharge)
	{
		return;
	}
	TutorialAnswer = Pattern;
	OnRep_TutorialPattern();
	ForceNetUpdate();
}

void ALightEmitter::OnRep_TutorialPattern()
{
	for (TActorIterator<ALightReceiver> It(GetWorld()); It; ++It)
	{
		It->RefreshTutorialPattern();
	}
}
