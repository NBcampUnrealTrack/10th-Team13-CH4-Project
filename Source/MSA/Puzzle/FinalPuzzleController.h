#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "../MSATypes.h"
#include "FinalPuzzleController.generated.h"

class ALightEmitter;
class AFinalCrystalBoard;
class ALightReceiver;
class APawn;
class AMSAPlayerController;
class AMSAPlayerState;
class ULevelSequence;
class USoundBase;
#if WITH_EDITOR
class FAutoConsoleCommandWithWorldArgsAndOutputDevice;
#endif

UENUM(BlueprintType)
enum class EFinalLensType : uint8
{
	None, Star, Moon, Sun
};

UENUM(BlueprintType)
enum class EFinalPuzzlePhase : uint8
{
	Inspection, FinalAssembly, Solved
};

USTRUCT(BlueprintType)
struct FFinalLensRule
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EFinalLensType Lens = EFinalLensType::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "15"))
	int32 Cell = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FLinearColor Color = FLinearColor::Red;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FFinalPuzzleChanged);

UCLASS()
class MSA_API AFinalPuzzleController : public AActor
{
	GENERATED_BODY()

public:
	AFinalPuzzleController();
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Final Puzzle|Play")
	bool bUseLinkedLightInput = false;
	// 전용 PIE 맵에서만 시험 렌즈 지급
	UPROPERTY(EditInstanceOnly, Category="Final Puzzle|Test")
	// 테스트용 아이템 지급
	bool bProvideTestLenses = false;
	UFUNCTION(BlueprintPure, Category="Final Puzzle|Play")
	bool IsLinkedLightPowered() const { return bLinkedLightPowered; }
	// 이 보드판이 열린 뒤 최종 퍼즐 시작 (비우면 바로 시작)
	UPROPERTY(EditInstanceOnly, Category="Final Puzzle|Play")
	TObjectPtr<class AReflectionPuzzleGate> ActivationGate;
	UFUNCTION(BlueprintPure, Category="Final Puzzle|Play")
	bool IsFinalModeActive() const { return bFinalModeActive; }
	UFUNCTION(BlueprintPure, Category="Final Puzzle|Play")
	ALightEmitter* GetSourceEmitter() const { return SourceEmitter; }
	UFUNCTION(BlueprintPure, Category="Final Puzzle|Play")
	ALightEmitter* GetLensEmitter() const { return LensEmitter; }
	UFUNCTION(BlueprintPure, Category="Final Puzzle|Play")
	AFinalCrystalBoard* GetRealityBoard() const { return RealityBoard; }
	UFUNCTION(BlueprintPure, Category="Final Puzzle|Play")
	AFinalCrystalBoard* GetMirrorBoard() const { return MirrorBoard; }
	ALightReceiver* GetFinalMirror() const { return FinalMirror; }
	void RecordFinalPortalTraveler(APawn& Pawn);
	bool CanOfferDiaryChoice(const AMSAPlayerState& State, const AActor* Target) const;
	void OfferDiaryChoice(AMSAPlayerController& Controller);
	bool ResolveDiaryChoice(AMSAPlayerController& Controller, bool bRescue);
	UFUNCTION(BlueprintPure, Category="Final Puzzle|Ending")
	bool IsFinalPortalOpen() const { return bFinalPortalOpened && IsPuzzleSolved() && !FinalPortalTraveler; }
	UFUNCTION(BlueprintPure, Category="Final Puzzle|Ending")
	bool HasPawnTraversedFinalPortal(const APawn* Pawn) const { return Pawn && FinalPortalTraveler.Get() == Pawn; }
	bool ContainsInteractionTarget(const AActor* Target) const;
	bool CanInteractWithLensEmitter(const ALightEmitter* Emitter) const;
	bool HasAllLensesInstalled() const;
	ALightEmitter* GetLightInputEmitter(EPlayerWorld PlayerWorld) const;
	void SetLightPower(APawn* Pawn, bool bPowered);
	// 렌즈가 있으면 반환, 비어 있으면 가진 렌즈를 순서대로 장착
	bool TryUseLensSlot(
		int32 Slot,
		class UInventoryComponent* Inventory,
		FName SelectedLensID
	);
	static FName GetLensItemId(EFinalLensType Lens);
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Final Puzzle")
	bool IsColorRevealed() const { return bColorRevealed; }

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle")
	void RefreshPuzzle();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle|Grid")
	bool TryMoveCrystal(FIntPoint CellDelta);

	// 거울 판 기준 이동을 현실 판 이동으로 변환(열·행 뒤집기 반영)
	bool TryMoveCrystalFromMirror(FIntPoint MirrorCellDelta);

	UFUNCTION(BlueprintPure, Category = "Final Puzzle|Grid")
	int32 GetMirroredCell(int32 RealityCell) const;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle|Grid")
	bool SynchronizeBoards();

	// 소유 확인과 인벤토리 갱신은 호출자 담당
	UFUNCTION(BlueprintPure, Category = "Final Puzzle|Lens")
	bool CanSetLensSlot(int32 Slot, EFinalLensType Lens) const;
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle|Lens")
	bool TrySetLensSlot(int32 Slot, EFinalLensType Lens);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle|Lens")
	bool TryRemoveLensFromSlot(int32 Slot, EFinalLensType& RemovedLens);
	UFUNCTION(BlueprintPure, Category = "Final Puzzle|Lens")
	EFinalLensType GetLensInSlot(int32 Slot) const;
	UFUNCTION(BlueprintPure, Category = "Final Puzzle|Lens")
	bool HasDiscoveredLens(EFinalLensType Lens) const;
	UFUNCTION(BlueprintPure, Category = "Final Puzzle")
	bool HasValidConfiguration() const;
	UFUNCTION(BlueprintPure, Category = "Final Puzzle")
	EFinalPuzzlePhase GetPuzzlePhase() const { return PuzzlePhase; }
	UFUNCTION(BlueprintPure, Category = "Final Puzzle")
	bool IsPuzzleSolved() const { return PuzzlePhase == EFinalPuzzlePhase::Solved; }
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle")
	bool TryBeginFinalAssembly();
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle")
	bool ReturnToInspection();
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle")
	bool TrySubmitFinalCombination();
	UPROPERTY(BlueprintAssignable, Category = "Final Puzzle")
	FFinalPuzzleChanged OnLensSlotsChanged;
	UPROPERTY(BlueprintAssignable, Category = "Final Puzzle")
	FFinalPuzzleChanged OnProgressChanged;
	UPROPERTY(BlueprintAssignable, Category = "Final Puzzle")
	FFinalPuzzleChanged OnPuzzleSolved;
	// 풀렸을 때 각 플레이어 화면에 띄울 위젯. 비우면 기본 CLEAR 문구, 엔딩 크레딧 위젯으로 교체 가능
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Ending")
	TSubclassOf<class UUserWidget> ClearWidgetClass;

	UPROPERTY(EditInstanceOnly, Category = "Final Puzzle|Hidden Ending")
	TSoftObjectPtr<ULevelSequence> BadEndingRealitySequence;

	UPROPERTY(EditInstanceOnly, Category = "Final Puzzle|Hidden Ending")
	TSoftObjectPtr<ULevelSequence> BadEndingMirrorSequence;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Final Puzzle")
	TObjectPtr<ALightEmitter> SourceEmitter;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Final Puzzle")
	TObjectPtr<AFinalCrystalBoard> RealityBoard;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Final Puzzle")
	TObjectPtr<AFinalCrystalBoard> MirrorBoard;

	// 기존 1단계 맵과 구분
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Lens")
	bool bUseLensRules = false;
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Final Puzzle|Lens")
	TObjectPtr<ALightEmitter> LensEmitter;
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Final Puzzle")
	TObjectPtr<ALightReceiver> FinalMirror;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Lens")
	TArray<FFinalLensRule> LensRules;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Lens")
	TArray<EFinalLensType> FinalLensOrder;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Lens")
	TArray<TObjectPtr<class UStaticMesh>> LensMeshes;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, ReplicatedUsing = OnRep_LensSlots, Category = "Final Puzzle|Lens")
	TArray<EFinalLensType> LensSlots;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, ReplicatedUsing = OnRep_Progress, Category = "Final Puzzle")
	uint8 DiscoveredLensMask = 0;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, ReplicatedUsing = OnRep_Progress, Category = "Final Puzzle")
	EFinalPuzzlePhase PuzzlePhase = EFinalPuzzlePhase::Inspection;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Grid")
	bool bReverseColumns = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Grid")
	bool bReverseRows = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle",
		meta = (ClampMin = "0", ClampMax = "15"))
	int32 RequiredCell = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle",
		meta = (ClampMin = "0", ClampMax = "2"))
	int32 RequiredLensSlot = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle")
	FLinearColor RevealColor = FLinearColor::Red;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Replicated, Category = "Final Puzzle")
	bool bColorRevealed = false;

	UFUNCTION(BlueprintImplementableEvent, Category = "Final Puzzle|Audio")
	void OnLensAttachedSound(FVector SoundLocation);

	UPROPERTY(EditAnywhere, Category = "Final Puzzle|Audio")
	TObjectPtr<USoundBase> LensAttachSound;
private:
#if WITH_EDITOR
	static FAutoConsoleCommandWithWorldArgsAndOutputDevice ClearFinalPuzzleCommand;
	static void ClearFinalPuzzleForPIE(const TArray<FString>& Args, UWorld* World, FOutputDevice& Output);
#endif

	UPROPERTY(ReplicatedUsing = OnRep_FinalPortalTraveler)
	TObjectPtr<APawn> FinalPortalTraveler;
	UFUNCTION()
	void OnRep_FinalPortalTraveler();
	UPROPERTY(Replicated)
	bool bLinkedLightPowered = false;
	UPROPERTY(ReplicatedUsing = OnRep_FinalModeActive)
	bool bFinalModeActive = false;
	bool bFinalModeApplied = false;
	UFUNCTION()
	void OnRep_FinalModeActive();
	TWeakObjectPtr<APawn> RealityLightCaster;
	TWeakObjectPtr<APawn> MirrorLightCaster;
	// 슬롯별 마지막 렌즈, 다음 장착 순서 기준
	TArray<EFinalLensType> LastSlotLens;
	EPlayerWorld GetActiveLightWorld() const;
	void UpdateLinkedLight();
	bool HasValidBoards() const;
	void ApplyLensVisuals();
	void SetPuzzlePhase(EFinalPuzzlePhase NewPhase);
	const FFinalLensRule* FindLensRule(EFinalLensType Lens) const;
	static bool IsLensType(EFinalLensType Lens);
	static bool ReceivesFrom(const ALightReceiver* Receiver, const ALightEmitter* Emitter);
	uint64 LastLensChangeFrame = 0;
	bool bSolvedEventSent = false;
	UPROPERTY(Replicated)
	bool bDiaryRescueAccepted = false;
	UPROPERTY(ReplicatedUsing = OnRep_DiaryBadEnding)
	bool bDiaryBadEnding = false;
	TWeakObjectPtr<AMSAPlayerController> PendingDiaryChoice;
	UFUNCTION()
	void OnRep_DiaryBadEnding();

	bool bFinalPortalOpened = false;
	bool bFinalPortalEndingStarted = false;
	void ShowClearScreen();
	UFUNCTION()
	void OnRep_LensSlots();
	UFUNCTION()
	void OnRep_Progress();

	UFUNCTION()
	void HandleRealityCellChanged(int32 NewCell);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastLensAttachedSound(FVector SoundLocation);
};

