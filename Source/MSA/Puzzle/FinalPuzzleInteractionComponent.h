#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FinalPuzzleInteractionComponent.generated.h"

class ACameraActor;
class AFinalPuzzleController;
class AFinalCrystalBoard;
class ALightEmitter;
class IInputProcessor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFinalBoardViewChanged);

// 최종 퍼즐 조작 연결
UCLASS(ClassGroup=(Puzzle), meta=(BlueprintSpawnableComponent))
class MSA_API UFinalPuzzleInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFinalPuzzleInteractionComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// E 입력 처리. 영사기 본체는 기존 영사기 조작으로 넘김
	bool TryInteract(const FHitResult& Hit);
	FText GetInteractionPrompt(const FHitResult& Hit) const;

	UFUNCTION(BlueprintPure, Category="Final Puzzle")
	bool IsViewingBoard() const { return ViewedBoard.IsValid(); }

	void EndBoardView();

	bool IsViewingLens() const { return LensCamera.IsValid(); }
	bool HandleLensSelection(const FVector2D& Input);
	void UseSelectedLensSlot();
	void EndLensView();
	int32 GetSelectedLensSlot() const { return SelectedLensSlot; }

	// 탑뷰 WASD 한 칸 이동
	bool HandleBoardInput(const FVector2D& Input);

	void SetLightInput(bool bPressed);

// 테스트용 아이템 지급
#if WITH_EDITOR
	bool TryGiveTestLenses();
#endif

	static AFinalPuzzleController* FindPuzzle(const UWorld* World, const AActor* Target);
	static int32 FindAimedLensSlot(const ALightEmitter* Emitter, const FVector& Start, const FVector& End);

	// 최종 수정구슬 탑뷰 시작 시 UI 알림
	UPROPERTY(BlueprintAssignable, Category = "Final Puzzle|UI")
	FOnFinalBoardViewChanged OnBoardViewStarted;

	// 최종 수정구슬 탑뷰 종료 시 UI 알림
	UPROPERTY(BlueprintAssignable, Category = "Final Puzzle|UI")
	FOnFinalBoardViewChanged OnBoardViewEnded;

private:
	TWeakObjectPtr<ACameraActor> LensCamera;
	TSharedPtr<IInputProcessor> LensExitInput;
	TWeakObjectPtr<AActor> PreviousLensViewTarget;
	TWeakObjectPtr<ALightEmitter> ViewedLensEmitter;
	TWeakObjectPtr<ALightEmitter> ServerLensEmitter;
	TWeakObjectPtr<AFinalPuzzleController> ServerLensPuzzle;
	int32 SelectedLensSlot = INDEX_NONE;
	int32 LensScreenDirection = 1;
	FVector LensCameraOffset = FVector::ZeroVector;
	void UpdateLensCamera();
	void CloseLensViewLocal();
	// 렌즈 조작 전 마우스 상태 저장
	bool bPreviousMouseCursorVisible = false;

	// 렌즈 조작 중 마우스 사용
	void EnableLensMouse();

	// 렌즈 조작 종료 시 마우스 복구
	void DisableLensMouse();

	TWeakObjectPtr<AFinalCrystalBoard> ViewedBoard;
	TWeakObjectPtr<AActor> PreviousViewTarget;
	TWeakObjectPtr<AFinalCrystalBoard> ServerViewedBoard;
	TWeakObjectPtr<AFinalPuzzleController> PoweredPuzzle;
	bool bLightHeld = false;
	// 테스트용 아이템 지급
	bool bTestLensesProvided = false;

	bool GetAim(FVector& OutStart, FVector& OutEnd, float Range) const;
	AActor* TraceTarget(float Range) const;
	bool IsPlayerWorld(bool bReality) const;
	ALightEmitter* FindLensEmitterForHit(const FHitResult& Hit) const;
	void StopPower();
	void CloseBoardViewLocal();

	UFUNCTION(Server, Reliable) void ServerBeginBoardView(AFinalCrystalBoard* Board);
	UFUNCTION(Server, Reliable) void ServerEndBoardView();
	UFUNCTION(Server, Reliable) void ServerMoveBoard(FIntPoint ScreenDelta);
	UFUNCTION(Client, Reliable) void ClientRejectBoardView(AFinalCrystalBoard* Board);
	UFUNCTION(Server, Reliable) void ServerBeginLensView(ALightEmitter* Emitter);
	UFUNCTION(Client, Reliable) void ClientBeginLensView(ALightEmitter* Emitter, int32 Slot);
	UFUNCTION(Server, Reliable)
	void ServerUseLensSlot(int32 Slot, FName SelectedLensID);
	UFUNCTION(Server, Reliable) void ServerEndLensView();
	UFUNCTION(Server, Reliable) void ServerLight(bool bPressed);
};
