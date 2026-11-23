#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "../MSATypes.h"
#include "../Puzzle/ArrowBookshelfPuzzle.h"
#include "ArukielCharacter.generated.h"

class ACameraActor;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;
class UStaticMeshComponent;
class USceneComponent;
class USpotLightComponent;
class APickupItem;

//빛 발사기 조작 클래스 전방 선언
class ALightEmitter;
class UTutorialPuzzleWidget;
//거울 조작 
class ALightMirror;
//수정구슬
class AConstellationGlobe;
class AMagicPatternBoard;
class UMagicPatternWidget;
//체스판
class AConstellationChessBoard;

class UUserWidget;
class AArrowBookshelfPuzzle;
class UBookshelfInputWidget;
class AReversedMessagePuzzle;
class UReversedMirrorClueView;

UCLASS()
class MSA_API AArukielCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AArukielCharacter();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Player|Final Puzzle")
	TObjectPtr<class UFinalPuzzleInteractionComponent> FinalPuzzleInteraction;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Player|Post-clear Duel")
	TObjectPtr<class UPostClearDuelComponent> PostClearDuel;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void Tick(float DeltaTime) override;
	bool ConstrainFirstPersonView(FMinimalViewInfo& View) const;
	bool IsUsingInteractionCamera() const;
	bool IsFirstPersonEquipmentObstructed(const FVector& ViewLocation) const;
	void ReleaseFinalPuzzleInput();
	
	// 조사 시작 시 블루프린트에 알림
	UFUNCTION(BlueprintImplementableEvent, Category = "Player|Inspect")
	void OnInspectStarted(AActor* InspectActor);

	// 조사 종료 시 블루프린트에 알림
	UFUNCTION(BlueprintImplementableEvent, Category = "Player|Inspect")
	void OnInspectEnded();

	// 튜토리얼 퍼즐 시작 시 UI에 알림
	UFUNCTION(BlueprintImplementableEvent, Category = "UI|Tutorial")
	void OnTutorialPuzzleStarted();

	// 튜토리얼 퍼즐 종료 시 UI에 알림
	UFUNCTION(BlueprintImplementableEvent, Category = "UI|Tutorial")
	void OnTutorialPuzzleEnded();

	// 상호작용 안내 UI 표시 상태 변경
	UFUNCTION(BlueprintImplementableEvent, Category = "Player|Interaction")
	void OnInteractionPromptChanged(bool bShow, const FText& PromptText);

	// 조준점 상호작용 가능 여부 변경
	UFUNCTION(BlueprintImplementableEvent, Category = "UI|Crosshair")
	void OnCrosshairInteractableChanged(bool bCanInteract);

	// 일시정지 메뉴 입력 시 블루프린트에 알림
	UFUNCTION(BlueprintImplementableEvent, Category = "Player|UI")
	void OnPauseMenuRequested();

	void SubmitMagicPattern(
		AMagicPatternBoard* Board,
		const TArray<int32>& EnteredNodes
	);
  
	// F키 빛 마법 시작 애니메이션
	UFUNCTION(BlueprintImplementableEvent, Category = "Player|Animation")
	void OnLightMagicAnimationStarted();

	// F키 빛 마법 종료 애니메이션
	UFUNCTION(BlueprintImplementableEvent, Category = "Player|Animation")
	void OnLightMagicAnimationStopped();

	// UI에서 조사 종료를 요청할 때 사용
	UFUNCTION(BlueprintCallable, Category = "Player|Inspect")
	void RequestStopInspect();

	// 서버에서 확인된 퍼즐 완료 보상을 인벤토리에 지급
	bool GrantPuzzleReward(FName ItemID);

	// 퍼즐 보상으로 거울을 획득했을 때 UI 알림
	UFUNCTION(BlueprintImplementableEvent, Category = "UI|Inventory")
	void OnMirrorRewardAcquired();

	// 서버에서 거울 보상 획득 알림을 클라이언트로 전달
	UFUNCTION(Client, Reliable)
	void ClientNotifyMirrorRewardAcquired();

	UFUNCTION(BlueprintCallable, Category = "Bookshelf Puzzle")
	void SubmitBookshelfInput(
		AArrowBookshelfPuzzle* Puzzle,
		const TArray<EBookshelfArrow>& Input
	);

	UFUNCTION(BlueprintCallable, Category = "Reversed Puzzle")
	void SubmitReversedAnswer(
		AReversedMessagePuzzle* Puzzle,
		const FString& Input
	);

	UFUNCTION(Server, Reliable)
	void ServerPickupItem(APickupItem* Pickup);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Player|Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Movement", meta = (ClampMin = "0.0"))
	float WalkSpeed = 450.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Camera")
	FVector CameraOffset = FVector(0.0f, 0.0f, 64.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Camera")
	float ViewPitchMin = -80.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Camera")
	float ViewPitchMax = 80.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Input")
	TObjectPtr<UInputMappingContext> PlayerMappingContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Input")
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Input")
	TObjectPtr<UInputAction> LightMagicAction;

	// 마법 지팡이 메시
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Player|LightMagic")
	TObjectPtr<UStaticMeshComponent> WandMesh;

	// 지팡이 끝 빛 발사 위치
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Player|LightMagic")
	TObjectPtr<USceneComponent> LightOrigin;

	// 지팡이에서 나오는 빛
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Player|LightMagic")
	TObjectPtr<USpotLightComponent> LightMagicSpotLight;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Input")
	TObjectPtr<UInputAction> ExitInspectAction;

	// ESC 일시정지 메뉴 입력
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Input")
	TObjectPtr<UInputAction> PauseMenuAction;

	// 수정 구슬 조작 시작 시 UI에 알림
	UFUNCTION(BlueprintImplementableEvent, Category = "UI|Globe")
	void OnGlobeControlStarted();

	// 수정 구슬 조작 종료 시 UI에 알림
	UFUNCTION(BlueprintImplementableEvent, Category = "UI|Globe")
	void OnGlobeControlEnded();

	// 체스판 조작 시작 시 UI 알림
	UFUNCTION(BlueprintImplementableEvent, Category = "UI")
	void OnChessBoardControlStarted();

	// 체스판 조작 종료 시 UI 알림
	UFUNCTION(BlueprintImplementableEvent, Category = "UI")
	void OnChessBoardControlEnded();

	UFUNCTION(Server, Reliable)
	void ServerInteractWithReversedPuzzle(
		AReversedMessagePuzzle* Puzzle
	);

	UFUNCTION(Client, Reliable)
	void ClientOpenReversedPuzzle(
		AReversedMessagePuzzle* Puzzle,
		bool bShowClue
	);

	UFUNCTION(Server, Reliable)
	void ServerSubmitReversedAnswer(
		AReversedMessagePuzzle* Puzzle,
		const FString& Input
	);

	UFUNCTION(Client, Reliable)
	void ClientReceiveReversedResult(
		AReversedMessagePuzzle* Puzzle,
		bool bSuccess
	);

	UFUNCTION(BlueprintImplementableEvent, Category = "Reversed Puzzle")
	void OnReversedPuzzleOpened(
		AReversedMessagePuzzle* Puzzle,
		bool bShowClue
	);

	UFUNCTION(BlueprintImplementableEvent, Category = "Reversed Puzzle")
	void OnReversedPuzzleResult(
		AReversedMessagePuzzle* Puzzle,
		bool bSuccess
	);
private:
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void Interact();

	// ESC 메뉴 입력 처리
	void TogglePauseMenu();

	// 상호작용 가능한 오브젝트 감지
	void UpdateInteractionPrompt();

	// 현재 상호작용 안내 UI 표시 상태
	bool bInteractionPromptVisible = false;

	// 마지막으로 표시한 안내 문구
	FText LastInteractionPromptText;

	bool bIsLightMagicActive = false;

	void StartLightMagic();
	void StopLightMagic();


	//클라이언트의 적중 요청을 서버에서 검사

	friend class UTutorialPuzzleWidget;
	friend class AMSAPlayerController;

	UFUNCTION(Server, Reliable)
	void ServerInteractWithDiaryTarget();

	UFUNCTION(Server, Reliable)
	void ServerSubmitTutorialSymbol(ALightEmitter* Emitter, FName Symbol);

	UFUNCTION(Client, Reliable)
	void ClientOpenTutorialPuzzle(ALightEmitter* Emitter);

	UFUNCTION(Client, Reliable)
	void ClientReceiveTutorialResult(ALightEmitter* Emitter, bool bCorrect);

	TWeakObjectPtr<ALightEmitter> ServerTutorialEmitter;

	UPROPERTY(Transient)
	TObjectPtr<UTutorialPuzzleWidget> TutorialPuzzleWidget;

	//발사기 참조
	TWeakObjectPtr<ALightEmitter> ControlledEmitter;

	//이동하거나 입력이 취소되면 회전 멈춤
	void StopMoveInput(const FInputActionValue& Value);

	//발사기 조작을 종료하고 참조정리
	void StopEmitterControl();

	// 현재 조사 중인지 확인
	bool bIsInspecting = false;

	// 현재 조사하고 있는 오브젝트 저장
	TWeakObjectPtr<AActor> CurrentInspectActor;

	// 조사 시작
	void StartInspect();

	// 조사 종료
	void StopInspect();

	UFUNCTION(Server, Reliable)
	void ServerBeginEmitterControl(ALightEmitter* Emitter, bool bLensInteraction);

	UFUNCTION(Server, Reliable)
	void ServerSetEmitterTurnInput(float Value);

	UFUNCTION(Server, Reliable)
	void ServerEndEmitterControl();

	// 서버에서 실제로 조작 중인 영사기
	TWeakObjectPtr<ALightEmitter> ServerControlledEmitter;

	// 같은 회전 입력을 매 프레임 보내지 않기 위한 값
	float LastSentEmitterTurnInput = 0.f;
	float EmitterTurnInput = 0.f;

	TWeakObjectPtr<ACameraActor> PrecisionAimCamera;
	TWeakObjectPtr<AActor> PreviousPrecisionViewTarget;
	void UpdatePrecisionAimView();
	void ClosePrecisionAimView();

	UFUNCTION(Client, Reliable)
	void ClientRejectEmitterControl(ALightEmitter* Emitter);

	void SendEmitterTurnInput(float Value);

	UFUNCTION(Server, Reliable)
	void ServerSubmitMagicPattern(
		AMagicPatternBoard* Board,
		const TArray<int32>& EnteredNodes
	);

	UFUNCTION(Client, Reliable)
	void ClientReceiveMagicPatternResult(
		AMagicPatternBoard* Board,
		bool bSuccess
	);

	UFUNCTION(Server, Reliable)
	void ServerInteractWithBookshelf(AArrowBookshelfPuzzle* Puzzle);

	UFUNCTION(Client, Reliable)
	void ClientReceiveBookshelfMessage(const FString& Message);

	UFUNCTION(Client, Reliable)
	void ClientOpenBookshelfClue(FName BookTag);

	UFUNCTION(Server, Reliable)
	void ServerSubmitBookshelfInput(
		AArrowBookshelfPuzzle* Puzzle,
		const TArray<EBookshelfArrow>& Input
	);

	UFUNCTION(Client, Reliable)
	void ClientReceiveBookshelfResult(
		AArrowBookshelfPuzzle* Puzzle,
		bool bSuccess
	);

	// 현재 열려 있는 책 UI 닫기
	void CloseBookClue();

	// 책 단서 UI가 열려 있는지 확인
	bool bIsBookClueOpen = false;

	// 거울 조작 안내 UI
	UPROPERTY()
	TObjectPtr<UUserWidget> MirrorControlGuideWidget;

	// 안내 UI 표시 및 제거
	void ShowMirrorControlGuide();
	void HideMirrorControlGuide();

	// 영사기 조작 안내 UI
	UPROPERTY()
	TObjectPtr<UUserWidget> ProjectorControlGuideWidget;

	void ShowProjectorControlGuide();
	void HideProjectorControlGuide();

	UFUNCTION(Client, Reliable)
	void ClientShowProjectorControlGuide();

private:
	TWeakObjectPtr<ALightMirror> ControlledMirror;
	TWeakObjectPtr<ALightMirror> ServerControlledMirror;
	FVector2D LastSentMirrorInput = FVector2D::ZeroVector;
	FVector2D MirrorTurnInput = FVector2D::ZeroVector;

	void SendMirrorInput(const FVector2D& Input);

	UFUNCTION(Client, Reliable)
	void ClientBeginMirrorControl(ALightMirror* Mirror);

	UFUNCTION(Server, Reliable)
	void ServerSetMirrorInput(const FVector2D& Input);

	UFUNCTION(Server, Reliable)
	void ServerEndMirrorControl();

	//거울 조작 종료, 참조를 해제
	void StopMirrorControl();

	// 서버에서 거울판 분리 및 장착 처리
	UFUNCTION(Server, Reliable)
	void ServerInteractWithMirror(ALightMirror* Mirror);

	TWeakObjectPtr<AConstellationGlobe> ControlledGlobe;

	//탑뷰를 종료할 때 돌아갈 시점과 현재 조작 상태 저장
	TWeakObjectPtr<AActor> PreviousChessViewTarget;
	bool bIsControllingChessBoard = false;

	//E로 상호작용한 체스판에만 이동 입력 전달
	TWeakObjectPtr<AConstellationChessBoard> ControlledChessBoard;

	//이동키를 처음 눌렀을때 체스판에 한칸 이동 요청
	void MoveChessPiece(const FInputActionValue& Value);
	void ResetChessBoard();

	UFUNCTION(Server, Reliable)
	void ServerResetChessBoard();
	void CloseChessBoardView();

	TWeakObjectPtr<AConstellationChessBoard> ServerControlledChessBoard;

	UFUNCTION(Server, Reliable)
	void ServerBeginChessBoardControl(AConstellationChessBoard* Board);

	UFUNCTION(Server, Reliable)
	void ServerMoveChessPiece(FIntPoint ViewDelta);

	UFUNCTION(Server, Reliable)
	void ServerEndChessBoardControl();

	UFUNCTION(Client, Reliable)
	void ClientRejectChessBoardControl(AConstellationChessBoard* Board);

	TWeakObjectPtr<AActor> PreviousGlobeViewTarget;

	bool bIsControllingGlobe = false;

	//구슬 조작을 종료
	void StopGlobeControl();

	UFUNCTION(Server, Reliable)
	void ServerBeginGlobeControl(AConstellationGlobe* Globe);

	UFUNCTION(Server, Reliable)
	void ServerSetGlobeRotationInput(FVector2D Value);

	UFUNCTION(Server, Reliable)
	void ServerEndGlobeControl();

	UFUNCTION(Client, Reliable)
	void ClientRejectGlobeControl(AConstellationGlobe* Globe);

	// 입력이 바뀔 때만 서버에 전달
	void SendGlobeRotationInput(const FVector2D& Value);

	// 서버에서 실제 조작 중인 구슬
	TWeakObjectPtr<AConstellationGlobe> ServerControlledGlobe;

	FVector2D LastSentGlobeRotationInput = FVector2D::ZeroVector;
	//같은 플레이어에게 점판이 중복으로 열리지 않도록 참조 보관
	UPROPERTY(Transient)
	TObjectPtr<UMagicPatternWidget> MagicPatternWidget;

    UPROPERTY(Transient)
    TObjectPtr<UMagicPatternWidget> GlobeClueWidget;

	//사용할 디자인 클래스를 지정
	UPROPERTY(EditDefaultsOnly, Category = "Magic Pattern")
	TSubclassOf<UMagicPatternWidget> MagicPatternWidgetClass;
	UFUNCTION(Client, Reliable)
	void ClientOpenBookshelfInput(AArrowBookshelfPuzzle* Puzzle);

	UPROPERTY(Transient)
	TObjectPtr<UBookshelfInputWidget> NativeBookshelfView;

	TWeakObjectPtr<AArrowBookshelfPuzzle> ServerBookshelfSession;
	TWeakObjectPtr<AReversedMessagePuzzle> ServerReversedPuzzleSession;
	FVector ServerReversedPuzzleInteractionPoint = FVector::ZeroVector;

	UPROPERTY(Transient)
	TObjectPtr<UReversedMirrorClueView> CapturedBookClue;

protected:
	//해금된 마법진 판과 상호작용했을 때 화면열기
	UFUNCTION(BlueprintImplementableEvent, Category = "Magic Pattern")
	void OnMagicPatternBoardOpened(AMagicPatternBoard* Board);

	UFUNCTION(BlueprintImplementableEvent, Category = "Bookshelf Puzzle")
	void OnBookshelfOpened(
		AArrowBookshelfPuzzle* Puzzle,
		EPlayerWorld World
	);

	UFUNCTION(BlueprintImplementableEvent, Category = "Bookshelf Puzzle")
	void OnBookshelfMessage(const FString& Message);

	UFUNCTION(BlueprintImplementableEvent, Category = "Bookshelf Puzzle")
	void OnBookshelfClueOpened(FName BookTag);

	UFUNCTION(BlueprintImplementableEvent, Category = "Bookshelf Puzzle")
	void OnBookshelfInputResult(
		AArrowBookshelfPuzzle* Puzzle,
		bool bSuccess
	);

	UFUNCTION(BlueprintImplementableEvent, Category = "Bookshelf Puzzle")
	void OnBookClueClosed();
};
