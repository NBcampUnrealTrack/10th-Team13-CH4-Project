#include "FinalPuzzleController.h"
#include "Algo/Count.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Pawn.h"
#include "../MSAGameMode.h"
#include "../MSAPlayerController.h"
#include "../MSAPlayerState.h"
#include "../Cinematics/OutroSequenceDirector.h"
#include "../Environment/FinalPortalView.h"
#include "../Inventory/InventoryComponent.h"
#include "../UI/MSAClearWidget.h"
#include "Blueprint/UserWidget.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

#include "FinalCrystalBoard.h"
#include "LightEmitter.h"
#include "LightReceiver.h"
#include "ReflectionPuzzleGate.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"

#if WITH_EDITOR
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"

FAutoConsoleCommandWithWorldArgsAndOutputDevice AFinalPuzzleController::ClearFinalPuzzleCommand(
	TEXT("Arukiel.ClearFinalPuzzle"),
	TEXT("Mark the final puzzle solved from the MainLevel PIE host and open the outro portal."),
	FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&AFinalPuzzleController::ClearFinalPuzzleForPIE),
	ECVF_Cheat);

void AFinalPuzzleController::ClearFinalPuzzleForPIE(const TArray<FString>&, UWorld* World, FOutputDevice& Output)
{
	if (!World || World->WorldType != EWorldType::PIE || World->bIsTearingDown || !World->HasBegunPlay() ||
		World->GetNetMode() == NM_Client ||
		UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) != TEXT("/Game/Maps/L_MainLevel"))
	{
		Output.Log(TEXT("Arukiel.ClearFinalPuzzle: Run this command from the host window after entering MainLevel in PIE."));
		return;
	}

	AFinalPuzzleController* Puzzle = nullptr;
	for (TActorIterator<AFinalPuzzleController> It(World); It; ++It)
	{
		if (!It->HasAuthority() || !It->bUseLinkedLightInput || !It->HasValidConfiguration())
		{
			continue;
		}
		if (Puzzle)
		{
			Output.Log(TEXT("Arukiel.ClearFinalPuzzle: More than one final puzzle matches in this level."));
			return;
		}
		Puzzle = *It;
	}

	if (!Puzzle)
	{
		Output.Log(TEXT("Arukiel.ClearFinalPuzzle: No configured final puzzle was found in MainLevel."));
		return;
	}
	if (Puzzle->IsPuzzleSolved())
	{
		Output.Log(TEXT("Arukiel.ClearFinalPuzzle: The final puzzle is already solved."));
		return;
	}

	Puzzle->SetPuzzlePhase(EFinalPuzzlePhase::Solved);
	Output.Log(TEXT("Arukiel.ClearFinalPuzzle: The final puzzle is solved."));
}
#endif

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
	// M4에서 장착한 렌즈 슬롯을 M5에서도 그대로 씀
	if (HasValidConfiguration() && bUseLinkedLightInput)
	{
		SourceEmitter->SetSharedLensPuzzle(this);
		LensEmitter->SetSharedLensPuzzle(this);
		ApplyLensVisuals();
	}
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
	// 열림 조건이 없으면 바로 최종 퍼즐 시작
	if (HasAuthority() && bUseLinkedLightInput && !IsValid(ActivationGate))
	{
		bFinalModeActive = true;
	}
	OnRep_FinalModeActive();
	RefreshPuzzle();
}

void AFinalPuzzleController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// M4 보드판이 열리면 최종 퍼즐로 전환
	if (!bFinalModeActive && bUseLinkedLightInput && IsValid(ActivationGate) && ActivationGate->IsOpen())
	{
		bFinalModeActive = true;
		OnRep_FinalModeActive();
		ForceNetUpdate();
	}
	UpdateLinkedLight();
	RefreshPuzzle();
}

void AFinalPuzzleController::OnRep_FinalModeActive()
{
	if (!bFinalModeActive || bFinalModeApplied)
	{
		return;
	}
	bFinalModeApplied = true;
	// 현실 영사기는 현실, 거울 영사기는 거울 플레이어가 조작
	if (SourceEmitter) SourceEmitter->EnterFinalPuzzleMode(true);
	if (LensEmitter) LensEmitter->EnterFinalPuzzleMode(false);
	if (HasAuthority() && IsValid(SourceEmitter) && IsValid(LensEmitter) && HasValidBoards())
	{
		// Match each emitter's yaw to the same logical board column.
		const FVector RealityColumnAxis = RealityBoard->GetActorTransform().TransformVector(FVector::ForwardVector);
		const FVector MirrorColumnAxis = MirrorBoard->GetActorTransform().TransformVector(FVector::ForwardVector);
		const double RealitySide = FVector::DotProduct(RealityColumnAxis, LensEmitter->GetActorRightVector());
		const double MirrorSide = FVector::DotProduct(MirrorColumnAxis, SourceEmitter->GetActorRightVector());
		const bool bReverseYaw = RealitySide * MirrorSide * (bReverseColumns ? -1.0 : 1.0) < 0.0;
		LensEmitter->LinkFinalAim(SourceEmitter, bReverseYaw);
	}
	if (SourceEmitter) SourceEmitter->FinalLightInput->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	if (LensEmitter) LensEmitter->FinalLightInput->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	// M1 튜토리얼 수광기가 최종 빛 길을 막지 않게(이 영사기들을 튜토리얼 광원으로 쓰는 수광기만)
	if (const FObjectProperty* TutorialProp = FindFProperty<FObjectProperty>(ALightReceiver::StaticClass(), TEXT("TutorialEmitter")))
	{
		for (TActorIterator<ALightReceiver> It(GetWorld()); It; ++It)
		{
			const UObject* Tutorial = TutorialProp->GetObjectPropertyValue_InContainer(*It);
			if (Tutorial && (Tutorial == SourceEmitter || Tutorial == LensEmitter) && *It != FinalMirror)
			{
				It->SetActorEnableCollision(false);
			}
		}
	}
	ApplyLensVisuals();
}

void AFinalPuzzleController::RefreshPuzzle()
{
	if (!HasAuthority() || bDiaryBadEnding)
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
			!IsPuzzleSolved() &&
			GFrameCounter > LastLensChangeFrame && RealityBoard->HasUpdatedLightSample() &&
			RealityBoard->GetCurrentCell() == Rule->Cell &&
			(!bUseLinkedLightInput || GetActiveLightWorld() == EPlayerWorld::Mirror) &&
			RealityBoard->IsReceivingFrom(bUseLinkedLightInput ? LensEmitter.Get() : SourceEmitter.Get());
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
	// 렌즈 3개를 정답 순서로 끼우고 최종 거울에 빛을 보내면 엔딩(색을 다 찾기 전이어도)
	if (bUseLensRules && !IsPuzzleSolved())
	{
		TrySubmitFinalCombination();
	}
	if (bProgressChanged)
	{
		OnRep_Progress();
		TryBeginFinalAssembly();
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

bool AFinalPuzzleController::TryMoveCrystalFromMirror(FIntPoint MirrorCellDelta)
{
	return TryMoveCrystal(FIntPoint(bReverseColumns ? -MirrorCellDelta.X : MirrorCellDelta.X,
		bReverseRows ? -MirrorCellDelta.Y : MirrorCellDelta.Y));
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
	if (!HasAuthority() || !HasValidConfiguration() || IsPuzzleSolved() ||
		GFrameCounter <= LastLensChangeFrame || LensSlots != FinalLensOrder ||
		(bUseLinkedLightInput && GetActiveLightWorld() != EPlayerWorld::Reality) ||
		!ReceivesFrom(FinalMirror, LensEmitter) || bDiaryBadEnding) return false;

	if (const APawn* RealityPawn = RealityLightCaster.Get())
	{
		if (AMSAPlayerController* PC = Cast<AMSAPlayerController>(RealityPawn->GetController()))
		{
			if (const AMSAPlayerState* State = PC->GetPlayerState<AMSAPlayerState>(); State && CanOfferDiaryChoice(*State, FinalMirror))
			{
				OfferDiaryChoice(*PC);
				return false;
			}
		}
	}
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
	// 세 칸 모두 1번 칸과 같은 방향(BP의 Lens_03이 반대로 돌아가 있음)
	const UStaticMeshComponent* const* First = Components.FindByPredicate([](const UStaticMeshComponent* C) { return C->GetFName() == TEXT("Lens_01"); });
	const FRotator SlotRotation = First ? (*First)->GetRelativeRotation() : FRotator::ZeroRotator;
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const FName Name(*FString::Printf(TEXT("Lens_%02d"), Slot + 1));
		for (UStaticMeshComponent* Component : Components)
		{
			if (Component->GetFName() != Name) continue;
			if (First) Component->SetRelativeRotation(SlotRotation);
			const EFinalLensType Lens = GetLensInSlot(Slot);
			const int32 MeshIndex = static_cast<int32>(Lens) - 1;
			const bool bVisible = IsLensType(Lens);
			if (bVisible && LensMeshes.IsValidIndex(MeshIndex) && IsValid(LensMeshes[MeshIndex]))
			{
				Component->SetStaticMesh(LensMeshes[MeshIndex]);
			}
			Component->SetHiddenInGame(!bVisible);
			Component->SetVisibility(bVisible);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}

void AFinalPuzzleController::OnRep_Progress()
{
	OnProgressChanged.Broadcast();
	if (IsPuzzleSolved() && !bSolvedEventSent)
	{
		bSolvedEventSent = true;
		if (HasAuthority())
		{
			if (AMSAGameMode* Mode = GetWorld()->GetAuthGameMode<AMSAGameMode>()) Mode->CompleteFinalPuzzle(this);
		}
		OnPuzzleSolved.Broadcast();
		UOutroSequenceDirector* Outro = GetWorld()->GetSubsystem<UOutroSequenceDirector>();
		bFinalPortalOpened = Outro && bUseLinkedLightInput && Outro->OpenFinalPortal(*this);
		if (!bFinalPortalOpened)
		{
			ShowClearScreen();
			return;
		}
		if (IsValid(FinalPortalTraveler))
		{
			OnRep_FinalPortalTraveler();
		}
		else if (UFinalPortalView* View = GetWorld()->GetSubsystem<UFinalPortalView>())
		{
			View->OpenForPuzzle(*this);
		}
	}
}

void AFinalPuzzleController::RecordFinalPortalTraveler(APawn& Pawn)
{
	if (HasAuthority() && IsPuzzleSolved() && !FinalPortalTraveler && Pawn.GetWorld() == GetWorld())
	{
		FinalPortalTraveler = &Pawn;
		OnRep_FinalPortalTraveler();
		ForceNetUpdate();
	}
}

void AFinalPuzzleController::OnRep_FinalPortalTraveler()
{
	if (!bFinalPortalOpened || bFinalPortalEndingStarted || !IsValid(FinalPortalTraveler))
	{
		return;
	}
	bFinalPortalEndingStarted = true;
	if (UFinalPortalView* View = GetWorld()->GetSubsystem<UFinalPortalView>())
	{
		View->Close();
	}
	if (UOutroSequenceDirector* Outro = GetWorld()->GetSubsystem<UOutroSequenceDirector>())
	{
		Outro->OnPortalTravelerArrived(*FinalPortalTraveler);
		if (Outro->TryPlay(FSimpleDelegate::CreateUObject(this, &AFinalPuzzleController::ShowClearScreen)))
		{
			return;
		}
	}
	ShowClearScreen();
}

void AFinalPuzzleController::ShowClearScreen()
{
	// 서버·클라이언트 각자 자기 화면(로컬 플레이어)에만 띄움
	const TSubclassOf<UUserWidget> WidgetClass = ClearWidgetClass ? ClearWidgetClass : TSubclassOf<UUserWidget>(UMSAClearWidget::StaticClass());
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AMSAPlayerController* PC = Cast<AMSAPlayerController>(It->Get()))
		{
			PC->ShowClearNotification(WidgetClass);
			if (PC->IsLocalController() && bFinalPortalEndingStarted && IsValid(FinalPortalTraveler) && !bDiaryBadEnding)
			{
				PC->NotifyPostClearEnding(*this);
			}
		}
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
	if (HasAuthority() && bUseLinkedLightInput)
	{
		if (SourceEmitter) SourceEmitter->SetFinalBeamEnabled(false);
		if (LensEmitter) LensEmitter->SetFinalBeamEnabled(false);
	}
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
	DOREPLIFETIME(AFinalPuzzleController, bLinkedLightPowered);
	DOREPLIFETIME(AFinalPuzzleController, bFinalModeActive);
	DOREPLIFETIME(AFinalPuzzleController, bColorRevealed);
	DOREPLIFETIME(AFinalPuzzleController, LensSlots);
	DOREPLIFETIME(AFinalPuzzleController, DiscoveredLensMask);
	DOREPLIFETIME(AFinalPuzzleController, PuzzlePhase);
	DOREPLIFETIME(AFinalPuzzleController, FinalPortalTraveler);
	DOREPLIFETIME(AFinalPuzzleController, bDiaryRescueAccepted);
	DOREPLIFETIME(AFinalPuzzleController, bDiaryBadEnding);
}

bool AFinalPuzzleController::ContainsInteractionTarget(const AActor* Target) const
{
	return bUseLinkedLightInput && bFinalModeActive && Target && (Target == SourceEmitter || Target == LensEmitter ||
		Target == RealityBoard || Target == MirrorBoard);
}

// 튜토리얼 잠금이 풀리면 현실 영사기의 렌즈 슬롯 조작을 허용함
bool AFinalPuzzleController::CanInteractWithLensEmitter(const ALightEmitter* Emitter) const
{
	return IsValid(Emitter) && Emitter == LensEmitter && bUseLinkedLightInput &&
		Emitter->CanControlAim() && !IsPuzzleSolved() && !bDiaryBadEnding && HasValidConfiguration();
}

bool AFinalPuzzleController::HasAllLensesInstalled() const
{
	return LensSlots.Num() == 3 && !LensSlots.Contains(EFinalLensType::None);
}

FName AFinalPuzzleController::GetLensItemId(EFinalLensType Lens)
{
	switch (Lens)
	{
	case EFinalLensType::Star: return TEXT("StarLens");
	case EFinalLensType::Moon: return TEXT("MoonLens");
	case EFinalLensType::Sun: return TEXT("SunLens");
	default: return NAME_None;
	}
}

bool AFinalPuzzleController::TryUseLensSlot(
	int32 Slot,
	UInventoryComponent* Inventory,
	FName SelectedLensID)
{
	// 서버에서만 실행하고 유효한 슬롯인지 확인
	if (!HasAuthority() || !Inventory ||
		IsPuzzleSolved() || !LensSlots.IsValidIndex(Slot))
	{
		return false;
	}

	// 이미 렌즈가 장착된 슬롯이면 기존 렌즈 회수
	if (IsLensType(LensSlots[Slot]))
	{
		EFinalLensType RemovedLens;

		if (Inventory->GetItemCount() >= Inventory->MaxSlots ||
			!TryRemoveLensFromSlot(Slot, RemovedLens))
		{
			return false;
		}

		if (!Inventory->AddItem(GetLensItemId(RemovedLens)))
		{
			ensure(TrySetLensSlot(Slot, RemovedLens));
			return false;
		}

	

		return true;
	}

	// 인벤토리에서 선택한 렌즈 ID를 렌즈 타입으로 변환
	EFinalLensType SelectedLens = EFinalLensType::None;

	if (SelectedLensID == TEXT("StarLens"))
	{
		SelectedLens = EFinalLensType::Star;
	}
	else if (SelectedLensID == TEXT("MoonLens"))
	{
		SelectedLens = EFinalLensType::Moon;
	}
	else if (SelectedLensID == TEXT("SunLens"))
	{
		SelectedLens = EFinalLensType::Sun;
	}
	else
	{
		return false;
	}

	// 서버에서 실제 렌즈 보유 여부와 장착 가능 여부 확인
	if (!Inventory->HasItem(SelectedLensID) ||
		!CanSetLensSlot(Slot, SelectedLens))
	{
		return false;
	}

	// 인벤토리에서 렌즈 제거
	if (!Inventory->RemoveItem(SelectedLensID))
	{
		return false;
	}

	// 영사기 슬롯에 렌즈 장착
	if (!TrySetLensSlot(Slot, SelectedLens))
	{
		// 장착에 실패하면 인벤토리로 복구
		ensure(Inventory->AddItem(SelectedLensID));
		return false;
	}

	if (IsValid(LensEmitter))
	{
		MulticastLensAttachedSound(LensEmitter->GetActorLocation());
	}

	return true;
}

ALightEmitter* AFinalPuzzleController::GetLightInputEmitter(EPlayerWorld PlayerWorld) const
{
	if (!bUseLinkedLightInput || !bFinalModeActive || IsPuzzleSolved() || bDiaryBadEnding)
	{
		return nullptr;
	}

	switch (PlayerWorld)
	{
	case EPlayerWorld::Mirror: return SourceEmitter.Get();
	case EPlayerWorld::Reality: return LensEmitter.Get();
	default: return nullptr;
	}
}

EPlayerWorld AFinalPuzzleController::GetActiveLightWorld() const
{
	const auto IsCastingFromWorld = [this](const APawn* Pawn, EPlayerWorld World)
	{
		const AMSAPlayerState* State = Pawn && Pawn->GetController() ? Pawn->GetPlayerState<AMSAPlayerState>() : nullptr;
		return State && State->GetPlayerWorld() == World && IsValid(GetLightInputEmitter(World));
	};
	const bool bRealityCasting = IsCastingFromWorld(RealityLightCaster.Get(), EPlayerWorld::Reality);
	const bool bMirrorCasting = IsCastingFromWorld(MirrorLightCaster.Get(), EPlayerWorld::Mirror);
	// When both players cast, give the world needed for the current lens setup priority.
	if (bMirrorCasting && (!bRealityCasting || Algo::CountIf(LensSlots, &IsLensType) == 1))
	{
		return EPlayerWorld::Mirror;
	}
	return bRealityCasting ? EPlayerWorld::Reality : EPlayerWorld::Unassigned;
}

void AFinalPuzzleController::SetLightPower(APawn* Pawn, bool bPowered)
{
	if (!HasAuthority() || !bUseLinkedLightInput || !bFinalModeActive || !IsValid(Pawn))
	{
		return;
	}

	if (bPowered)
	{
		const AMSAPlayerState* State = Pawn->GetController() ? Pawn->GetPlayerState<AMSAPlayerState>() : nullptr;
		if (!State || !IsValid(GetLightInputEmitter(State->GetPlayerWorld())))
		{
			return;
		}
		TWeakObjectPtr<APawn>& Caster = State->GetPlayerWorld() == EPlayerWorld::Mirror
			? MirrorLightCaster : RealityLightCaster;
		Caster = Pawn;
	}
	else
	{
		if (RealityLightCaster == Pawn) RealityLightCaster.Reset();
		if (MirrorLightCaster == Pawn) MirrorLightCaster.Reset();
	}
	UpdateLinkedLight();
}

void AFinalPuzzleController::UpdateLinkedLight()
{
	if (!HasAuthority() || !bUseLinkedLightInput || !bFinalModeActive)
	{
		return;
	}

	bLinkedLightPowered = GetActiveLightWorld() != EPlayerWorld::Unassigned;
	if (SourceEmitter) SourceEmitter->SetFinalBeamEnabled(bLinkedLightPowered);
	if (LensEmitter) LensEmitter->SetFinalBeamEnabled(bLinkedLightPowered);
}

void AFinalPuzzleController::MulticastLensAttachedSound_Implementation(
	FVector SoundLocation)
{
	if (GetNetMode() != NM_DedicatedServer && LensAttachSound)
	{
		UGameplayStatics::PlaySoundAtLocation(
			this,
			LensAttachSound.Get(),
			SoundLocation,
			0.4f
		);
	}
}

bool AFinalPuzzleController::CanOfferDiaryChoice(const AMSAPlayerState& State, const AActor* Target) const
{
	return Target && Target == FinalMirror && bFinalModeActive && !IsPuzzleSolved() &&
		!bDiaryRescueAccepted && !bDiaryBadEnding && State.HasReadAllDiaryPages() && LensSlots == FinalLensOrder;
}

void AFinalPuzzleController::OfferDiaryChoice(AMSAPlayerController& Controller)
{
	const AMSAPlayerState* State = Controller.GetPlayerState<AMSAPlayerState>();
	if (!HasAuthority() || !State || PendingDiaryChoice.Get() == &Controller ||
		!CanOfferDiaryChoice(*State, FinalMirror))
	{
		return;
	}
	PendingDiaryChoice = &Controller;
	SetLightPower(Controller.GetPawn(), false);
	Controller.ClientOfferDiaryChoice(this);
}

bool AFinalPuzzleController::ResolveDiaryChoice(AMSAPlayerController& Controller, bool bRescue)
{
	const AMSAPlayerState* State = Controller.GetPlayerState<AMSAPlayerState>();
	if (!HasAuthority() || PendingDiaryChoice.Get() != &Controller || !State || !State->HasReadAllDiaryPages() ||
		!bFinalModeActive || IsPuzzleSolved() || bDiaryRescueAccepted || bDiaryBadEnding)
	{
		return false;
	}

	PendingDiaryChoice.Reset();
	if (bRescue)
	{
		bDiaryRescueAccepted = true;
	}
	else
	{
		bDiaryBadEnding = true;
		RealityLightCaster.Reset();
		MirrorLightCaster.Reset();
		UpdateLinkedLight();
		OnRep_DiaryBadEnding();
	}
	ForceNetUpdate();
	return true;
}

void AFinalPuzzleController::OnRep_DiaryBadEnding()
{
	if (!bDiaryBadEnding || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AMSAPlayerController* PC = Cast<AMSAPlayerController>(It->Get()); PC && PC->IsLocalController())
		{
			const AMSAPlayerState* State = PC->GetPlayerState<AMSAPlayerState>();
			const bool bReality = State && State->GetPlayerWorld() == EPlayerWorld::Reality;
			PC->StartDiaryEnding(*this, bReality ? BadEndingRealitySequence : BadEndingMirrorSequence);
		}
	}
}
