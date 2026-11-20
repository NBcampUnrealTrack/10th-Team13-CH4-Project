#include "FinalPuzzleInteractionComponent.h"

#include "FinalPuzzleController.h"
#include "FinalCrystalBoard.h"
#include "LightEmitter.h"
#include "../Inventory/InventoryComponent.h"
#include "../MSAPlayerState.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/WidgetBlueprintLibrary.h"

namespace
{
	constexpr int32 LensViewSlotCount = 3;
	constexpr float LensInteractionRange = 300.f;

	bool GetLensSlotCenter(const ALightEmitter* Emitter, int32 Slot, FVector& Center)
	{
		if (!IsValid(Emitter) || Slot < 0 || Slot >= LensViewSlotCount)
		{
			return false;
		}

		const FName Name(*FString::Printf(TEXT("Lens_%02d"), Slot + 1));
		TArray<UStaticMeshComponent*> Components;
		Emitter->GetComponents(Components);
		for (const UStaticMeshComponent* Component : Components)
		{
			if (Component->GetFName() == Name)
			{
				Center = Component->GetStaticMesh() ? Component->Bounds.Origin
					: Component->GetComponentLocation() + Component->GetUpVector() * 9.5f;
				return true;
			}
		}
		return false;
	}

	class FLensExitInput final : public IInputProcessor
	{
	public:
		FLensExitInput(UFinalPuzzleInteractionComponent* InInteraction, const TSharedRef<SViewport>& InViewport)
			: Interaction(InInteraction), Viewport(InViewport)
		{
		}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
		{
			const TSharedPtr<SViewport> GameViewport = Viewport.Pin();
			UFinalPuzzleInteractionComponent* Component = Interaction.Get();
			if (Event.GetKey() != EKeys::P || !GameViewport || !Component || !Component->IsViewingLens() ||
				(SlateApp.GetUserFocusedWidget(Event.GetUserIndex()) != GameViewport && !GameViewport->HasFocusedDescendants()))
			{
				return false;
			}

			if (!Event.IsRepeat())
			{
				Component->EndLensView();
			}
			return true;
		}

	private:
		TWeakObjectPtr<UFinalPuzzleInteractionComponent> Interaction;
		TWeakPtr<SViewport> Viewport;
	};

	FVector ResolveLensCameraPosition(UWorld& World, const ALightEmitter& Emitter, const APawn& Viewer,
		const FVector& Center, const FVector& Offset)
	{
		const FVector Desired = Center + Offset;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LensCamera), false, &Emitter);
		Params.AddIgnoredActor(&Viewer);
		// The focus point is inside the attached rail's collision. Only the room should limit this view.
		TArray<AActor*> ProjectorAssembly;
		Emitter.GetAttachedActors(ProjectorAssembly, true, true);
		Params.AddIgnoredActors(ProjectorAssembly);
		FHitResult Hit;
		return World.SweepSingleByChannel(Hit, Center, Desired, FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeSphere(8.f), Params) ? Hit.Location : Desired;
	}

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
	int32 BestSlot = INDEX_NONE;
	double BestDistance = 25.0;
	for (int32 Slot = 0; Slot < LensViewSlotCount; ++Slot)
	{
		FVector Center;
		if (!GetLensSlotCenter(Emitter, Slot, Center))
		{
			continue;
		}

		const double Distance = FMath::PointDistToSegment(Center, Start, End);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			BestSlot = Slot;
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

namespace
{
	int32 GetLensSlotForHit(const ALightEmitter* Emitter, const FHitResult& Hit)
	{
		const int32 Slot = UFinalPuzzleInteractionComponent::FindAimedLensSlot(Emitter, Hit.TraceStart, Hit.TraceEnd);
		if (Slot == INDEX_NONE || !Hit.bBlockingHit || GetRootActor(Hit.GetActor()) == Emitter)
		{
			return Slot;
		}

		// 레일을 덮는 별도 메시가 맞아도 슬롯 바로 앞이면 렌즈 조작으로 봄
		FVector Center;
		return GetLensSlotCenter(Emitter, Slot, Center) && FVector::DistSquared(Center, Hit.ImpactPoint) <= FMath::Square(40.0)
			? Slot : INDEX_NONE;
	}
}

ALightEmitter* UFinalPuzzleInteractionComponent::FindLensEmitterForHit(const FHitResult& Hit) const
{
	if (IsPlayerWorld(true))
	{
		for (TActorIterator<AFinalPuzzleController> It(GetWorld()); It; ++It)
		{
			ALightEmitter* Emitter = It->GetLensEmitter();
			if (It->CanInteractWithLensEmitter(Emitter) && GetLensSlotForHit(Emitter, Hit) != INDEX_NONE)
			{
				return Emitter;
			}
		}
	}
	return nullptr;
}

FText UFinalPuzzleInteractionComponent::GetInteractionPrompt(const FHitResult& Hit) const
{
	if (FindLensEmitterForHit(Hit))
	{
		return NSLOCTEXT("Interaction", "FinalLensSlot", "렌즈 슬롯 열기");
	}
	AActor* Target = GetRootActor(Hit.GetActor());
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const AMSAPlayerState* State = Pawn ? Pawn->GetPlayerState<AMSAPlayerState>() : nullptr;
	const EPlayerWorld PlayerWorld = State ? State->GetPlayerWorld() : EPlayerWorld::Unassigned;
	const AFinalPuzzleController* Puzzle = FindPuzzle(GetWorld(), Target);
	if (Puzzle && Target == Puzzle->GetLightInputEmitter(PlayerWorld))
	{
		return PlayerWorld == EPlayerWorld::Mirror
			? NSLOCTEXT("Interaction", "InspectLensWithLight", "영사기 조작 · 빛 마법으로 렌즈 색 확인")
			: NSLOCTEXT("Interaction", "CompleteFinalPuzzleWithLight", "영사기 조작 · 빛 마법으로 최종 거울 비추기");
	}
	const AFinalCrystalBoard* Board = Cast<AFinalCrystalBoard>(Target);
	if (Board && IsPlayerWorld(false))
	{
		if (Puzzle && Board == Puzzle->GetMirrorBoard())
		{
			return NSLOCTEXT("Interaction", "FinalCrystalBoard", "수정구슬 판 조작하기");
		}
	}
	return FText::GetEmpty();
}

bool UFinalPuzzleInteractionComponent::TryInteract(const FHitResult& Hit)
{
	if (ALightEmitter* Emitter = FindLensEmitterForHit(Hit))
	{
		ServerBeginLensView(Emitter);
		return true;
	}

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

		// 최종 수정구슬 조작 시작 -> UI 숨김 알림
		OnBoardViewStarted.Broadcast();

		ServerBeginBoardView(Board);
		return true;
	}

	return false;
}

void UFinalPuzzleInteractionComponent::ServerBeginLensView_Implementation(ALightEmitter* Emitter)
{
	if (!IsValid(Emitter) || !IsPlayerWorld(true))
	{
		return;
	}

	FVector Start;
	FVector End;
	if (!GetAim(Start, End, LensInteractionRange))
	{
		return;
	}

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(GetOwner());
	FHitResult Hit;
	GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	Hit.TraceStart = Start;
	Hit.TraceEnd = End;

	for (TActorIterator<AFinalPuzzleController> It(GetWorld()); It; ++It)
	{
		if (!It->CanInteractWithLensEmitter(Emitter))
		{
			continue;
		}

		const int32 Slot = GetLensSlotForHit(Emitter, Hit);
		if (Slot != INDEX_NONE)
		{
			// 서버가 조준과 거리를 다시 확인한 영사기만 장착 대상으로 저장함
			ServerLensEmitter = Emitter;
			ServerLensPuzzle = *It;
			ClientBeginLensView(Emitter, Slot);
		}
		return;
	}
}

void UFinalPuzzleInteractionComponent::ClientBeginLensView_Implementation(ALightEmitter* Emitter, int32 Slot)
{
	if (IsViewingLens())
	{
		return;
	}

	ACharacter* Character = Cast<ACharacter>(GetOwner());
	APlayerController* PC = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	FVector First, Last, Center;
	if (!PC || !PC->IsLocalController() ||
		!GetLensSlotCenter(Emitter, 0, First) ||
		!GetLensSlotCenter(Emitter, LensViewSlotCount - 1, Last) ||
		!GetLensSlotCenter(Emitter, Slot, Center))
	{
		ServerEndLensView();
		return;
	}

	const FVector RowAxis = (Last - First).GetSafeNormal2D();
	FVector ViewSide = FVector::CrossProduct(FVector::UpVector, RowAxis);
	if (ViewSide.IsNearlyZero())
	{
		ViewSide = Emitter->GetActorForwardVector().GetSafeNormal2D();
	}
	if (FVector::DotProduct(ViewSide, Character->GetActorLocation() - Center) < 0.0)
	{
		ViewSide *= -1.0;
	}

	const double Distance = FMath::Max(60.0, FVector::Dist(First, Last) * 2.4);
	LensCameraOffset = ViewSide * Distance + FVector::UpVector * (Distance * 0.4);

	const FVector Location = ResolveLensCameraPosition(*GetWorld(), *Emitter, *Character, Center, LensCameraOffset);
	ACameraActor* Camera = GetWorld()->SpawnActor<ACameraActor>(Location, (Center - Location).Rotation());
	if (!Camera)
	{
		ServerEndLensView();
		return;
	}

	Camera->GetCameraComponent()->SetFieldOfView(50.0f);
	LensCamera = Camera;
	ViewedLensEmitter = Emitter;
	PreviousLensViewTarget = PC->GetViewTarget();
	SelectedLensSlot = Slot;
	// 반대편에서 봐도 A/D가 화면 좌우 방향으로 움직이게 맞춤
	LensScreenDirection = FVector::DotProduct(Camera->GetActorRightVector(), Last - First) < 0.0 ? -1 : 1;
	Character->GetCharacterMovement()->StopMovementImmediately();
	Character->ConsumeMovementInputVector();
	PC->SetViewTargetWithBlend(Camera, 0.25f);
	EnableLensMouse();
	if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
	{
		if (UGameViewportClient* Client = LocalPlayer->ViewportClient)
		{
			const TSharedPtr<SViewport> Viewport = Client->GetGameViewportWidget();
			if (Viewport && FSlateApplication::IsInitialized())
			{
				LensExitInput = MakeShared<FLensExitInput>(this, Viewport.ToSharedRef());
				FSlateApplication::Get().RegisterInputPreProcessor(LensExitInput, 0);
			}
		}
	}
}

bool UFinalPuzzleInteractionComponent::HandleLensSelection(const FVector2D& Input)
{
	if (!IsViewingLens())
	{
		return false;
	}

	if (FMath::Abs(Input.X) >= 0.5 && FMath::Abs(Input.X) >= FMath::Abs(Input.Y))
	{
		const int32 Delta = (Input.X > 0.0 ? 1 : -1) * LensScreenDirection;
		SelectedLensSlot = FMath::Clamp(SelectedLensSlot + Delta, 0, LensViewSlotCount - 1);
		UpdateLensCamera();
	}
	return true;
}

void UFinalPuzzleInteractionComponent::UpdateLensCamera()
{
	const APawn* Viewer = Cast<APawn>(GetOwner());
	const ALightEmitter* Emitter = ViewedLensEmitter.Get();
	FVector Center;
	if (Viewer && LensCamera.IsValid() && GetLensSlotCenter(Emitter, SelectedLensSlot, Center))
	{
		const FVector Location = ResolveLensCameraPosition(*GetWorld(), *Emitter, *Viewer, Center, LensCameraOffset);
		LensCamera->SetActorLocationAndRotation(Location, (Center - Location).Rotation());
	}
}

void UFinalPuzzleInteractionComponent::UseSelectedLensSlot()
{
	if (!IsViewingLens())
	{
		return;
	}

	UInventoryComponent* Inventory =
		GetOwner()->FindComponentByClass<UInventoryComponent>();

	if (!Inventory)
	{
		return;
	}

	const FName SelectedLensID = Inventory->GetSelectedLens();

	ServerUseLensSlot(SelectedLensSlot, SelectedLensID);
}

void UFinalPuzzleInteractionComponent::ServerUseLensSlot_Implementation(
	int32 Slot,
	FName SelectedLensID)
{
	ALightEmitter* Emitter = ServerLensEmitter.Get();
	AFinalPuzzleController* Puzzle = ServerLensPuzzle.Get();
	FVector Center;
	if (!Puzzle || !Puzzle->CanInteractWithLensEmitter(Emitter) || !IsPlayerWorld(true) ||
		!GetLensSlotCenter(Emitter, Slot, Center) ||
		FVector::DistSquared(Center, GetOwner()->GetActorLocation()) > FMath::Square(400.0))
	{
		return;
	}

	Puzzle->TryUseLensSlot(
		Slot,
		GetOwner()->FindComponentByClass<UInventoryComponent>(),
		SelectedLensID
	);
}

void UFinalPuzzleInteractionComponent::EndLensView()
{
	CloseLensViewLocal();
	ServerEndLensView();
}

void UFinalPuzzleInteractionComponent::CloseLensViewLocal()
{
	if (LensExitInput && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(LensExitInput);
	}
	LensExitInput.Reset();

	if (ACameraActor* Camera = LensCamera.Get())
	{
		const APawn* Pawn = Cast<APawn>(GetOwner());
		if (APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr)
		{
			if (PC->GetViewTarget() == Camera)
			{
				AActor* Previous = PreviousLensViewTarget.Get();
				PC->SetViewTarget(Previous ? Previous : GetOwner());
			}
		}
		Camera->Destroy();
	}

	DisableLensMouse();

	LensCamera.Reset();
	PreviousLensViewTarget.Reset();
	ViewedLensEmitter.Reset();
	SelectedLensSlot = INDEX_NONE;
}

void UFinalPuzzleInteractionComponent::ServerEndLensView_Implementation()
{
	ServerLensEmitter.Reset();
	ServerLensPuzzle.Reset();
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
		OnBoardViewEnded.Broadcast();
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

// 테스트용 아이템 지급
#if WITH_EDITOR
bool UFinalPuzzleInteractionComponent::TryGiveTestLenses()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetWorld() ||
		GetWorld()->WorldType != EWorldType::PIE || !IsPlayerWorld(true))
	{
		return false;
	}

	UInventoryComponent* Inventory = GetOwner()->FindComponentByClass<UInventoryComponent>();
	if (!Inventory)
	{
		return false;
	}

	TArray<FName, TInlineAllocator<3>> MissingLenses;
	for (const EFinalLensType Lens : {EFinalLensType::Star, EFinalLensType::Moon, EFinalLensType::Sun})
	{
		const FName Item = AFinalPuzzleController::GetLensItemId(Lens);
		if (!Inventory->HasItem(Item))
		{
			MissingLenses.Add(Item);
		}
	}

	if (MissingLenses.Num() + Inventory->GetItemCount() > Inventory->MaxSlots)
	{
		return false;
	}

	for (const FName Item : MissingLenses)
	{
		if (!Inventory->AddItem(Item))
		{
			return false;
		}
	}
	return true;
}
#endif

void UFinalPuzzleInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (IsViewingLens())
	{
		const ALightEmitter* Emitter = ViewedLensEmitter.Get();
		bool bCanContinue = false;
		for (TActorIterator<AFinalPuzzleController> It(GetWorld()); It; ++It)
		{
			if (It->CanInteractWithLensEmitter(Emitter))
			{
				bCanContinue = true;
				break;
			}
		}
		if (!bCanContinue)
		{
			EndLensView();
		}
	}

	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->HasAuthority())
	{
		return;
	}

	const AMSAPlayerState* State = Pawn->GetPlayerState<AMSAPlayerState>();
	const EPlayerWorld PlayerWorld = State ? State->GetPlayerWorld() : EPlayerWorld::Unassigned;
	AActor* Hit = bLightHeld && PlayerWorld != EPlayerWorld::Unassigned ? TraceTarget(1000.f) : nullptr;
	if (ALightEmitter* Emitter = Cast<ALightEmitter>(Hit); Emitter && PlayerWorld == EPlayerWorld::Reality)
	{
		Emitter->ChargeFromLightMagic();
	}

	AFinalPuzzleController* HitPuzzle = nullptr;
	for (TActorIterator<AFinalPuzzleController> It(GetWorld()); It; ++It)
	{
		if (Hit && Hit == It->GetLightInputEmitter(PlayerWorld))
		{
			HitPuzzle = *It;
		}
#if WITH_EDITOR
		// 시험 맵 PIE 전용 렌즈 지급
		// 테스트용 아이템 지급
		if (!bTestLensesProvided && It->bProvideTestLenses)
		{
			bTestLensesProvided = TryGiveTestLenses();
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
	CloseLensViewLocal();
	Super::EndPlay(EndPlayReason);
}

void UFinalPuzzleInteractionComponent::EnableLensMouse()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());

	APlayerController* PC = Pawn
		? Cast<APlayerController>(Pawn->GetController())
		: nullptr;

	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	// 기존 마우스 표시 상태 저장
	bPreviousMouseCursorVisible = PC->bShowMouseCursor;

	// 마우스 커서 표시
	PC->bShowMouseCursor = true;

	// 게임과 UI 입력을 모두 허용
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(
		EMouseLockMode::DoNotLock
	);
	InputMode.SetHideCursorDuringCapture(false);

	PC->SetInputMode(InputMode);

}

void UFinalPuzzleInteractionComponent::DisableLensMouse()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());

	APlayerController* PC = Pawn
		? Cast<APlayerController>(Pawn->GetController())
		: nullptr;

	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	// 기존 마우스 표시 상태 복구
	PC->bShowMouseCursor = bPreviousMouseCursorVisible;

	// 기존 1인칭 게임 입력 모드 복구
	UWidgetBlueprintLibrary::SetInputMode_GameOnly(PC);
}