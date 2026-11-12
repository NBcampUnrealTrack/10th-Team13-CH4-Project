#include "FinalPuzzleController.h"

#include "FinalCrystalBoard.h"
#include "LightEmitter.h"
#include "LightReceiver.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"

AFinalPuzzleController::AFinalPuzzleController()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	LensSlots.Init(EFinalLensType::None, 3);
	FinalLensOrder = { EFinalLensType::Star, EFinalLensType::Moon, EFinalLensType::Sun };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FFinalLensRule Rule;
		Rule.Lens = FinalLensOrder[Index];
		Rule.Cell = Index * 5;
		Rule.Color = Index == 0 ? FLinearColor::Red : Index == 1 ? FLinearColor::Green : FLinearColor::Blue;
		LensRules.Add(Rule);
	}
}

void AFinalPuzzleController::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(HasAuthority());
	if (HasAuthority())
	{
		if (IsValid(SourceEmitter))
		{
			AddTickPrerequisiteActor(SourceEmitter);
		}
		if (IsValid(RealityBoard))
		{
			RealityBoard->OnCellChanged.AddDynamic(this, &AFinalPuzzleController::HandleRealityCellChanged);
		}
		if (IsValid(LensEmitter))
		{
			AddTickPrerequisiteActor(LensEmitter);
		}
	}
	ApplyLensVisuals();
	RefreshPuzzle();
}

void AFinalPuzzleController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	RefreshPuzzle();
}

void AFinalPuzzleController::RefreshPuzzle()
{
	if (!HasAuthority())
	{
		return;
	}

	const bool bBoardsMatch = SynchronizeBoards();
	// 렌즈, 지정 칸, 빛 도달 확인
	bool bMatches = bBoardsMatch && IsValid(SourceEmitter) &&
		AFinalCrystalBoard::IsValidCell(RequiredCell) && RealityBoard->HasUpdatedLightSample() &&
		SourceEmitter->GetAttachedLensCount() == 1 &&
		SourceEmitter->IsLensAttached(RequiredLensSlot) &&
		RealityBoard->GetCurrentCell() == RequiredCell &&
		RealityBoard->IsReceivingFrom(SourceEmitter);
	FLinearColor ObservedColor = RevealColor;
	bool bProgressChanged = false;
	if (bUseLensRules)
	{
		EFinalLensType SingleLens = EFinalLensType::None;
		int32 Count = 0;
		for (EFinalLensType Lens : LensSlots)
		{
			if (IsLensType(Lens)) { SingleLens = Lens; ++Count; }
		}
		const FFinalLensRule* Rule = FindLensRule(SingleLens);
		bMatches = HasValidConfiguration() && bBoardsMatch && Rule && Count == 1 &&
			PuzzlePhase == EFinalPuzzlePhase::Inspection &&
			GFrameCounter > LastLensChangeFrame && RealityBoard->HasUpdatedLightSample() &&
			RealityBoard->GetCurrentCell() == Rule->Cell && RealityBoard->IsReceivingFrom(SourceEmitter);
		if (bMatches)
		{
			ObservedColor = Rule->Color;
			const uint8 Bit = 1 << (static_cast<uint8>(SingleLens) - 1);
			if (!(DiscoveredLensMask & Bit))
			{
				DiscoveredLensMask |= Bit;
				bProgressChanged = true;
				ForceNetUpdate();
			}
		}
	}

	if (IsValid(MirrorBoard) && MirrorBoard != RealityBoard)
	{
		MirrorBoard->SetObservedColor(bMatches, ObservedColor);
	}

	if (bColorRevealed != bMatches)
	{
		bColorRevealed = bMatches;
		ForceNetUpdate();
	}
	if (bUseLensRules && PuzzlePhase == EFinalPuzzlePhase::FinalAssembly)
	{
		TrySubmitFinalCombination();
	}
	if (bProgressChanged)
	{
		OnRep_Progress();
	}
}

bool AFinalPuzzleController::HasValidBoards() const
{
	return IsValid(RealityBoard) && IsValid(MirrorBoard) && RealityBoard != MirrorBoard &&
		RealityBoard->IsGridLayoutValid() && MirrorBoard->IsGridLayoutValid();
}

bool AFinalPuzzleController::TryMoveCrystal(FIntPoint CellDelta)
{
	if (!HasAuthority() || IsPuzzleSolved() || !HasValidBoards() || !RealityBoard->TryMoveCrystal(CellDelta))
	{
		return false;
	}
	RefreshPuzzle();
	return true;
}

bool AFinalPuzzleController::IsLensType(EFinalLensType Lens)
{
	return Lens == EFinalLensType::Star || Lens == EFinalLensType::Moon || Lens == EFinalLensType::Sun;
}

const FFinalLensRule* AFinalPuzzleController::FindLensRule(EFinalLensType Lens) const
{
	return LensRules.FindByPredicate([Lens](const FFinalLensRule& Rule) { return Rule.Lens == Lens; });
}

bool AFinalPuzzleController::HasValidConfiguration() const
{
	if (!bUseLensRules || !HasValidBoards() || !IsValid(SourceEmitter) || !IsValid(LensEmitter) ||
		SourceEmitter == LensEmitter || !IsValid(FinalMirror) || FinalMirror == RealityBoard ||
		FinalMirror == MirrorBoard || LensRules.Num() != 3 || FinalLensOrder.Num() != 3 || LensSlots.Num() != 3)
	{
		return false;
	}
	TSet<EFinalLensType> Types, Order;
	TSet<int32> Cells;
	for (const FFinalLensRule& Rule : LensRules)
	{
		if (!IsLensType(Rule.Lens) || !AFinalCrystalBoard::IsValidCell(Rule.Cell) ||
			!FMath::IsFinite(Rule.Color.R) || !FMath::IsFinite(Rule.Color.G) || !FMath::IsFinite(Rule.Color.B) ||
			!FMath::IsFinite(Rule.Color.A) || Rule.Color.R < 0 || Rule.Color.G < 0 || Rule.Color.B < 0 ||
			FMath::Max3(Rule.Color.R, Rule.Color.G, Rule.Color.B) <= KINDA_SMALL_NUMBER ||
			Types.Contains(Rule.Lens) || Cells.Contains(Rule.Cell)) return false;
		for (const FFinalLensRule& Other : LensRules)
		{
			if (&Rule != &Other && Rule.Color.Equals(Other.Color)) return false;
		}
		Types.Add(Rule.Lens);
		Cells.Add(Rule.Cell);
	}
	for (EFinalLensType Lens : FinalLensOrder)
	{
		if (!IsLensType(Lens) || Order.Contains(Lens)) return false;
		Order.Add(Lens);
	}
	return true;
}

bool AFinalPuzzleController::CanSetLensSlot(int32 Slot, EFinalLensType Lens) const
{
	return HasValidConfiguration() && !IsPuzzleSolved() && LensSlots.IsValidIndex(Slot) &&
		IsLensType(Lens) && LensSlots[Slot] == EFinalLensType::None && !LensSlots.Contains(Lens);
}

bool AFinalPuzzleController::TrySetLensSlot(int32 Slot, EFinalLensType Lens)
{
	if (!HasAuthority() || !CanSetLensSlot(Slot, Lens)) return false;
	LensSlots[Slot] = Lens;
	LastLensChangeFrame = GFrameCounter;
	OnRep_LensSlots();
	ForceNetUpdate();
	RefreshPuzzle();
	return true;
}

bool AFinalPuzzleController::TryRemoveLensFromSlot(int32 Slot, EFinalLensType& RemovedLens)
{
	RemovedLens = EFinalLensType::None;
	if (!HasAuthority() || !bUseLensRules || IsPuzzleSolved() || !LensSlots.IsValidIndex(Slot) || !IsLensType(LensSlots[Slot])) return false;
	RemovedLens = LensSlots[Slot];
	LensSlots[Slot] = EFinalLensType::None;
	LastLensChangeFrame = GFrameCounter;
	OnRep_LensSlots();
	ForceNetUpdate();
	RefreshPuzzle();
	return true;
}

EFinalLensType AFinalPuzzleController::GetLensInSlot(int32 Slot) const
{
	return LensSlots.IsValidIndex(Slot) ? LensSlots[Slot] : EFinalLensType::None;
}

bool AFinalPuzzleController::HasDiscoveredLens(EFinalLensType Lens) const
{
	return IsLensType(Lens) && (DiscoveredLensMask & (1 << (static_cast<uint8>(Lens) - 1))) != 0;
}

bool AFinalPuzzleController::TryBeginFinalAssembly()
{
	if (!HasAuthority() || !HasValidConfiguration() || PuzzlePhase != EFinalPuzzlePhase::Inspection ||
		!HasDiscoveredLens(EFinalLensType::Star) || !HasDiscoveredLens(EFinalLensType::Moon) ||
		!HasDiscoveredLens(EFinalLensType::Sun)) return false;
	SetPuzzlePhase(EFinalPuzzlePhase::FinalAssembly);
	RefreshPuzzle();
	return true;
}

bool AFinalPuzzleController::ReturnToInspection()
{
	if (!HasAuthority() || !bUseLensRules || PuzzlePhase != EFinalPuzzlePhase::FinalAssembly) return false;
	SetPuzzlePhase(EFinalPuzzlePhase::Inspection);
	RefreshPuzzle();
	return true;
}

bool AFinalPuzzleController::ReceivesFrom(const ALightReceiver* Receiver, const ALightEmitter* Emitter)
{
	if (!IsValid(Receiver) || !IsValid(Emitter)) return false;
	for (const TWeakObjectPtr<AActor>& Source : Receiver->LightSources)
	{
		if (Source.Get() == Emitter) return true;
	}
	return false;
}

bool AFinalPuzzleController::TrySubmitFinalCombination()
{
	if (!HasAuthority() || !HasValidConfiguration() || PuzzlePhase != EFinalPuzzlePhase::FinalAssembly ||
		GFrameCounter <= LastLensChangeFrame || LensSlots != FinalLensOrder ||
		!ReceivesFrom(FinalMirror, LensEmitter)) return false;
	SetPuzzlePhase(EFinalPuzzlePhase::Solved);
	return true;
}

void AFinalPuzzleController::SetPuzzlePhase(EFinalPuzzlePhase NewPhase)
{
	PuzzlePhase = NewPhase;
	OnRep_Progress();
	ForceNetUpdate();
}

void AFinalPuzzleController::OnRep_LensSlots()
{
	ApplyLensVisuals();
	OnLensSlotsChanged.Broadcast();
}

void AFinalPuzzleController::ApplyLensVisuals()
{
	if (!bUseLensRules || !IsValid(LensEmitter)) return;
	TArray<UStaticMeshComponent*> Components;
	LensEmitter->GetComponents(Components);
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const FName Name(*FString::Printf(TEXT("Lens_%02d"), Slot + 1));
		for (UStaticMeshComponent* Component : Components)
		{
			if (Component->GetFName() != Name) continue;
			const EFinalLensType Lens = GetLensInSlot(Slot);
			const int32 MeshIndex = static_cast<int32>(Lens) - 1;
			const bool bVisible = IsLensType(Lens);
			if (bVisible && LensMeshes.IsValidIndex(MeshIndex) && IsValid(LensMeshes[MeshIndex]))
			{
				Component->SetStaticMesh(LensMeshes[MeshIndex]);
			}
			Component->SetHiddenInGame(!bVisible);
			Component->SetVisibility(bVisible);
		}
	}
}

void AFinalPuzzleController::OnRep_Progress()
{
	OnProgressChanged.Broadcast();
	if (IsPuzzleSolved() && !bSolvedEventSent)
	{
		bSolvedEventSent = true;
		OnPuzzleSolved.Broadcast();
	}
}

int32 AFinalPuzzleController::GetMirroredCell(int32 RealityCell) const
{
	if (!AFinalCrystalBoard::IsValidCell(RealityCell))
	{
		return INDEX_NONE;
	}
	const int32 Side = AFinalCrystalBoard::GridSide;
	const int32 Column = RealityCell % Side;
	const int32 Row = RealityCell / Side;
	return (bReverseRows ? Side - 1 - Row : Row) * Side +
		(bReverseColumns ? Side - 1 - Column : Column);
}

bool AFinalPuzzleController::SynchronizeBoards()
{
	return HasAuthority() && HasValidBoards() &&
		MirrorBoard->SetCurrentCell(GetMirroredCell(RealityBoard->GetCurrentCell()));
}

void AFinalPuzzleController::HandleRealityCellChanged(int32 NewCell)
{
	RefreshPuzzle();
}

void AFinalPuzzleController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(RealityBoard))
	{
		RealityBoard->OnCellChanged.RemoveDynamic(this, &AFinalPuzzleController::HandleRealityCellChanged);
	}
	if (HasAuthority() && IsValid(MirrorBoard) && MirrorBoard != RealityBoard)
	{
		MirrorBoard->SetObservedColor(false, RevealColor);
	}
	Super::EndPlay(EndPlayReason);
}

void AFinalPuzzleController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFinalPuzzleController, bColorRevealed);
	DOREPLIFETIME(AFinalPuzzleController, LensSlots);
	DOREPLIFETIME(AFinalPuzzleController, DiscoveredLensMask);
	DOREPLIFETIME(AFinalPuzzleController, PuzzlePhase);
}
