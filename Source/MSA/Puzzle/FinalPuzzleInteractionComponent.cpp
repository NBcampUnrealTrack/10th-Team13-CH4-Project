#include "FinalPuzzleInteractionComponent.h"

#include "FinalPuzzleController.h"
#include "FinalCrystalBoard.h"
#include "LightEmitter.h"
#include "../Inventory/InventoryComponent.h"
#include "../MSAPlayerState.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

namespace
{
	AActor* GetRootActor(AActor* Actor)
	{
		while (Actor && Actor->GetAttachParentActor())
		{
			Actor = Actor->GetAttachParentActor();
		}
		return Actor;
	}
}

UFinalPuzzleInteractionComponent::UFinalPuzzleInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

AFinalPuzzleController* UFinalPuzzleInteractionComponent::FindPuzzle(const UWorld* World, const AActor* Target)
{
	if (!World || !Target)
	{
		return nullptr;
	}
	for (TActorIterator<AFinalPuzzleController> It(World); It; ++It)
	{
		if (It->ContainsInteractionTarget(Target))
		{
			return *It;
		}
	}
	return nullptr;
}

int32 UFinalPuzzleInteractionComponent::FindAimedLensSlot(const ALightEmitter* Emitter, const FVector& Start, const FVector& End)
{
	if (!Emitter)
	{
		return INDEX_NONE;
	}

	TArray<UStaticMeshComponent*> Components;
	Emitter->GetComponents(Components);
	int32 BestSlot = INDEX_NONE;
	float BestDistance = 12.f;
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const FName SlotName(*FString::Printf(TEXT("Lens_%02d"), Slot + 1));
		for (const UStaticMeshComponent* Component : Components)
		{
			if (Component->GetFName() != SlotName)
			{
				continue;
			}
			// 빈 슬롯도 조준으로 선택
			const FVector Center = Component->GetStaticMesh()
				? Component->Bounds.Origin
				: Component->GetComponentLocation() + Component->GetUpVector() * 9.5f;
			const float Distance = FMath::PointDistToSegment(Center, Start, End);
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				BestSlot = Slot;
			}
		}
	}
	return BestSlot;
}

bool UFinalPuzzleInteractionComponent::GetAim(FVector& OutStart, FVector& OutEnd, float Range) const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const UCameraComponent* Camera = Pawn ? Pawn->FindComponentByClass<UCameraComponent>() : nullptr;
	if (!Camera || !Pawn->GetController())
	{
		return false;
	}
	OutStart = Camera->GetComponentLocation();
	OutEnd = OutStart + Pawn->GetBaseAimRotation().Vector() * Range;
	return true;
}

AActor* UFinalPuzzleInteractionComponent::TraceTarget(float Range) const
{
	FVector Start;
	FVector End;
	if (!GetAim(Start, End, Range))
	{
		return nullptr;
	}
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(GetOwner());
	FHitResult Hit;
	GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	return GetRootActor(Hit.GetActor());
}

bool UFinalPuzzleInteractionComponent::IsPlayerWorld(bool bReality) const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const AMSAPlayerState* State = Pawn ? Pawn->GetPlayerState<AMSAPlayerState>() : nullptr;
	return State && State->GetPlayerWorld() == (bReality ? EPlayerWorld::Reality : EPlayerWorld::Mirror);
}

bool UFinalPuzzleInteractionComponent::TryInteract(const FHitResult& Hit)
{
	AActor* Target = GetRootActor(Hit.GetActor());
	AFinalPuzzleController* Puzzle = FindPuzzle(GetWorld(), Target);
	if (!Puzzle)
	{
		return false;
	}

	// 격자판은 체스판처럼 탑뷰로 조작
	if (AFinalCrystalBoard* Board = Cast<AFinalCrystalBoard>(Target))
	{
		ACharacter* Character = Cast<ACharacter>(GetOwner());
		APlayerController* PC = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
		// 수정구슬은 거울 플레이어가 거울 판에서만 조작
		if (!PC || Board != Puzzle->GetMirrorBoard() || !IsPlayerWorld(false))
		{
			return true;
		}
		PreviousViewTarget = PC->GetViewTarget();
		ViewedBoard = Board;
		Character->GetCharacterMovement()->StopMovementImmediately();
		Character->ConsumeMovementInputVector();
		PC->SetViewTargetWithBlend(Board, 0.25f);

		// 최종 수정구슬 조작 시작 → UI 숨김 알림
		OnBoardViewStarted.Broadcast();

		ServerBeginBoardView(Board);
		return true;
	}

	// 렌즈 슬롯을 누르면 장착·해제, 본체는 기존 영사기 조작
	ALightEmitter* Emitter = Cast<ALightEmitter>(Target);
	if (Emitter && Emitter == Puzzle->GetLensEmitter() &&
		FindAimedLensSlot(Emitter, Hit.TraceStart, Hit.TraceEnd) != INDEX_NONE)
	{
		ServerUseLensSlot(Emitter);
		return true;
	}
	return false;
}

void UFinalPuzzleInteractionComponent::ServerUseLensSlot_Implementation(ALightEmitter* Emitter)
{
	AFinalPuzzleController* Puzzle = FindPuzzle(GetWorld(), Emitter);
	if (!Puzzle || Emitter != Puzzle->GetLensEmitter() || !IsPlayerWorld(true))
	{
		return;
	}

	// 서버에서도 거리와 조준 확인
	FVector Start;
	FVector End;
	if (!GetAim(Start, End, 300.f))
	{
		return;
	}
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(GetOwner());
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params) ||
		GetRootActor(Hit.GetActor()) != Emitter)
	{
		return;
	}

	const int32 Slot = FindAimedLensSlot(Emitter, Start, End);
	if (Slot != INDEX_NONE)
	{
		Puzzle->TryUseLensSlot(Slot, GetOwner()->FindComponentByClass<UInventoryComponent>());
	}
}

void UFinalPuzzleInteractionComponent::ServerBeginBoardView_Implementation(AFinalCrystalBoard* Board)
{
	ServerViewedBoard.Reset();
	AFinalPuzzleController* Puzzle = FindPuzzle(GetWorld(), Board);
	if (!Puzzle || Board != Puzzle->GetMirrorBoard() || !IsPlayerWorld(false) || TraceTarget(300.f) != Board)
	{
		ClientRejectBoardView(Board);
		return;
	}
	ServerViewedBoard = Board;
}

void UFinalPuzzleInteractionComponent::ServerEndBoardView_Implementation()
{
	ServerViewedBoard.Reset();
}

void UFinalPuzzleInteractionComponent::ServerMoveBoard_Implementation(FIntPoint ScreenDelta)
{
	AFinalCrystalBoard* Board = ServerViewedBoard.Get();
	AFinalPuzzleController* Puzzle = FindPuzzle(GetWorld(), Board);
	const bool bCardinal = FMath::Abs(ScreenDelta.X) + FMath::Abs(ScreenDelta.Y) == 1;
	if (!Puzzle || Board != Puzzle->GetMirrorBoard() || !IsPlayerWorld(false) || !bCardinal ||
		FVector::Dist(GetOwner()->GetActorLocation(), Board->GetActorLocation()) > 800.f)
	{
		return;
	}

	// 화면 방향을 판의 행·열로 변환
	const UCameraComponent* Camera = Board->GetTopViewCamera();
	const FVector Wanted = Camera->GetRightVector() * ScreenDelta.X + Camera->GetUpVector() * ScreenDelta.Y;
	const FVector ColumnAxis = Board->GetActorForwardVector();
	const FVector RowAxis = Board->GetActorRightVector();
	const float ColumnDot = FVector::DotProduct(Wanted, ColumnAxis);
	const float RowDot = FVector::DotProduct(Wanted, RowAxis);
	const FIntPoint CellDelta = FMath::Abs(ColumnDot) >= FMath::Abs(RowDot)
		? FIntPoint(ColumnDot > 0.f ? 1 : -1, 0)
		: FIntPoint(0, RowDot > 0.f ? 1 : -1);
	Puzzle->TryMoveCrystalFromMirror(CellDelta);
}

void UFinalPuzzleInteractionComponent::ClientRejectBoardView_Implementation(AFinalCrystalBoard* Board)
{
	if (ViewedBoard.Get() == Board)
	{
		CloseBoardViewLocal();
	}
}

bool UFinalPuzzleInteractionComponent::HandleBoardInput(const FVector2D& Input)
{
	AFinalCrystalBoard* Board = ViewedBoard.Get();
	if (!Board)
	{
		return false;
	}

	// 거울 판에서만 이동(현실 판은 따라 움직임)
	const AFinalPuzzleController* Puzzle = FindPuzzle(GetWorld(), Board);
	if (!Puzzle || Board != Puzzle->GetMirrorBoard())
	{
		return true;
	}
	if (FMath::Abs(Input.X) >= 0.5f && FMath::Abs(Input.X) >= FMath::Abs(Input.Y))
	{
		ServerMoveBoard(FIntPoint(Input.X > 0.f ? 1 : -1, 0));
	}
	else if (FMath::Abs(Input.Y) >= 0.5f)
	{
		ServerMoveBoard(FIntPoint(0, Input.Y > 0.f ? 1 : -1));
	}
	return true;
}

void UFinalPuzzleInteractionComponent::EndBoardView()
{
	if (!ViewedBoard.IsValid())
	{
		return;
	}
	CloseBoardViewLocal();
	ServerEndBoardView();

	// 최종 수정구슬 조작 종료 → UI 복원 알림
	OnBoardViewEnded.Broadcast();
}

void UFinalPuzzleInteractionComponent::CloseBoardViewLocal()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr)
	{
		AActor* Previous = PreviousViewTarget.Get();
		PC->SetViewTargetWithBlend(Previous ? Previous : GetOwner(), 0.25f);
	}
	PreviousViewTarget.Reset();
	ViewedBoard.Reset();
}

void UFinalPuzzleInteractionComponent::SetLightInput(bool bPressed)
{
	ServerLight(bPressed);
}

void UFinalPuzzleInteractionComponent::ServerLight_Implementation(bool bPressed)
{
	bLightHeld = bPressed;
	if (!bPressed)
	{
		StopPower();
	}
}

void UFinalPuzzleInteractionComponent::StopPower()
{
	if (AFinalPuzzleController* Puzzle = PoweredPuzzle.Get())
	{
		Puzzle->SetLightPower(Cast<APawn>(GetOwner()), false);
	}
	PoweredPuzzle.Reset();
}

void UFinalPuzzleInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->HasAuthority())
	{
		return;
	}

	// 거울 플레이어 빛 마법이 거울 영사기 입력부에 닿는지 확인
	const bool bMirror = IsPlayerWorld(false);
	AActor* Hit = bLightHeld && bMirror ? TraceTarget(1000.f) : nullptr;
	AFinalPuzzleController* HitPuzzle = nullptr;
	for (TActorIterator<AFinalPuzzleController> It(GetWorld()); It; ++It)
	{
		if (Hit && It->bUseLinkedLightInput && !It->IsPuzzleSolved() && Hit == It->GetSourceEmitter())
		{
			HitPuzzle = *It;
		}
#if WITH_EDITOR
		// 시험 맵 PIE 전용 렌즈 지급
		if (!bTestLensesProvided && It->bProvideTestLenses && GetWorld()->WorldType == EWorldType::PIE && IsPlayerWorld(true))
		{
			if (UInventoryComponent* Inventory = Pawn->FindComponentByClass<UInventoryComponent>())
			{
				for (EFinalLensType Lens : {EFinalLensType::Star, EFinalLensType::Moon, EFinalLensType::Sun})
				{
					const FName Item = AFinalPuzzleController::GetLensItemId(Lens);
					if (!Inventory->HasItem(Item))
					{
						Inventory->AddItem(Item);
					}
				}
				bTestLensesProvided = true;
			}
		}
#endif
	}
	if (PoweredPuzzle.Get() != HitPuzzle)
	{
		StopPower();
		PoweredPuzzle = HitPuzzle;
	}
	if (HitPuzzle)
	{
		HitPuzzle->SetLightPower(Pawn, true);
	}
}

void UFinalPuzzleInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetOwner()->HasAuthority())
	{
		StopPower();
	}
	if (ViewedBoard.IsValid())
	{
		CloseBoardViewLocal();
	}
	Super::EndPlay(EndPlayReason);
}
