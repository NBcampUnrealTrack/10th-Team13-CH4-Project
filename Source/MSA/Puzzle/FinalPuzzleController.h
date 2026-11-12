#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FinalPuzzleController.generated.h"

class ALightEmitter;
class AFinalCrystalBoard;
class ALightReceiver;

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
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Final Puzzle")
	bool IsColorRevealed() const { return bColorRevealed; }

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle")
	void RefreshPuzzle();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle|Grid")
	bool TryMoveCrystal(FIntPoint CellDelta);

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

private:
	bool HasValidBoards() const;
	void ApplyLensVisuals();
	void SetPuzzlePhase(EFinalPuzzlePhase NewPhase);
	const FFinalLensRule* FindLensRule(EFinalLensType Lens) const;
	static bool IsLensType(EFinalLensType Lens);
	static bool ReceivesFrom(const ALightReceiver* Receiver, const ALightEmitter* Emitter);
	uint64 LastLensChangeFrame = 0;
	bool bSolvedEventSent = false;
	UFUNCTION()
	void OnRep_LensSlots();
	UFUNCTION()
	void OnRep_Progress();

	UFUNCTION()
	void HandleRealityCellChanged(int32 NewCell);
};
