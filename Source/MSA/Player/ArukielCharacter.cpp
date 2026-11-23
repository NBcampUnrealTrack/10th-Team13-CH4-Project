#include "ArukielCharacter.h"
#include "PlayerLightMagicVFXComponent.h"
#include "../Puzzle/FinalPuzzleInteractionComponent.h"
#include "../Puzzle/FinalPuzzleController.h"
#include "../PvP/PostClearDuelComponent.h"
#include "../Environment/TornDiaryPage.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "../MSAPlayerController.h"
#include "Components/ArrowComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Math/RotationMatrix.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/BoxComponent.h"

#include "../MSAPlayerState.h"

#include "../Puzzle/LightEmitter.h"
#include "../Puzzle/TutorialPuzzleWidget.h"
#include "../Puzzle/LightMirror.h"
#include "../Puzzle/ConstellationGlobe.h"
#include "../Puzzle/MagicPatternBoard.h"
#include "../Puzzle/MagicPatternWidget.h"
#include "../Puzzle/ConstellationChessBoard.h"
#include "../Puzzle/ArrowBookshelfPuzzle.h"
#include "../Puzzle/BookshelfInputWidget.h"
#include "../Puzzle/ReversedMirrorMessagePuzzle.h"

#include "MSA/Puzzle/LightMirror.h"
#include "MSA/Inventory/InventoryComponent.h"
#include "PickupItem.h"
#include "Blueprint/UserWidget.h"
#include "UObject/SoftObjectPath.h"

AArukielCharacter::AArukielCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	FinalPuzzleInteraction = CreateDefaultSubobject<UFinalPuzzleInteractionComponent>(TEXT("FinalPuzzleInteraction"));
	PostClearDuel = CreateDefaultSubobject<UPostClearDuelComponent>(TEXT("PostClearDuel"));
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(CameraOffset);
	FirstPersonCamera->bUsePawnControlRotation = true;

	// 1. 지팡이 메시 생성
	WandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WandMesh"));
	WandMesh->SetupAttachment(FirstPersonCamera);

	// 카메라 기준 오른쪽 아래에 지팡이 배치
	WandMesh->SetRelativeLocation(FVector(35.0f, 20.0f, -20.0f));
	WandMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WandMesh->SetCastShadow(false);

	// 2. 지팡이 끝 위치 생성
	LightOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("LightOrigin"));
	LightOrigin->SetupAttachment(WandMesh);

	// 임시 위치. 실제 지팡이 에셋에 맞게 조절
	LightOrigin->SetRelativeLocation(FVector(30.0f, 0.0f, 0.0f));

	// 3. SpotLight 생성
	LightMagicSpotLight = CreateDefaultSubobject<USpotLightComponent>(
		TEXT("LightMagicSpotLight")
	);
	LightMagicSpotLight->SetupAttachment(LightOrigin);

	LightMagicSpotLight->SetIntensity(20000.0f);
	LightMagicSpotLight->SetAttenuationRadius(1500.0f);
	LightMagicSpotLight->SetInnerConeAngle(10.0f);
	LightMagicSpotLight->SetOuterConeAngle(20.0f);

	// 시작할 때는 빛 꺼짐
	LightMagicSpotLight->SetVisibility(false);
}

void AArukielCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

void AArukielCharacter::BeginPlay()
{
	Super::BeginPlay();
	
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

void AArukielCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (!IsLocallyControlled())
	{
		return;
	}

	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, PostClearDuel.Get(),
		&UPostClearDuelComponent::TryMelee).bConsumeInput = false;

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	APlayerController* LocalController = Cast<APlayerController>(GetController());
	ULocalPlayer* LocalPlayer = LocalController ? LocalController->GetLocalPlayer() : nullptr;
	if (!EnhancedInput || !LocalPlayer || !PlayerMappingContext || !MoveAction || !LookAction)
	{
		return;
	}

	PlayerInputComponent->BindKey(EKeys::R, IE_Pressed, this, &AArukielCharacter::ResetChessBoard).bConsumeInput = false;

	EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AArukielCharacter::Move);
	EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &AArukielCharacter::Look);

	//이동은 기존대로 유지, 체스판은 키를 처음 누를 때만 처리
	EnhancedInput->BindAction(
		MoveAction, 
		ETriggerEvent::Started, 
		this, &AArukielCharacter::MoveChessPiece
	);

	//이동입력이 끝나면 발사기에 남아 있는 회전 입력을 제거
	EnhancedInput->BindAction(
		MoveAction,
		ETriggerEvent::Completed,
		this,
		&AArukielCharacter::StopMoveInput
	);

	//입력이 도중에 취소된 경우에 정지
	EnhancedInput->BindAction(
		MoveAction,
		ETriggerEvent::Canceled,
		this,
		&AArukielCharacter::StopMoveInput
	);

	if (InteractAction){
		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &AArukielCharacter::Interact);
	}

	if (LightMagicAction){
		EnhancedInput->BindAction(LightMagicAction, ETriggerEvent::Started, this, &AArukielCharacter::StartLightMagic);

		EnhancedInput->BindAction(LightMagicAction, ETriggerEvent::Completed, this, &AArukielCharacter::StopLightMagic);

		EnhancedInput->BindAction(LightMagicAction, ETriggerEvent::Canceled, this, &AArukielCharacter::StopLightMagic);
	}

	if (ExitInspectAction){
		EnhancedInput->BindAction(ExitInspectAction, ETriggerEvent::Started, this, &AArukielCharacter::StopInspect);
	}

	if (PauseMenuAction)
	{
		EnhancedInput->BindAction(PauseMenuAction, ETriggerEvent::Started, this, &AArukielCharacter::TogglePauseMenu);
	}

	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		InputSubsystem->AddMappingContext(PlayerMappingContext, 0);
	}

	if (APlayerCameraManager* CameraManager = LocalController->PlayerCameraManager)
	{
		CameraManager->ViewPitchMin = FMath::Min(ViewPitchMin, ViewPitchMax);
		CameraManager->ViewPitchMax = FMath::Max(ViewPitchMin, ViewPitchMax);
	}
}

void AArukielCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bIsLightMagicActive)
	{
		StopLightMagic();
	}

	//캐릭터가 사라질때 발사기 회전값 정리
	StopEmitterControl();
	//캐릭터가 사라질때 거울 회전값 정리
	StopMirrorControl();
	//캐릭터가 제거될 때 구슬 조작 상태와 카메라도 정리
	StopGlobeControl();

	if (IsLocallyControlled() && PlayerMappingContext)
	{
		if (const APlayerController* LocalController = Cast<APlayerController>(GetController()))
		{
			if (ULocalPlayer* LocalPlayer = LocalController->GetLocalPlayer())
			{
				if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
				{
					InputSubsystem->RemoveMappingContext(PlayerMappingContext);
				}
			}
		}
	}

	//캐릭터가 사라질 때 열려 있는 점판과 UI 입력 상태 정리
	if (IsValid(MagicPatternWidget) && MagicPatternWidget->IsInViewport())
	{
		MagicPatternWidget->CloseBoard();
	}

	MagicPatternWidget = nullptr;

	if (IsValid(NativeBookshelfView) && NativeBookshelfView->IsInViewport())
	{
		NativeBookshelfView->Close();
	}
	NativeBookshelfView = nullptr;
	if (IsValid(CapturedBookClue))
	{
		CapturedBookClue->Close();
		CapturedBookClue = nullptr;
	}

	HideMirrorControlGuide();

	HideProjectorControlGuide();

	Super::EndPlay(EndPlayReason);
}

bool AArukielCharacter::ConstrainFirstPersonView(FMinimalViewInfo& View) const
{
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!FirstPersonCamera || !FirstPersonCamera->IsActive() || !GetWorld())
	{
		return false;
	}

	// The camera sphere must cover the near-plane corners, not only the eye position.
	const double Near = View.GetFinalPerspectiveNearClipPlane();
	const double HalfFovTan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(View.FOV, 1.f, 170.f) * 0.5));
	const double Aspect = FMath::Max(1.0, static_cast<double>(View.AspectRatio));
	const double CornerFactor = FMath::Sqrt(1.0 + FMath::Square(HalfFovTan) * (1.0 + 1.0 / FMath::Square(Aspect)));
	const double Radius = FMath::Min(FMath::Max(20.0, Near * CornerFactor + 2.0),
		static_cast<double>(Capsule->GetScaledCapsuleRadius()) - 1.0);
	if (Radius <= 2.0)
	{
		return false;
	}

	const FVector Anchor = Capsule->GetComponentLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FirstPersonCamera), false, this);
	FCollisionResponseParams Responses;
	Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	FHitResult Hit;
	const bool bHit = !Anchor.Equals(View.Location) &&
		GetWorld()->SweepSingleByChannel(Hit, Anchor, View.Location, FQuat::Identity,
			ECC_Pawn, FCollisionShape::MakeSphere(Radius), Params, Responses);
	if (bHit)
	{
		View.Location = Hit.bStartPenetrating ? Anchor : Hit.Location;
	}

	const double MaxNear = (Radius - 2.0) / CornerFactor;
	if (Near > MaxNear)
	{
		View.PerspectiveNearClipPlane = MaxNear;
		return true;
	}
	return bHit;
}

bool AArukielCharacter::IsUsingInteractionCamera() const
{
	return PrecisionAimCamera.IsValid() || bIsInspecting || bIsControllingGlobe || bIsControllingChessBoard ||
		FinalPuzzleInteraction->IsViewingBoard() || FinalPuzzleInteraction->IsViewingLens();
}

bool AArukielCharacter::IsFirstPersonEquipmentObstructed(const FVector& ViewLocation) const
{
	if (!FirstPersonCamera)
	{
		return false;
	}

	const FVector End = ViewLocation + FirstPersonCamera->GetForwardVector() * 55.f +
		FirstPersonCamera->GetRightVector() * 15.f - FirstPersonCamera->GetUpVector() * 12.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FirstPersonEquipment), false, this);
	return GetWorld()->SweepTestByChannel(ViewLocation, End, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeSphere(7.f), Params);
}

void AArukielCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!IsLocallyControlled()){
		return;
	}

	UpdatePrecisionAimView();

	if (bIsControllingChessBoard && !ControlledChessBoard.IsValid())
	{
		ServerEndChessBoardControl();
		CloseChessBoardView();
	}

	if (bIsControllingGlobe)
	{
		if (AConstellationGlobe* Globe = ControlledGlobe.Get())
		{
			if (!GlobeClueWidget && !Globe->GetAlignedTracePattern().IsNone())
			{
				if (APlayerController* PC = Cast<APlayerController>(GetController()))
				{
					if (UMagicPatternWidget* Clue = CreateWidget<UMagicPatternWidget>(PC))
					{
						if (Clue->OpenClue(Globe))
						{
							GlobeClueWidget = Clue;
						}
					}
				}
			}
		}
		else
		{
			StopGlobeControl();
		}
	}

	// 상호작용 안내 UI 갱신
	UpdateInteractionPrompt();
}

void AArukielCharacter::Move(const FInputActionValue& Value)
{
	if (!IsLocallyControlled() || !Controller || bIsInspecting)
	{
		return;
	}

	if (bIsControllingChessBoard || FinalPuzzleInteraction->IsViewingBoard() || FinalPuzzleInteraction->IsViewingLens())
	{
		return;
	}

	const FVector2D Input = Value.Get<FVector2D>();

	//수정구슬을 조작하는 동안 좌우 회전 입력 전달
	if (bIsControllingGlobe)
	{
		if (AConstellationGlobe* Globe = ControlledGlobe.Get())
		{
			SendGlobeRotationInput(Input);
		}

		return;
	}

	//발사기를 조작하는 동안 좌우 회전 입력 전달
	if (ALightEmitter* Emitter = ControlledEmitter.Get())
	{
		SendEmitterTurnInput(Input.X);
		return;
	}

	//거울 조작하는 동안 좌우 회전 입력 전달
	if (ControlledMirror.IsValid())
	{
		SendMirrorInput(Input);

		return;
	}

	const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	AddMovementInput(Forward, Input.Y);
	AddMovementInput(Right, Input.X);
}

void AArukielCharacter::MoveChessPiece(const FInputActionValue& Value)
{
	// 최종 퍼즐 격자판 탑뷰 이동
	if (IsLocallyControlled() &&
		(FinalPuzzleInteraction->HandleLensSelection(Value.Get<FVector2D>()) ||
		 FinalPuzzleInteraction->HandleBoardInput(Value.Get<FVector2D>())))
	{
		return;
	}

	const AConstellationChessBoard* Board = ControlledChessBoard.Get();
	const AMSAPlayerState* MSAState = GetPlayerState<AMSAPlayerState>();
	if (!IsLocallyControlled() || !bIsControllingChessBoard || !Board || !MSAState)
	{
		return;
	}

	//선택한 역할에 해당하는 축만 서버에 한 칸 이동으로 전달
	const EPlayerWorld PlayerWorld = MSAState->GetPlayerWorld();
	const FVector2D Input = Value.Get<FVector2D>();
	if (PlayerWorld == EPlayerWorld::Reality && FMath::Abs(Input.Y) >= 0.5f)
	{
		ServerMoveChessPiece(FIntPoint(Input.Y > 0.0f ? -1 : 1, 0));
	}
	else if (PlayerWorld == EPlayerWorld::Mirror && FMath::Abs(Input.X) >= 0.5f)
	{
		ServerMoveChessPiece(FIntPoint(0, Input.X > 0.0f ? 1 : -1));
	}
}

void AArukielCharacter::CloseChessBoardView()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		AActor* PreviousTarget = PreviousChessViewTarget.Get();
		PC->SetViewTargetWithBlend(PreviousTarget ? PreviousTarget : this, 0.25f);
	}

	PreviousChessViewTarget.Reset();
	ControlledChessBoard.Reset();
	bIsControllingChessBoard = false;

	// 체스판 조작 종료 → 인벤토리 UI 복원 알림
	if (IsLocallyControlled()){
		OnChessBoardControlEnded();
	}
}

void AArukielCharacter::ServerBeginChessBoardControl_Implementation(AConstellationChessBoard* Board)
{
	ServerControlledChessBoard.Reset();

	const AMSAPlayerState* MSAState = GetPlayerState<AMSAPlayerState>();
	if (!IsValid(Board) || !MSAState || !FirstPersonCamera ||
		Board->GetBoardWorld() == EPlayerWorld::Unassigned ||
		Board->GetBoardWorld() != MSAState->GetPlayerWorld())
	{
		ClientRejectChessBoardControl(Board);
		return;
	}

	//서버에서도 조작할 판이 시야와 상호작용 범위에 있는지 확인
	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector End = Start + GetBaseAimRotation().Vector() * 300.0f;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params) ||
		Hit.GetActor() != Board)
	{
		ClientRejectChessBoardControl(Board);
		return;
	}

	ServerControlledChessBoard = Board;
}

void AArukielCharacter::ServerMoveChessPiece_Implementation(FIntPoint ViewDelta)
{
	AConstellationChessBoard* Board = ServerControlledChessBoard.Get();
	const AMSAPlayerState* MSAState = GetPlayerState<AMSAPlayerState>();
	if (Board && MSAState && Board->GetBoardWorld() == MSAState->GetPlayerWorld())
	{
		Board->TryMove(MSAState->GetPlayerWorld(), ViewDelta);
	}
}

void AArukielCharacter::ResetChessBoard()
{
	if (IsLocallyControlled() && bIsControllingChessBoard && ControlledChessBoard.IsValid())
	{
		ServerResetChessBoard();
	}
}

void AArukielCharacter::ServerResetChessBoard_Implementation()
{
	AConstellationChessBoard* Board = ServerControlledChessBoard.Get();
	const AMSAPlayerState* State = GetPlayerState<AMSAPlayerState>();
	if (!IsValid(Board) || !State || State->GetPlayerWorld() == EPlayerWorld::Unassigned ||
		Board->GetBoardWorld() != State->GetPlayerWorld() || !FirstPersonCamera ||
		FVector::DistSquared(FirstPersonCamera->GetComponentLocation(), Board->GetActorLocation()) > FMath::Square(450.f))
	{
		return;
	}

	Board->ResetProgress();
}

void AArukielCharacter::ServerEndChessBoardControl_Implementation()
{
	ServerControlledChessBoard.Reset();
}

void AArukielCharacter::ClientRejectChessBoardControl_Implementation(AConstellationChessBoard* Board)
{
	//이미 나갔거나 다른 판을 보는 중이면 현재 카메라를 유지
	if (bIsControllingChessBoard && ControlledChessBoard.Get() == Board)
	{
		CloseChessBoardView();
	}
}

void AArukielCharacter::Look(const FInputActionValue& Value)
{
	if (!IsLocallyControlled() || !Controller || bIsInspecting || bIsControllingGlobe)
	{
		return;
	}

	if (bIsControllingChessBoard || FinalPuzzleInteraction->IsViewingBoard() || FinalPuzzleInteraction->IsViewingLens())
	{
		return;
	}

	const FVector2D Input = Value.Get<FVector2D>();
	AddControllerYawInput(Input.X);
	AddControllerPitchInput(Input.Y);
}

void AArukielCharacter::Interact() {
	if (PostClearDuel->IsDuelMode())
	{
		return;
	}
	if (const AMSAPlayerController* PC = Cast<AMSAPlayerController>(GetController()); PC && PC->HasDiaryOverlay())
	{
		return;
	}
	if (CapturedBookClue)
	{
		StopInspect();
		return;
	}

	// 책 UI가 열려 있다면 E키로 닫기
	if (bIsBookClueOpen)
	{
		CloseBookClue();
		return;
	}

	//최종 퍼즐 탑뷰 종료
	if (FinalPuzzleInteraction->IsViewingLens())
	{
		FinalPuzzleInteraction->UseSelectedLensSlot();
		return;
	}

	if (FinalPuzzleInteraction->IsViewingBoard())
	{
		FinalPuzzleInteraction->EndBoardView();
		return;
	}

	if (bIsInspecting)
	{
		const AActor* InspectActor = CurrentInspectActor.Get();
		if (InspectActor && InspectActor->ActorHasTag(TEXT("MagicBook")))
		{
			StopInspect();
		}
		return;
	}

	if (!IsLocallyControlled() || !FirstPersonCamera) {
		return;
	}

	//탑뷰 종료에는 체스판을 다시 조준할 필요X
	if (bIsControllingChessBoard)
	{
		ServerEndChessBoardControl();
		CloseChessBoardView();
		return;
	}

	//이미 발사지를 조작 중이라면 상호작용 키로 조작을 종료
	if (ControlledEmitter.IsValid())
	{
		StopEmitterControl();
		return;
	}

	if (ControlledMirror.IsValid())
	{
		StopMirrorControl();
		return;
	}

	if (bIsControllingGlobe)
	{
		StopGlobeControl();
		return;
	}

	// 1. 카메라 위치
	FVector Start = FirstPersonCamera->GetComponentLocation();

	// 2. 카메라가 바라보는 방향
	FVector Forward = FirstPersonCamera->GetForwardVector();

	// 3. Line Trace 종료 위치 (300cm)
	FVector End = Start + (Forward * 300.0f);

	// 4. 충돌 결과 저장
	FHitResult HitResult;

	// 5. 자기 자신은 충돌 검사에서 제외
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	// 6. Line Trace 실행
	bool bHit = GetWorld()->LineTraceSingleByChannel(
		HitResult,
		Start,
		End,
		ECC_Visibility,
		Params
	);

	// 8. 감지된 액터 확인
	if (!bHit)
	{
		HitResult.TraceStart = Start;
		HitResult.TraceEnd = End;
		if (FinalPuzzleInteraction->TryInteract(HitResult))
		{
			StopLightMagic();
			return;
		}
	}

	if (bHit && HitResult.GetActor()){

		AActor* HitActor = HitResult.GetActor();
		const AMSAPlayerState* State = GetPlayerState<AMSAPlayerState>();
		if (HitActor->IsA<ATornDiaryPage>() && State && State->GetPlayerWorld() == EPlayerWorld::Reality)
		{
			ServerInteractWithDiaryTarget();
			return;
		}
		if (State && State->HasReadAllDiaryPages())
		{
			for (TActorIterator<AFinalPuzzleController> It(GetWorld()); It; ++It)
			{
				if (It->CanOfferDiaryChoice(*State, HitActor))
				{
					ServerInteractWithDiaryTarget();
					return;
				}
			}
		}

		// 아이템을 바라보고 E키를 누르면 획득 요청
		if (APickupItem* Pickup = Cast<APickupItem>(HitActor))
		{
			ServerPickupItem(Pickup);
			return;
		}

		//최종 퍼즐 격자판·렌즈 슬롯 (영사기 본체는 아래 영사기 조작)
		if (FinalPuzzleInteraction->TryInteract(HitResult))
		{
			StopLightMagic();
			return;
		}

		if (AReversedMessagePuzzle* ReversedPuzzle =
			AReversedMirrorMessagePuzzle::FindInteractionTarget(GetWorld(), HitResult))
		{
			ServerInteractWithReversedPuzzle(ReversedPuzzle);
			return;
		}
		
		if (AArrowBookshelfPuzzle* Puzzle =
			Cast<AArrowBookshelfPuzzle>(HitActor))
		{
			ServerInteractWithBookshelf(Puzzle);
			return;
		}

		// 1. 영사기인지 확인
		if (ALightEmitter* Emitter = Cast<ALightEmitter>(HitActor)){

			//렌즈 상호작용에서는 캐릭터를 회전 조작 상태로 전환안함
			if (Emitter->CanInteractWithLens(HitResult))
			{
				ServerBeginEmitterControl(Emitter, true);
				return;
			}

			ControlledEmitter = Emitter;

			GetCharacterMovement()->StopMovementImmediately();
			ConsumeMovementInputVector();

			LastSentEmitterTurnInput = 0.f;
			ServerBeginEmitterControl(Emitter, false);
			return;
		}

		// 2. 거울인지 확인
		if (ALightMirror* Mirror = Cast<ALightMirror>(HitActor))
		{
			if (Mirror->IsStand(HitResult.GetComponent()) || Mirror->IsMirrorSurface(HitResult.GetComponent()))
			{
				ServerInteractWithMirror(Mirror);
			}
			return;
		}

		//3. 조사모드 보다 먼저 조작 처리
		if (AConstellationGlobe* Globe = Cast<AConstellationGlobe>(HitActor))
		{
			APlayerController* PC = Cast<APlayerController>(GetController());
			if (!PC)
			{
				return;
			}

			//현재 화면 대상을 저장하고 조작 상태로 전환
			PreviousGlobeViewTarget = PC->GetViewTarget();
			ControlledGlobe = Globe;
			bIsControllingGlobe = true;

			//관측중 캐릭터가 움직이지 않음
			GetCharacterMovement()->StopMovementImmediately();
			ConsumeMovementInputVector();

			//지팡이를 사용 중이었다면 관측 전에 종료
			StopLightMagic();
			LastSentGlobeRotationInput = FVector2D::ZeroVector;
			Globe->SetObservationActive(true);

			//수정구슬 액터의 ObservationCamera를 관측 화면 사용
			PC->SetViewTargetWithBlend(Globe, 0.25f);

			// 수정 구슬 조작 시작 → UI 알림
			OnGlobeControlStarted();

			ServerBeginGlobeControl(Globe);
			return;
		}

		//체스판을 감지하면 E를 누른 플레이어만 탑뷰로 전환
		if (AConstellationChessBoard* ChessBoard = Cast<AConstellationChessBoard>(HitActor))
		{
			const AMSAPlayerState* MSAState = GetPlayerState<AMSAPlayerState>();
			APlayerController* PC = Cast<APlayerController>(GetController());
			const EPlayerWorld BoardWorld = ChessBoard->GetBoardWorld();
			if (!PC || !MSAState || BoardWorld == EPlayerWorld::Unassigned ||
				BoardWorld != MSAState->GetPlayerWorld())
			{
				return;
			}

			//카메라 전환은 이 판을 조작하는 플레이어에게만 적용
			PreviousChessViewTarget = PC->GetViewTarget();
			ControlledChessBoard = ChessBoard;
			bIsControllingChessBoard = true;
			GetCharacterMovement()->StopMovementImmediately();
			ConsumeMovementInputVector();
			StopLightMagic();
			PC->SetViewTargetWithBlend(ChessBoard, 0.25f);

			// 체스판 조작 시작 → 인벤토리 UI 알림
			OnChessBoardControlStarted();

			ServerBeginChessBoardControl(ChessBoard);
			return;
		}

		if (AMagicPatternBoard* Board = Cast<AMagicPatternBoard>(HitActor))
		{
			//해금된 판만 열기, 이미 화면에 떠 있으면 중복 생성 안함
			if (!Board->CanInteract() || (IsValid(MagicPatternWidget) && MagicPatternWidget->IsInViewport()))
			{
				return;
			}

			APlayerController* PC = Cast<APlayerController>(GetController());
			if (!PC || !PC->IsLocalController())
			{
				return;
			}

			//Class Defaults에서 지정한 디자인을 가져오기
			UClass* WidgetClass = MagicPatternWidgetClass.Get();

			if (!WidgetClass)
			{
				//디자인을 아직 지정하지 않았다면 기본 UI를 사용
				WidgetClass = UMagicPatternWidget::StaticClass();
			}

			//E를 누른 플레이어를 소유자로 지정
			MagicPatternWidget = CreateWidget<UMagicPatternWidget>(PC, WidgetClass);

			if (MagicPatternWidget && !MagicPatternWidget->OpenBoard(Board))
			{
				MagicPatternWidget = nullptr;
			}

			return;
		}

		// 4. 조사 가능한 오브젝트인지 확인
		if (HitActor->ActorHasTag(TEXT("Inspectable"))){
			CurrentInspectActor = HitActor;

			StartInspect();
			return;
		}
	}
}

void AArukielCharacter::StartLightMagic(){
	if (const AMSAPlayerController* PC = Cast<AMSAPlayerController>(GetController()); PC && PC->HasDiaryOverlay())
	{
		return;
	}

	if (PostClearDuel->IsDuelMode())
	{
		PostClearDuel->SetBeamHeld(true);
		return;
	}

	if (bIsLightMagicActive || bIsInspecting || bIsControllingGlobe || bIsControllingChessBoard || FinalPuzzleInteraction->IsViewingLens()){
		return;
	}

	bIsLightMagicActive = true;
	if (UPlayerLightMagicVFXComponent* MagicVFX = FindComponentByClass<UPlayerLightMagicVFXComponent>())
	{
		MagicVFX->BeginCast();
	}
	else
	{
		FinalPuzzleInteraction->SetLightInput(true);
		if (LightMagicSpotLight){
			LightMagicSpotLight->SetVisibility(true);
		}
	}

	OnLightMagicAnimationStarted();
}

void AArukielCharacter::StopLightMagic(){
	if (PostClearDuel->IsDuelMode() && !bIsLightMagicActive)
	{
		PostClearDuel->SetBeamHeld(false);
		return;
	}

	if (UPlayerLightMagicVFXComponent* MagicVFX = FindComponentByClass<UPlayerLightMagicVFXComponent>())
	{
		MagicVFX->EndCast();
	}
	else
	{
		FinalPuzzleInteraction->SetLightInput(false);
		if (LightMagicSpotLight){
			LightMagicSpotLight->SetVisibility(false);
		}
	}
	bIsLightMagicActive = false;

	OnLightMagicAnimationStopped();
}

void AArukielCharacter::StopMoveInput(const FInputActionValue& Value)
{
	//키를 놓은뒤 계속 회전 방지
	if (ALightEmitter* Emitter = ControlledEmitter.Get())
	{
		SendEmitterTurnInput(0.f);
	}

	if (ControlledMirror.IsValid())
	{
		SendMirrorInput(FVector2D::ZeroVector);
	}

	if (AConstellationGlobe* Globe = ControlledGlobe.Get())
	{
		SendGlobeRotationInput(FVector2D::ZeroVector);
	}
}

void AArukielCharacter::StopEmitterControl()
{
	ClosePrecisionAimView();
	if (HasAuthority())
	{
		// 서버에서는 캐릭터 제거 시에도 영사기 입력 정리
		ServerEndEmitterControl_Implementation();
	}
	else if (IsLocallyControlled() && ControlledEmitter.IsValid())
	{
		ServerEndEmitterControl();
	}

	ControlledEmitter.Reset();
	EmitterTurnInput = 0.f;
	LastSentEmitterTurnInput = 0.f;

	HideProjectorControlGuide();
}

void AArukielCharacter::ReleaseFinalPuzzleInput()
{
	StopLightMagic();
	StopEmitterControl();
	if (FinalPuzzleInteraction->IsViewingLens())
	{
		FinalPuzzleInteraction->EndLensView();
	}
	if (FinalPuzzleInteraction->IsViewingBoard())
	{
		FinalPuzzleInteraction->EndBoardView();
	}
}

void AArukielCharacter::StartInspect(){
	if (bIsInspecting){
		return;
	}

	// 빛 마법 사용 중이라면 종료
	if (bIsLightMagicActive){
		StopLightMagic();
	}

	bIsInspecting = true;

	// 현재 조사 대상 확인
	if (AActor* InspectActor = CurrentInspectActor.Get()){
		const bool bReversal = InspectActor->ActorHasTag(TEXT("Reversal"));
		if (InspectActor->ActorHasTag(TEXT("MagicBook")) &&
			(bReversal || InspectActor->ActorHasTag(TEXT("Copy"))))
		{
			if (APlayerController* PC = Cast<APlayerController>(Controller))
			{
				CapturedBookClue = CreateWidget<UReversedMirrorClueView>(PC);
				if (CapturedBookClue && CapturedBookClue->OpenCapturedBook(bReversal))
				{
					return;
				}
				CapturedBookClue = nullptr;
			}
		}
		// 블루프린트에 조사 시작 알림
		OnInspectStarted(InspectActor);
	}
}

void AArukielCharacter::StopInspect()
{
	if (!bIsInspecting)
	{
		return;
	}

	bIsInspecting = false;

	// 현재 조사 대상 참조 해제
	CurrentInspectActor.Reset();

	if (CapturedBookClue)
	{
		CapturedBookClue->Close();
		CapturedBookClue = nullptr;
		return;
	}

	// 블루프린트에 조사 종료 알림
	OnInspectEnded();
}

void AArukielCharacter::StopMirrorControl()
{
	ClosePrecisionAimView();
	if (HasAuthority())
	{
		ServerEndMirrorControl_Implementation();
	}
	else if (IsLocallyControlled() && ControlledMirror.IsValid())
	{
		ServerEndMirrorControl();
	}

	ControlledMirror.Reset();
	MirrorTurnInput = FVector2D::ZeroVector;
	LastSentMirrorInput = FVector2D::ZeroVector;

	HideMirrorControlGuide();
}

void AArukielCharacter::ClientBeginMirrorControl_Implementation(ALightMirror* Mirror)
{
	if (!IsValid(Mirror) || bIsInspecting || bIsControllingGlobe ||
		bIsControllingChessBoard || ControlledEmitter.IsValid() || FinalPuzzleInteraction->IsViewingBoard() || FinalPuzzleInteraction->IsViewingLens())
	{
		ServerEndMirrorControl();
		return;
	}

	ControlledMirror = Mirror;
	MirrorTurnInput = FVector2D::ZeroVector;
	LastSentMirrorInput = FVector2D::ZeroVector;
	GetCharacterMovement()->StopMovementImmediately();
	ConsumeMovementInputVector();

	ShowMirrorControlGuide();
}

void AArukielCharacter::SendMirrorInput(const FVector2D& Input)
{
	if (!IsLocallyControlled() || !ControlledMirror.IsValid())
	{
		return;
	}

	MirrorTurnInput = Input;
	const FVector2D ScaledInput = PrecisionAimCamera.IsValid() ? Input * 0.25 : Input;
	if (!LastSentMirrorInput.Equals(ScaledInput))
	{
		LastSentMirrorInput = ScaledInput;
		ServerSetMirrorInput(ScaledInput);
	}
}

void AArukielCharacter::ServerSetMirrorInput_Implementation(const FVector2D& Input)
{
	if (ALightMirror* Mirror = ServerControlledMirror.Get())
	{
		Mirror->SetRotationInput(this, Input);
	}
}

void AArukielCharacter::ServerEndMirrorControl_Implementation()
{
	if (ALightMirror* Mirror = ServerControlledMirror.Get())
	{
		Mirror->EndControl(this);
	}
	ServerControlledMirror.Reset();
}

void AArukielCharacter::StopGlobeControl()
{
	// 서버의 캐릭터가 제거될 때도 입력 정리
	if (HasAuthority())
	{
		ServerEndGlobeControl_Implementation();
	}
	else if (IsLocallyControlled() && ControlledGlobe.IsValid())
	{
		ServerEndGlobeControl();
	}

	if (!bIsControllingGlobe)
	{
		return;
	}

	if (AConstellationGlobe* Globe = ControlledGlobe.Get())
	{
		Globe->SetObservationActive(false);
	}

	APlayerController* PC =
		Cast<APlayerController>(GetController());

	if (PC && PC->IsLocalController())
	{
		AActor* RestoreTarget = PreviousGlobeViewTarget.Get();

		PC->SetViewTargetWithBlend(
			RestoreTarget ? RestoreTarget : this,
			0.f
		);
	}

	if (GlobeClueWidget)
	{
		GlobeClueWidget->RemoveFromParent();
		GlobeClueWidget = nullptr;
	}

	ControlledGlobe.Reset();
	PreviousGlobeViewTarget.Reset();
	LastSentGlobeRotationInput = FVector2D::ZeroVector;
	bIsControllingGlobe = false;

	// 수정 구슬 조작 종료 → UI 알림
	if (IsLocallyControlled())
	{
		OnGlobeControlEnded();
	}
}


void AArukielCharacter::UpdateInteractionPrompt()
{
	if (!FirstPersonCamera || !GetWorld())
	{
		return;
	}

	bool bShouldShow = false;
	bool bCanInteract = false;
	FText PromptText = FText::GetEmpty();

	// 조사 또는 퍼즐 조작 중에는 안내 UI 숨김
	const AMSAPlayerController* PC = Cast<AMSAPlayerController>(GetController());
	const bool bIsBusy =
		(PC && PC->HasDiaryOverlay()) ||
		bIsInspecting ||
		ControlledEmitter.IsValid() ||
		ControlledMirror.IsValid() ||
		bIsControllingGlobe ||
		bIsControllingChessBoard ||
		bIsBookClueOpen ||
		FinalPuzzleInteraction->IsViewingBoard() ||
		(MagicPatternWidget && MagicPatternWidget->IsInViewport()) ||
		(TutorialPuzzleWidget && TutorialPuzzleWidget->IsInViewport()) ||
		(NativeBookshelfView && NativeBookshelfView->IsInViewport());

	if (FinalPuzzleInteraction->IsViewingLens())
	{
		bShouldShow = true;
		PromptText = FText::Format(
			NSLOCTEXT("FinalPuzzle", "LensViewControls", "렌즈 슬롯 {0}  |  A/D 선택  |  E 장착/분리  |  P 닫기"),
			FText::AsNumber(FinalPuzzleInteraction->GetSelectedLensSlot() + 1));
	}
	else if (bIsControllingChessBoard && ControlledChessBoard.IsValid() && (!PC || !PC->HasDiaryOverlay()))
	{
		PromptText = ControlledChessBoard->GetStatusPrompt();
		bShouldShow = !PromptText.IsEmpty();
	}
	else if (!bIsBusy && !PostClearDuel->IsDuelMode())
	{
		const FVector Start = FirstPersonCamera->GetComponentLocation();
		const FVector End =
			Start + FirstPersonCamera->GetForwardVector() * 300.0f;

		FHitResult HitResult;

		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);

		const bool bHit = GetWorld()->LineTraceSingleByChannel(
			HitResult,
			Start,
			End,
			ECC_Visibility,
			Params
		);

		if (!bHit)
		{
			HitResult.TraceStart = Start;
			HitResult.TraceEnd = End;
		}

		const AMSAPlayerState* State = GetPlayerState<AMSAPlayerState>();
		const EPlayerWorld WorldRole = State ? State->GetPlayerWorld() : EPlayerWorld::Unassigned;
		const UPrimitiveComponent* HitComponent = HitResult.GetComponent();
		AActor* HitActor = HitResult.GetActor();

		if (Cast<ATornDiaryPage>(HitActor) && WorldRole == EPlayerWorld::Reality)
		{
			PromptText = NSLOCTEXT("Diary", "ReadPage", "일기장 읽기");
		}
		else if (Cast<APickupItem>(HitActor))
		{
			PromptText = NSLOCTEXT("Interaction", "Pickup", "획득하기");
		}
		else if (const FText FinalPrompt = FinalPuzzleInteraction->GetInteractionPrompt(HitResult); !FinalPrompt.IsEmpty())
		{
			PromptText = FinalPrompt;
		}
		else if (IsValid(HitActor))
		{
			if (State && State->HasReadAllDiaryPages())
			{
				for (TActorIterator<AFinalPuzzleController> It(GetWorld()); It; ++It)
				{
					if (It->CanOfferDiaryChoice(*State, HitActor))
					{
						PromptText = NSLOCTEXT("Diary", "MakeChoice", "마지막 선택");
						break;
					}
				}
			}
			if (!PromptText.IsEmpty())
			{
				bCanInteract = true;
			}
			else if (HitActor->ActorHasTag(TEXT("Inspectable")))
			{
				PromptText = NSLOCTEXT("Interaction", "Inspect", "조사하기");
			}
			else if (const AArrowBookshelfPuzzle* Shelf = Cast<AArrowBookshelfPuzzle>(HitActor))
			{
				if (!Shelf->IsSolved() && HitComponent)
				{
					if (WorldRole == EPlayerWorld::Mirror && Shelf->IsInputComponent(HitComponent))
					{
						PromptText = NSLOCTEXT("Interaction", "EnterBookshelf", "화살표 입력하기");
					}
					else
					{
						const FString Prefix = WorldRole == EPlayerWorld::Reality ? TEXT("RealityBook") : TEXT("MirrorBook");
						if (WorldRole != EPlayerWorld::Unassigned && HitComponent->ComponentTags.ContainsByPredicate(
							[&Prefix](const FName& Tag) { return Tag.ToString().StartsWith(Prefix); }))
						{
							PromptText = NSLOCTEXT("Interaction", "ReadClue", "힌트 읽기");
						}
					}
				}
			}
			else if (const AReversedMessagePuzzle* Puzzle =
				AReversedMirrorMessagePuzzle::FindInteractionTarget(GetWorld(), HitResult))
			{
				const AReversedMirrorMessagePuzzle* MiniPuzzle = Cast<AReversedMirrorMessagePuzzle>(Puzzle);
				if (WorldRole == EPlayerWorld::Reality && (MiniPuzzle || !Puzzle->IsSolved()) &&
					(MiniPuzzle ? MiniPuzzle->MatchesInteraction(HitResult, true) : Puzzle->IsRealityComponent(HitComponent)))
				{
					PromptText = NSLOCTEXT("Interaction", "ReadClue", "힌트 읽기");
				}
				else if (WorldRole == EPlayerWorld::Mirror && !Puzzle->IsSolved() &&
					(MiniPuzzle ? MiniPuzzle->MatchesInteraction(HitResult, false) : Puzzle->IsMirrorComponent(HitComponent)))
				{
					PromptText = NSLOCTEXT("Interaction", "EnterLetters", "문자 입력하기");
				}
			}
			else if (const ALightEmitter* Emitter = Cast<ALightEmitter>(HitActor))
			{
				if (Emitter->CanInteractWithLens(HitResult))
				{
					PromptText = NSLOCTEXT("Interaction", "UseLens", "렌즈 조작하기");
				}
				else if (Emitter->CanControlAim())
				{
					PromptText = NSLOCTEXT("Interaction", "AimProjector", "영사기 조작하기");
				}
				else if (WorldRole == EPlayerWorld::Reality)
				{
					PromptText = NSLOCTEXT("Interaction", "EnterProjectorSymbol", "문양 입력하기");
				}
			}
			else if (const ALightMirror* Mirror = Cast<ALightMirror>(HitActor))
			{
				if (!Mirror->IsControlled() && (Mirror->IsStand(HitComponent) || Mirror->IsMirrorSurface(HitComponent)))
				{
					if (Mirror->IsMirrorAttached())
					{
						PromptText = NSLOCTEXT("Interaction", "AimMirror", "거울 조작하기");
					}
					else if (const UInventoryComponent* Inventory = FindComponentByClass<UInventoryComponent>();
						Inventory && Inventory->HasItem(TEXT("Mirror")))
					{
						PromptText = NSLOCTEXT("Interaction", "AttachMirror", "거울 끼우기");
					}
				}
			}
			else if (Cast<AConstellationGlobe>(HitActor))
			{
				PromptText = NSLOCTEXT("Interaction", "ObserveGlobe", "수정구슬 관찰하기");
			}
			else if (const AConstellationChessBoard* ChessBoard = Cast<AConstellationChessBoard>(HitActor))
			{
				if (WorldRole != EPlayerWorld::Unassigned && ChessBoard->GetBoardWorld() == WorldRole)
				{
					PromptText = NSLOCTEXT("Interaction", "EnterGrid", "격자판 조작하기");
				}
			}
			else if (const AMagicPatternBoard* Board = Cast<AMagicPatternBoard>(HitActor); Board && Board->CanInteract())
			{
				PromptText = NSLOCTEXT("Interaction", "DrawConstellation", "별자리 그리기");
			}
		}
		bShouldShow = !PromptText.IsEmpty();
		bCanInteract = bShouldShow;
	}

	// 표시 상태가 달라지거나 안내 문구가 변경되면 UI 갱신
	static const FText EmptyText = FText::GetEmpty();

	if (bInteractionPromptVisible != bShouldShow ||
		(bShouldShow && !PromptText.EqualTo(LastInteractionPromptText)))
	{
		bInteractionPromptVisible = bShouldShow;
		LastInteractionPromptText = bShouldShow ? PromptText : EmptyText;

		OnInteractionPromptChanged(
			bInteractionPromptVisible,
			LastInteractionPromptText
		);
	}

	// 조준점 색상 변경 알림
	OnCrosshairInteractableChanged(bCanInteract);
}

void AArukielCharacter::TogglePauseMenu()
{
	if (!IsLocallyControlled())
	{
		return;
	}

	if (CapturedBookClue)
	{
		StopInspect();
		return;
	}

	// 책 UI가 열려 있다면 일시정지 대신 책 UI 닫기
	if (bIsBookClueOpen)
	{
		CloseBookClue();
		return;
	}


	if (bIsLightMagicActive)
	{
		StopLightMagic();
	}

	if (AMSAPlayerController* PC = Cast<AMSAPlayerController>(GetController()))
	{
		PC->HideClearNotification();
	}
	OnPauseMenuRequested();
}

void AArukielCharacter::ServerBeginEmitterControl_Implementation(
	ALightEmitter* Emitter,
	bool bLensInteraction
)
{
	if (!IsValid(Emitter) || (bLensInteraction && Emitter->bFinalPuzzleManaged) || !FirstPersonCamera || !GetWorld())
	{
		ClientRejectEmitterControl(Emitter);
		return;
	}

	const AMSAPlayerState* MSAState =
		GetPlayerState<AMSAPlayerState>();

	//최종 퍼즐 거울 영사기는 거울 플레이어가 조작
	const EPlayerWorld ControlWorld = Emitter->bFinalPuzzleManaged && Emitter->bFinalMirrorSide
		? EPlayerWorld::Mirror : EPlayerWorld::Reality;

	if (!MSAState ||
		(!bLensInteraction && MSAState->GetPlayerWorld() != ControlWorld))
	{
		ClientRejectEmitterControl(Emitter);
		return;
	}

	const FVector Start =
		FirstPersonCamera->GetComponentLocation();

	const FVector End =
		Start + GetBaseAimRotation().Vector() * 300.f;

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	FHitResult Hit;

	if (!GetWorld()->LineTraceSingleByChannel(
		Hit,
		Start,
		End,
		ECC_Visibility,
		Params
	) || Hit.GetActor() != Emitter)
	{
		ClientRejectEmitterControl(Emitter);
		return;
	}

	//거리와 대상이 서버에서도 확인된 뒤에만 렌즈 상태를 변경
	if (bLensInteraction)
	{
		Emitter->InteractWithLens(Hit);
		return;
	}

	if (!Emitter->CanControlAim())
	{
		ServerTutorialEmitter = Emitter;
		ClientOpenTutorialPuzzle(Emitter);
		return;
	}

	if (Emitter->CanInteractWithLens(Hit))
	{
		ClientRejectEmitterControl(Emitter);
		return;
	}

	ServerEndEmitterControl_Implementation();

	ServerControlledEmitter = Emitter;
	Emitter->BeginControl();

	// 실제 영사기 회전 조작이 시작된 경우에만 UI 표시
	ClientShowProjectorControlGuide();
}

void AArukielCharacter::ClientOpenTutorialPuzzle_Implementation(ALightEmitter* Emitter)
{
	ClientRejectEmitterControl_Implementation(Emitter);
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !PC->IsLocalController() || !IsValid(Emitter))
	{
		return;
	}

	//기존 튜토리얼 UI의 디자인과 버튼을 사용
	const FSoftClassPath WidgetPath(TEXT("/Game/UI/WBP_TutorialPuzzle.WBP_TutorialPuzzle_C"));
	if (UClass* WidgetClass = WidgetPath.TryLoadClass<UTutorialPuzzleWidget>())
	{
		TutorialPuzzleWidget = CreateWidget<UTutorialPuzzleWidget>(PC, WidgetClass);
		if (TutorialPuzzleWidget)
		{
			TutorialPuzzleWidget->Open(Emitter);
		}
	}
}

void AArukielCharacter::ServerSubmitTutorialSymbol_Implementation(ALightEmitter* Emitter, FName Symbol)
{
	const AMSAPlayerState* State = GetPlayerState<AMSAPlayerState>();
	if (!IsValid(Emitter) || ServerTutorialEmitter.Get() != Emitter || !State ||
		State->GetPlayerWorld() != EPlayerWorld::Reality ||
		FVector::DistSquared(GetActorLocation(), Emitter->GetActorLocation()) > FMath::Square(450.f))
	{
		return;
	}

	const bool bCorrect = Emitter->SubmitTutorialSymbol(Symbol) || Emitter->CanControlAim();
	if (bCorrect)
	{
		ServerTutorialEmitter.Reset();
	}
	ClientReceiveTutorialResult(Emitter, bCorrect);
}

void AArukielCharacter::ClientReceiveTutorialResult_Implementation(ALightEmitter* Emitter, bool bCorrect)
{
	if (IsValid(Emitter) && IsValid(TutorialPuzzleWidget) && TutorialPuzzleWidget->IsInViewport())
	{
		TutorialPuzzleWidget->ShowResult(bCorrect);
	}
}

void AArukielCharacter::ServerSetEmitterTurnInput_Implementation(
	float Value
)
{
	if (!FMath::IsFinite(Value))
	{
		return;
	}

	if (ALightEmitter* Emitter = ServerControlledEmitter.Get())
	{
		Emitter->SetTurnInput(FMath::Clamp(Value, -1.f, 1.f));
	}
}

void AArukielCharacter::ServerEndEmitterControl_Implementation()
{
	if (ALightEmitter* Emitter = ServerControlledEmitter.Get())
	{
		Emitter->EndControl();
	}

	ServerControlledEmitter.Reset();
}

void AArukielCharacter::UpdatePrecisionAimView()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	ALightEmitter* Emitter = ControlledEmitter.Get();
	ALightMirror* Mirror = ControlledMirror.Get();
	const bool bMirrorView = IsValid(Mirror) && Mirror->IsMirrorAttached();
	const bool bWantsPrecision = PC && (IsValid(Emitter) || bMirrorView) &&
		(PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift));
	if (!bWantsPrecision)
	{
		if (PrecisionAimCamera.IsValid())
		{
			ClosePrecisionAimView();
			SendEmitterTurnInput(EmitterTurnInput);
			SendMirrorInput(MirrorTurnInput);
		}
		return;
	}

	ACameraActor* ExistingCamera = PrecisionAimCamera.Get();
	UArrowComponent* BeamOrigin = nullptr;
	FVector Location;
	FRotator Rotation;
	if (bMirrorView)
	{
		FVector RayOrigin, RayDirection;
		Mirror->GetPrecisionViewRay(RayOrigin, RayDirection);

		Location = RayOrigin + RayDirection * 65.0 + FVector::UpVector * 25.0;
		Rotation = RayDirection.Rotation();
		if (ExistingCamera)
		{
			ExistingCamera->SetActorLocationAndRotation(Location, Rotation);
			return;
		}
	}
	else
	{
		BeamOrigin = Emitter->GetBeamOrigin();
		if (ExistingCamera || !IsValid(BeamOrigin))
		{
			return;
		}

		Location = BeamOrigin->GetComponentLocation()
			- BeamOrigin->GetForwardVector() * 150.0 + BeamOrigin->GetUpVector() * 30.0;
		Rotation = BeamOrigin->GetComponentRotation();
	}

	ACameraActor* Camera = GetWorld()->SpawnActor<ACameraActor>(Location, Rotation);


	if (!Camera)
	{
		return;
	}

	if (BeamOrigin)
	{
		Camera->AttachToComponent(BeamOrigin, FAttachmentTransformRules::KeepWorldTransform);
	}
	Camera->GetCameraComponent()->SetFieldOfView(35.f);
	PreviousPrecisionViewTarget = PC->GetViewTarget();
	PrecisionAimCamera = Camera;
	PC->SetViewTargetWithBlend(Camera, 0.2f);
	SendEmitterTurnInput(EmitterTurnInput);
	SendMirrorInput(MirrorTurnInput);
}

void AArukielCharacter::ClosePrecisionAimView()
{
	if (ACameraActor* Camera = PrecisionAimCamera.Get())
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (PC->GetViewTarget() == Camera)
			{
				AActor* PreviousTarget = PreviousPrecisionViewTarget.Get();
				PC->SetViewTarget(PreviousTarget ? PreviousTarget : this);
			}
		}
		Camera->Destroy();
	}
	PrecisionAimCamera.Reset();
	PreviousPrecisionViewTarget.Reset();
}

void AArukielCharacter::SendEmitterTurnInput(float Value)
{
	if (!IsLocallyControlled() || !ControlledEmitter.IsValid() || !FMath::IsFinite(Value))
	{
		return;
	}


  
	EmitterTurnInput = FMath::Clamp(Value, -1.f, 1.f);
	const float ScaledInput = PrecisionAimCamera.IsValid() ? EmitterTurnInput * 0.25f : EmitterTurnInput;
	// 입력값이 변경된 경우에만 서버에 전달
	if (FMath::IsNearlyEqual(LastSentEmitterTurnInput,ScaledInput))
	{
		return;
	}

	LastSentEmitterTurnInput = ScaledInput;
	ServerSetEmitterTurnInput(ScaledInput);
}

void AArukielCharacter::ClientRejectEmitterControl_Implementation(
	ALightEmitter* Emitter
)
{
	if (ControlledEmitter.Get() == Emitter)
	{
		ClosePrecisionAimView();
		ControlledEmitter.Reset();
		EmitterTurnInput = 0.f;
		LastSentEmitterTurnInput = 0.f;

		HideProjectorControlGuide();
	}
}

void AArukielCharacter::ServerBeginGlobeControl_Implementation(
	AConstellationGlobe* Globe
)
{
	if (!IsValid(Globe) || !FirstPersonCamera || !GetWorld())
	{
		ClientRejectGlobeControl(Globe);
		return;
	}

	const AMSAPlayerState* MSAState =
		GetPlayerState<AMSAPlayerState>();

	if (!MSAState ||
		MSAState->GetPlayerWorld() != EPlayerWorld::Reality)
	{
		ClientRejectGlobeControl(Globe);
		return;
	}

	// 서버에서도 가까이 있는 구슬을 보고 있는지 확인
	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector End =
		Start + GetBaseAimRotation().Vector() * 300.f;

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	FHitResult Hit;

	if (!GetWorld()->LineTraceSingleByChannel(
		Hit,
		Start,
		End,
		ECC_Visibility,
		Params
	) || Hit.GetActor() != Globe)
	{
		ClientRejectGlobeControl(Globe);
		return;
	}

	ServerEndGlobeControl_Implementation();

	ServerControlledGlobe = Globe;
	Globe->BeginControl();
}

void AArukielCharacter::ServerSetGlobeRotationInput_Implementation(
	FVector2D Value
)
{
	if (!FMath::IsFinite(Value.X) || !FMath::IsFinite(Value.Y))
	{
		return;
	}

	if (AConstellationGlobe* Globe = ServerControlledGlobe.Get())
	{
		Globe->SetRotationInput(Value.GetClampedToMaxSize(1.f));
	}
}

void AArukielCharacter::ServerEndGlobeControl_Implementation()
{
	if (AConstellationGlobe* Globe = ServerControlledGlobe.Get())
	{
		Globe->EndControl();
	}

	ServerControlledGlobe.Reset();
}


void AArukielCharacter::SendGlobeRotationInput(
	const FVector2D& Value
)
{
	if (!IsLocallyControlled() || !ControlledGlobe.IsValid() ||
		!FMath::IsFinite(Value.X) || !FMath::IsFinite(Value.Y))
	{
		return;
	}

	const FVector2D Input = Value.GetClampedToMaxSize(1.f);

	if (LastSentGlobeRotationInput.Equals(Input))
	{
		return;
	}

	LastSentGlobeRotationInput = Input;
	ServerSetGlobeRotationInput(Input);
}

void AArukielCharacter::ClientRejectGlobeControl_Implementation(
	AConstellationGlobe* Globe
)
{
	if (ControlledGlobe.Get() == Globe)
	{
		StopGlobeControl();
	}
}

void AArukielCharacter::SubmitMagicPattern(
	AMagicPatternBoard* Board,
	const TArray<int32>& EnteredNodes
)
{
	if (!IsLocallyControlled())
	{
		return;
	}

	ServerSubmitMagicPattern(Board, EnteredNodes);
}

void AArukielCharacter::RequestStopInspect(){

	if (!IsLocallyControlled()){
		return;
	}

	StopInspect();
}

void AArukielCharacter::ServerSubmitMagicPattern_Implementation(
	AMagicPatternBoard* Board,
	const TArray<int32>& EnteredNodes
)
{
	const AMSAPlayerState* MSAState =
		GetPlayerState<AMSAPlayerState>();

	if (!IsValid(Board) || !FirstPersonCamera ||
		!MSAState ||
		MSAState->GetPlayerWorld() != EPlayerWorld::Mirror ||
		!Board->CanInteract() ||
		EnteredNodes.Num() < 2 ||
		EnteredNodes.Num() > FMath::Square(Board->GetGridSize()))
	{
		ClientReceiveMagicPatternResult(Board, false);
		return;
	}

	// 보드 중심과 카메라의 거리 검사
	// 상호작용 박스 크기를 고려해 450cm까지 허용
	const float DistanceSquared = FVector::DistSquared(
		FirstPersonCamera->GetComponentLocation(),
		Board->GetActorLocation()
	);

	if (DistanceSquared > FMath::Square(450.f))
	{
		ClientReceiveMagicPatternResult(Board, false);
		return;
	}

	const bool bSuccess = Board->SubmitPattern(EnteredNodes);
	if (bSuccess && !Board->HasGlobePattern() && !GrantPuzzleReward(FName(TEXT("Mirror"))))
	{
		const TSubclassOf<APickupItem> RewardClass = LoadClass<APickupItem>(
			nullptr, TEXT("/Game/Player/BP_PickupItem_Mirror.BP_PickupItem_Mirror_C"));
		if (RewardClass)
		{
			const FVector Start = FirstPersonCamera->GetComponentLocation();
			const FVector Forward = GetBaseAimRotation().Vector();
			const FVector End = Start + Forward * 80.0;
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(this);
			FHitResult Hit;
			const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
			const FVector SpawnLocation = bBlocked
				? Start + Forward * FMath::Max(0.0, static_cast<double>(Hit.Distance) - 15.0)
				: End;
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			GetWorld()->SpawnActor<APickupItem>(RewardClass, SpawnLocation, FRotator::ZeroRotator, SpawnParams);
		}
	}

	ClientReceiveMagicPatternResult(Board, bSuccess);
}

void AArukielCharacter::ClientReceiveMagicPatternResult_Implementation(
	AMagicPatternBoard* Board,
	bool bSuccess
)
{
	if (IsValid(MagicPatternWidget))
	{
		MagicPatternWidget->HandleSubmissionResult(
			Board,
			bSuccess
		);
	}
}

void AArukielCharacter::ServerInteractWithBookshelf_Implementation(
	AArrowBookshelfPuzzle* Puzzle
)
{
	if (!IsValid(Puzzle) || Puzzle->IsSolved() ||
		!FirstPersonCamera || !GetWorld())
	{
		return;
	}

	const AMSAPlayerState* MSAState =
		GetPlayerState<AMSAPlayerState>();

	if (!MSAState)
	{
		return;
	}

	const FVector Start =
		FirstPersonCamera->GetComponentLocation();

	const FVector End =
		Start + GetBaseAimRotation().Vector() * 300.f;

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	FHitResult Hit;

	if (!GetWorld()->LineTraceSingleByChannel(
		Hit,
		Start,
		End,
		ECC_Visibility,
		Params
	) || Hit.GetActor() != Puzzle)
	{
		return;
	}
	if (Puzzle->IsInputComponent(Hit.GetComponent()))
	{
		if (MSAState->GetPlayerWorld() == EPlayerWorld::Mirror)
		{
			ServerBookshelfSession = Puzzle;
			ClientOpenBookshelfInput(Puzzle);
		}

		return;
	}
	FString Message;

	const bool bHandled = Puzzle->ProcessInteraction(
		Hit.GetComponent(),
		MSAState->GetPlayerWorld(),
		Message
	);

	if (bHandled)
	{
		const UPrimitiveComponent* HitComponent = Hit.GetComponent();

		if (IsValid(HitComponent))
		{
			for (const FName& Tag : HitComponent->ComponentTags)
			{
				const FString TagString = Tag.ToString();

				if (TagString.StartsWith(TEXT("RealityBook")) ||
					TagString.StartsWith(TEXT("MirrorBook")))
				{
					// 책은 이미지 UI만 표시
					ClientOpenBookshelfClue(Tag);
					return;
				}
			}
		}

		// 책 이외의 기존 상호작용 메시지는 유지
		ClientReceiveBookshelfMessage(Message);
	}
}

void AArukielCharacter::ClientReceiveBookshelfMessage_Implementation(
	const FString& Message
)
{
	if (!IsLocallyControlled())
	{
		return;
	}

	OnBookshelfMessage(Message);
}

void AArukielCharacter::ClientOpenBookshelfClue_Implementation(FName BookTag)
{
	if (!IsLocallyControlled() || bIsBookClueOpen)
	{
		return;
	}

	bIsBookClueOpen = true;

	OnBookshelfClueOpened(BookTag);
}

void AArukielCharacter::ClientOpenBookshelfInput_Implementation(
	AArrowBookshelfPuzzle* Puzzle
)
{
	if (!IsLocallyControlled() || !IsValid(Puzzle) ||
		Puzzle->IsSolved())
	{
		return;
	}

	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (!NativeBookshelfView)
		{
			NativeBookshelfView = CreateWidget<UBookshelfInputWidget>(PC);
		}
		if (NativeBookshelfView && NativeBookshelfView->Open(Puzzle))
		{
			return;
		}
	}
	OnBookshelfOpened(Puzzle, EPlayerWorld::Mirror);
}

void AArukielCharacter::ServerInteractWithMirror_Implementation(ALightMirror* Mirror)
{
	if (!IsValid(Mirror) || !Controller || !FirstPersonCamera || ServerControlledMirror.IsValid())
	{
		return;
	}

	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector End = Start + GetBaseAimRotation().Vector() * 300.0f;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params) ||
		Hit.GetActor() != Mirror)
	{
		return;
	}

	UInventoryComponent* Inventory = FindComponentByClass<UInventoryComponent>();
	const FName MirrorItemID(TEXT("Mirror"));

	if (Mirror->IsMirrorSurface(Hit.GetComponent()))
	{
		if (!Mirror->IsControlled() && Inventory && Inventory->AddItem(MirrorItemID))
		{
			Mirror->SetMirrorAttached(false);
		}
		return;
	}

	if (!Mirror->IsStand(Hit.GetComponent()))
	{
		return;
	}

	if (!Mirror->IsMirrorAttached())
	{
		if (Inventory && Inventory->RemoveItem(MirrorItemID))
		{
			Mirror->SetMirrorAttached(true);
		}
		return;
	}

	if (Mirror->BeginControl(this))
	{
		ServerControlledMirror = Mirror;
		ClientBeginMirrorControl(Mirror);
	}
}

bool AArukielCharacter::GrantPuzzleReward(FName ItemID){

	// 서버에서만 보상 지급 가능
	if (!HasAuthority()){
		return false;
	}

	// 인벤토리 컴포넌트 가져오기
	UInventoryComponent* Inventory = FindComponentByClass<UInventoryComponent>();

	if (!IsValid(Inventory)){

		return false;
	}

	// 잘못된 아이템 ID 방지
	if (ItemID.IsNone()){

		return false;
	}

	// 인벤토리에 보상 추가
	if (!Inventory->AddItem(ItemID))
	{
		return false;
	}

	// 퍼즐 보상으로 거울을 지급한 경우에만 알림
	if (ItemID == FName(TEXT("Mirror")))
	{
		ClientNotifyMirrorRewardAcquired();
	}

	return true;
}

void AArukielCharacter::ClientNotifyMirrorRewardAcquired_Implementation()
{
	OnMirrorRewardAcquired();
}

void AArukielCharacter::SubmitBookshelfInput(
	AArrowBookshelfPuzzle* Puzzle,
	const TArray<EBookshelfArrow>& Input
)
{
	if (IsLocallyControlled())
	{
		ServerSubmitBookshelfInput(Puzzle, Input);
	}
}

void AArukielCharacter::ServerSubmitBookshelfInput_Implementation(
	AArrowBookshelfPuzzle* Puzzle,
	const TArray<EBookshelfArrow>& Input
)
{
	const AMSAPlayerState* MSAState =
		GetPlayerState<AMSAPlayerState>();

	if (!IsValid(Puzzle) || Puzzle != ServerBookshelfSession.Get() ||
		!MSAState || MSAState->GetPlayerWorld() != EPlayerWorld::Mirror ||
		Input.Num() != 4 || !Puzzle->IsWithinInputRange(GetActorLocation()))
	{
		ClientReceiveBookshelfResult(Puzzle, false);
		return;
	}

	for (EBookshelfArrow Arrow : Input)
	{
		if (static_cast<uint8>(Arrow) >
			static_cast<uint8>(EBookshelfArrow::Right))
		{
			ClientReceiveBookshelfResult(Puzzle, false);
			return;
		}
	}

	const bool bSuccess = Puzzle->IsSolved() || Puzzle->SubmitSequence(Input);
	if (bSuccess)
	{
		ServerBookshelfSession.Reset();
	}
	ClientReceiveBookshelfResult(Puzzle, bSuccess);
}

void AArukielCharacter::ClientReceiveBookshelfResult_Implementation(
	AArrowBookshelfPuzzle* Puzzle,
	bool bSuccess
)
{
	if (!IsLocallyControlled())
	{
		return;
	}

	if (!NativeBookshelfView || !NativeBookshelfView->ShowResult(Puzzle, bSuccess))
	{
		OnBookshelfInputResult(Puzzle, bSuccess);
	}
}

void AArukielCharacter::ServerInteractWithReversedPuzzle_Implementation(
	AReversedMessagePuzzle* Puzzle
)
{
	if (!IsValid(Puzzle) ||
		!FirstPersonCamera || !GetWorld())
	{
		return;
	}

	const AMSAPlayerState* MSAState =
		GetPlayerState<AMSAPlayerState>();

	if (!MSAState)
	{
		return;
	}

	const FVector Start =
		FirstPersonCamera->GetComponentLocation();

	const FVector End =
		Start + GetBaseAimRotation().Vector() * 300.f;

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	FHitResult Hit;

	if (!GetWorld()->LineTraceSingleByChannel(
		Hit,
		Start,
		End,
		ECC_Visibility,
		Params
	) || AReversedMirrorMessagePuzzle::FindInteractionTarget(GetWorld(), Hit) != Puzzle)
	{
		return;
	}

	const EPlayerWorld WorldRole = MSAState->GetPlayerWorld();
	const AReversedMirrorMessagePuzzle* MiniPuzzle = Cast<AReversedMirrorMessagePuzzle>(Puzzle);

	if (WorldRole == EPlayerWorld::Reality && (MiniPuzzle || !Puzzle->IsSolved()) &&
		(MiniPuzzle ? MiniPuzzle->MatchesInteraction(Hit, true) : Puzzle->IsRealityComponent(Hit.GetComponent())))
	{
		ClientOpenReversedPuzzle(Puzzle, true);
	}
	else if (WorldRole == EPlayerWorld::Mirror && !Puzzle->IsSolved() &&
		(MiniPuzzle ? MiniPuzzle->MatchesInteraction(Hit, false) : Puzzle->IsMirrorComponent(Hit.GetComponent())))
	{
		ServerReversedPuzzleSession = Puzzle;
		ServerReversedPuzzleInteractionPoint = Hit.ImpactPoint;
		ClientOpenReversedPuzzle(Puzzle, false);
	}
}

void AArukielCharacter::ClientOpenReversedPuzzle_Implementation(
	AReversedMessagePuzzle* Puzzle,
	bool bShowClue
)
{
	if (!IsLocallyControlled() || !IsValid(Puzzle))
	{
		return;
	}

	if (bShowClue)
	{
		if (const AReversedMirrorMessagePuzzle* MiniPuzzle = Cast<AReversedMirrorMessagePuzzle>(Puzzle))
		{
			MiniPuzzle->OpenClue(Cast<APlayerController>(GetController()));
			return;
		}
	}

	OnReversedPuzzleOpened(Puzzle, bShowClue);
}

void AArukielCharacter::SubmitReversedAnswer(
	AReversedMessagePuzzle* Puzzle,
	const FString& Input
)
{
	if (!IsLocallyControlled() || !IsValid(Puzzle))
	{
		return;
	}

	// 너무 긴 입력은 보내지 않음
	if (Input.Len() > 32)
	{
		return;
	}

	ServerSubmitReversedAnswer(Puzzle, Input);
}

void AArukielCharacter::ServerSubmitReversedAnswer_Implementation(
	AReversedMessagePuzzle* Puzzle,
	const FString& Input
)
{
	if (!IsValid(Puzzle))
	{
		ClientReceiveReversedResult(Puzzle, false);
		return;
	}

	const AMSAPlayerState* MSAState =
		GetPlayerState<AMSAPlayerState>();

	if (!MSAState ||
		MSAState->GetPlayerWorld() != EPlayerWorld::Mirror ||
		Puzzle->IsSolved() ||
		Input.Len() > 32 ||
		!FirstPersonCamera ||
		ServerReversedPuzzleSession.Get() != Puzzle ||
		FVector::DistSquared(FirstPersonCamera->GetComponentLocation(),
			ServerReversedPuzzleInteractionPoint) > FMath::Square(300.f))
	{
		ClientReceiveReversedResult(Puzzle, false);
		return;
	}

	const bool bSuccess = Puzzle->SubmitAnswer(Input);
	if (bSuccess)
	{
		ServerReversedPuzzleSession.Reset();
	}

	ClientReceiveReversedResult(Puzzle, bSuccess);
}

void AArukielCharacter::ClientReceiveReversedResult_Implementation(
	AReversedMessagePuzzle* Puzzle,
	bool bSuccess
)
{
	if (!IsLocallyControlled())
	{
		return;
	}

	OnReversedPuzzleResult(Puzzle, bSuccess);
}

void AArukielCharacter::ServerPickupItem_Implementation(
	APickupItem* Pickup)
{
	if (!IsValid(Pickup) || !FirstPersonCamera || !GetWorld())
	{
		return;
	}

	// 서버에서 실제로 바라보는 대상 확인
	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector End =
		Start + GetBaseAimRotation().Vector() * 300.0f;

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	FHitResult Hit;

	if (!GetWorld()->LineTraceSingleByChannel(
		Hit,
		Start,
		End,
		ECC_Visibility,
		Params))
	{
		return;
	}

	if (Hit.GetActor() != Pickup)
	{
		return;
	}

	Pickup->TryPickup(this);
}

void AArukielCharacter::CloseBookClue()
{
	if (!bIsBookClueOpen)
	{
		return;
	}

	bIsBookClueOpen = false;

	OnBookClueClosed();
}

void AArukielCharacter::ShowMirrorControlGuide()
{
	if (!IsLocallyControlled())
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	if (IsValid(MirrorControlGuideWidget))
	{
		if (!MirrorControlGuideWidget->IsInViewport())
		{
			MirrorControlGuideWidget->AddToViewport(20);
		}
		return;
	}

	const FSoftClassPath WidgetPath(
		TEXT("/Game/UI/WBP_MirrorControlGuide.WBP_MirrorControlGuide_C")
	);

	UClass* WidgetClass = WidgetPath.TryLoadClass<UUserWidget>();
	if (!WidgetClass)
	{
		return;
	}

	MirrorControlGuideWidget = CreateWidget<UUserWidget>(PC, WidgetClass);

	if (MirrorControlGuideWidget)
	{
		MirrorControlGuideWidget->AddToViewport(20);
	}
}

void AArukielCharacter::HideMirrorControlGuide()
{
	if (IsValid(MirrorControlGuideWidget))
	{
		MirrorControlGuideWidget->RemoveFromParent();
	}
}

void AArukielCharacter::ShowProjectorControlGuide()
{
	if (!IsLocallyControlled())
	{
		return;
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	if (IsValid(ProjectorControlGuideWidget))
	{
		if (!ProjectorControlGuideWidget->IsInViewport())
		{
			ProjectorControlGuideWidget->AddToViewport(20);
		}
		return;
	}

	const FSoftClassPath WidgetPath(
		TEXT("/Game/UI/WBP_ProjectorControlGuide.WBP_ProjectorControlGuide_C")
	);

	UClass* WidgetClass = WidgetPath.TryLoadClass<UUserWidget>();
	if (!WidgetClass)
	{
		return;
	}

	ProjectorControlGuideWidget = CreateWidget<UUserWidget>(PC, WidgetClass);

	if (ProjectorControlGuideWidget)
	{
		ProjectorControlGuideWidget->AddToViewport(20);
	}
}

void AArukielCharacter::HideProjectorControlGuide()
{
	if (IsValid(ProjectorControlGuideWidget))
	{
		ProjectorControlGuideWidget->RemoveFromParent();
	}
}

void AArukielCharacter::ClientShowProjectorControlGuide_Implementation()
{
	if (ControlledEmitter.IsValid())
	{
		ShowProjectorControlGuide();
	}
}
void AArukielCharacter::ServerInteractWithDiaryTarget_Implementation()
{
	AMSAPlayerState* State = GetPlayerState<AMSAPlayerState>();
	AMSAPlayerController* PC = Cast<AMSAPlayerController>(GetController());
	if (!State || State->GetPlayerWorld() != EPlayerWorld::Reality || !PC || !FirstPersonCamera)
	{
		return;
	}

	const FVector Start = FirstPersonCamera->GetComponentLocation();
	const FVector End = Start + PC->GetControlRotation().Vector() * 300.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DiaryRead), false, this);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		return;
	}

	AActor* Target = Hit.GetActor();
	if (const ATornDiaryPage* Page = Cast<ATornDiaryPage>(Target))
	{
		if (State->RecordDiaryPage(Page->GetPageIndex()))
		{
			PC->ClientReadDiaryPage(Page->GetPageIndex(), State->GetDiaryPageCount());
		}
		return;
	}
	for (TActorIterator<AFinalPuzzleController> It(GetWorld()); It; ++It)
	{
		if (It->CanOfferDiaryChoice(*State, Target))
		{
			It->OfferDiaryChoice(*PC);
			return;
		}
	}
}
