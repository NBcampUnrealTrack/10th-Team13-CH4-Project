#include "ConstellationChessBoard.h"
#include "PuzzleRewardDrawer.h"
#include "../Environment/MSAHintBookshelf.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
const TArray<FIntPoint>* FindAnswerPath(FName PatternId)
{
	//문양 8x8 판 그림
	static const TMap<FName, TArray<FIntPoint>> AnswerPaths = {
		{FName(TEXT("Swan")), {
			{1, 0}, {1, 1}, {2, 1}, {2, 2}, {3, 2}, {3, 3},
			{4, 3}, {4, 2}, {5, 2}, {5, 1}, {5, 0}, {6, 0},
			{6, 1}, {7, 1}, {7, 2}, {7, 3}, {7, 4}, {7, 5},
			{6, 5}, {6, 6}, {5, 6}, {4, 6}, {4, 5}, {3, 5},
			{2, 5}, {2, 6}, {1, 6}, {1, 7}, {2, 7}
		}},
		{FName(TEXT("Whale")), {
			{3, 0}, {2, 0}, {2, 1}, {1, 1}, {1, 2}, {1, 3},
			{2, 3}, {2, 4}, {3, 4}, {3, 5}, {2, 5}, {1, 5},
			{1, 4}, {0, 4}, {0, 5}, {0, 6}, {1, 6}, {1, 7},
			{2, 7}, {3, 7}, {3, 6}, {4, 6}, {5, 6}, {5, 5},
			{6, 5}, {6, 4}, {6, 3}, {6, 2}, {6, 1}, {5, 1},
			{5, 0}, {4, 0}
		}},
		{FName(TEXT("Fox")), {
			// 여우 얼굴 아래쪽에서 시작해 코끝에서 경로를 마칩니다.
			{6, 3}, {6, 2}, {5, 2}, {5, 1}, {4, 1}, {4, 0},
			{3, 0}, {2, 0}, {1, 0}, {0, 0}, {0, 1}, {1, 1},
			{1, 2}, {2, 2}, {2, 3}, {2, 4}, {2, 5}, {1, 5},
			{1, 6}, {0, 6}, {0, 7}, {1, 7}, {2, 7}, {3, 7},
			{4, 7}, {4, 6}, {5, 6}, {5, 5}, {6, 5}, {6, 4},
			{7, 4}, {7, 3}
		}},
		{FName(TEXT("Crown")), {
			{6, 3}, {6, 2}, {6, 1}, {5, 1}, {4, 1}, {4, 0},
			{3, 0}, {2, 0}, {2, 1}, {3, 1}, {3, 2}, {4, 2},
			{4, 3}, {3, 3}, {2, 3}, {1, 3}, {0, 3}, {0, 4},
			{1, 4}, {2, 4}, {3, 4}, {4, 4}, {4, 5}, {3, 5},
			{3, 6}, {2, 6}, {2, 7}, {3, 7}, {4, 7}, {4, 6},
			{5, 6}, {6, 6}, {6, 5}, {6, 4}
		}},
		{FName(TEXT("Bow")), {
			{3, 1}, {3, 2}, {2, 2}, {2, 3}, {1, 3}, {1, 4},
			{0, 4}, {0, 5}, {1, 5}, {1, 6}, {2, 6}, {2, 7},
			{3, 7}, {4, 7}, {5, 7}, {5, 6}, {6, 6}, {6, 5},
			{7, 5}, {7, 4}, {6, 4}, {6, 3}, {5, 3}, {5, 2},
			{5, 1}, {4, 1}, {4, 2}, {4, 3}, {4, 4}, {4, 5}
		}},
		{FName(TEXT("Sailboat")), {
			{4, 3}, {3, 3}, {2, 3}, {1, 3}, {1, 4}, {2, 4},
			{2, 5}, {3, 5}, {3, 6}, {4, 6}, {5, 6}, {5, 7},
			{6, 7}, {6, 6}, {7, 6}, {7, 5}, {7, 4}, {7, 3},
			{7, 2}, {7, 1}, {6, 1}, {6, 0}, {5, 0}, {5, 1},
			{5, 2}, {5, 3}, {5, 4}, {5, 5}
		}}
	};
	return AnswerPaths.Find(PatternId);
}
}


AConstellationChessBoard::AConstellationChessBoard()
{
 	PrimaryActorTick.bCanEverTick = true;

	//두 세계가 떨어져 있어도 양쪽 플레이어에게 같은 경로를 전달
	bReplicates = true;
	bAlwaysRelevant = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	GridOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("GridOrigin"));
	GridOrigin->SetupAttachment(SceneRoot);

	GridOrigin->SetRelativeLocation(FVector(0.0, 0.0, 4.0));

	PieceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PieceMesh"));
	PieceMesh->SetupAttachment(GridOrigin);
	PieceMesh->SetMobility(EComponentMobility::Movable);

	PieceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	TopViewCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("TopViewCamera"));
	TopViewCamera->SetupAttachment(SceneRoot);

	TopViewCamera->SetRelativeLocation(FVector(0.0f, 0.0f, 300.0f));
	TopViewCamera->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	TopViewCamera->SetFieldOfView(45.0f);
	TopViewCamera->bUsePawnControlRotation = false;

	//카메라 앞에 배치해 두 판의 탑뷰에서 같은 위치에 보임
	ResultText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("ResultText"));
	ResultText->SetupAttachment(TopViewCamera);
	ResultText->SetRelativeLocation(FVector(220.0, 0.0, 30.0));
	ResultText->SetRelativeRotation(FRotator(0.0, 180.0, 0.0));
	ResultText->SetHorizontalAlignment(EHTA_Center);
	ResultText->SetWorldSize(9.0f);
	ResultText->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ResultText->SetVisibility(false);

	InteractionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBox"));
	InteractionBox->SetupAttachment(SceneRoot);
	InteractionBox->InitBoxExtent(FVector(90.0f, 90.0f, 15.0f));
	InteractionBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void AConstellationChessBoard::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AConstellationChessBoard, PuzzleState);
}

EPlayerWorld AConstellationChessBoard::GetBoardWorld() const
{
	if (ActorHasTag(FName(TEXT("ChessBoard.Reality"))))
	{
		return EPlayerWorld::Reality;
	}

	if (ActorHasTag(FName(TEXT("ChessBoard.Mirror"))))
	{
		return EPlayerWorld::Mirror;
	}

	return EPlayerWorld::Unassigned;
}

const AConstellationChessBoard* AConstellationChessBoard::GetStateBoard() const
{
	return GetBoardWorld() == EPlayerWorld::Mirror ? OtherBoard.Get() : this;
}

void AConstellationChessBoard::ActivatePattern(FName PatternId)
{
	if (!HasAuthority() || GetBoardWorld() == EPlayerWorld::Mirror ||
		PuzzleState.PatternId == PatternId)
	{
		return;
	}

	const TArray<FIntPoint>* AnswerPath = FindAnswerPath(PatternId);
	if (!AnswerPath)
	{
		return;
	}

	PuzzleState.PatternId = PatternId;
	PuzzleState.WalkedCells = { (*AnswerPath)[0] };
	OnRep_PuzzleState();
	ForceNetUpdate();
}

bool AConstellationChessBoard::ResetProgress()
{
	if (!HasAuthority() || IsSolved())
	{
		return false;
	}

	//거울 보드의 요청도 실제 상태를 가진 현실 보드로 넘김
	if (GetBoardWorld() == EPlayerWorld::Mirror)
	{
		AConstellationChessBoard* RealityBoard = OtherBoard.Get();
		return RealityBoard && RealityBoard->ResetProgress();
	}

	const TArray<FIntPoint>* AnswerPath = FindAnswerPath(PuzzleState.PatternId);
	if (!AnswerPath || AnswerPath->IsEmpty())
	{
		return false;
	}

	//이동 기록에 시작 칸만 남겨 고양이와 경로 표시를 초기화함
	PuzzleState.WalkedCells = { (*AnswerPath)[0] };
	OnRep_PuzzleState();
	ForceNetUpdate();
	return true;
}

FName AConstellationChessBoard::GetActivePatternId() const
{
    const AConstellationChessBoard* Board = GetStateBoard();
    return Board ? Board->PuzzleState.PatternId : NAME_None;
}

TArray<FIntPoint> AConstellationChessBoard::GetAnswerCells(FName PatternId)
{
    const TArray<FIntPoint>* Path = FindAnswerPath(PatternId);
    return Path ? *Path : TArray<FIntPoint>();
}

bool AConstellationChessBoard::IsSolved() const
{
	const AConstellationChessBoard* StateBoard = GetStateBoard();
	const TArray<FIntPoint>* AnswerPath = StateBoard
		? FindAnswerPath(StateBoard->PuzzleState.PatternId)
		: nullptr;
	return AnswerPath && StateBoard->PuzzleState.WalkedCells == *AnswerPath;
}

bool AConstellationChessBoard::TryMove(EPlayerWorld PlayerWorld, const FIntPoint& ViewDelta)
{
	if (!HasAuthority() || Tiles.Num() != 64)
	{
		return false;
	}

	//거울판의 요청도 현실 판의 공용 경로에 적용
	if (GetBoardWorld() == EPlayerWorld::Mirror)
	{
		AConstellationChessBoard* RealityBoard = OtherBoard.Get();
		return RealityBoard && RealityBoard->TryMove(PlayerWorld, ViewDelta);
	}

	const TArray<FIntPoint>* AnswerPath = FindAnswerPath(PuzzleState.PatternId);
	TArray<FIntPoint>& WalkedCells = PuzzleState.WalkedCells;
	if (!AnswerPath || WalkedCells.IsEmpty() || WalkedCells == *AnswerPath)
	{
		return false;
	}

	FIntPoint BoardDelta = ViewDelta;
	if (PlayerWorld == EPlayerWorld::Reality)
	{
		if (ViewDelta.Y != 0 || (ViewDelta.X != -1 && ViewDelta.X != 1))
		{
			return false;
		}
	}
	else if (PlayerWorld == EPlayerWorld::Mirror)
	{
		if (ViewDelta.X != 0 || (ViewDelta.Y != -1 && ViewDelta.Y != 1))
		{
			return false;
		}

		//거울 화면의 좌우 입력을 현실 판 기준으로 바꾸기
		BoardDelta.Y = -ViewDelta.Y;
	}
	else
	{
		return false;
	}

	const FIntPoint NextCell = GetCurrentCell() + BoardDelta;
	if (NextCell.X < 0 || NextCell.X >= 8 || NextCell.Y < 0 || NextCell.Y >= 8)
	{
		return false;
	}

	if (WalkedCells.Num() >= 2 && NextCell == WalkedCells.Last(1))
	{
		WalkedCells.Pop(EAllowShrinking::No);
	}
	else
	{
		WalkedCells.Add(NextCell);
	}

	if (NextCell == AnswerPath->Last())
	{
		if (IsSolved())
		{
			if (IsValid(RewardDrawer))
			{
				RewardDrawer->OpenReward();
			}

			// StarLens 자동 지급 제거
			// 아이템은 E키로 직접 획득
		}
	}

	// 서버 화면도 클라이언트의 복제 알림과 같은 표시 갱신을 사용
	OnRep_PuzzleState();
	ForceNetUpdate();
	MulticastPieceMoved(
		NextCell == AnswerPath->Last(),
		IsSolved()
	);

	return true;
}

FIntPoint AConstellationChessBoard::GetCurrentCell() const
{
	const AConstellationChessBoard* StateBoard = GetStateBoard();
	return StateBoard && !StateBoard->PuzzleState.WalkedCells.IsEmpty()
		? StateBoard->PuzzleState.WalkedCells.Last()
		: FIntPoint(0, 0);
}

void AConstellationChessBoard::BeginPlay()
{
	Super::BeginPlay();

	AlignMirrorCameraWithHintShelf();
	if (!CacheTiles())
	{
		return;
	}

	const EPlayerWorld BoardWorld = GetBoardWorld();
	if (BoardWorld != EPlayerWorld::Unassigned)
	{
		const EPlayerWorld OtherWorld = BoardWorld == EPlayerWorld::Reality
			? EPlayerWorld::Mirror
			: EPlayerWorld::Reality;

		for (TActorIterator<AConstellationChessBoard> It(GetWorld()); It; ++It)
		{
			if (It->GetBoardWorld() == OtherWorld)
			{
				OtherBoard = *It;
				break;
			}
		}
	}

	const bool bStandalonePreview = bPreviewFirstTwoMoves && GetNetMode() == NM_Standalone &&
		BoardWorld != EPlayerWorld::Mirror;
	if (BoardWorld == EPlayerWorld::Unassigned || bStandalonePreview)
	{
		ActivatePattern(FName(TEXT("Bow")));
	}

	RefreshPieceVisual();

	if (bStandalonePreview)
	{
		TryMove(EPlayerWorld::Mirror, FIntPoint(0, -1));
		TryMove(EPlayerWorld::Reality, FIntPoint(-1, 0));
	}
}

void AConstellationChessBoard::OnRep_PuzzleState()
{
	RefreshPieceVisual();

	if (AConstellationChessBoard* MirrorBoard = OtherBoard.Get())
	{
		MirrorBoard->RefreshPieceVisual();
	}
}

void AConstellationChessBoard::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const AConstellationChessBoard* StateBoard = GetStateBoard();
	if (!StateBoard || Tiles.Num() != 64)
	{
		return;
	}

	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ResultText->SetVisibility(PC && PC->IsLocalController() && PC->GetViewTarget() == this);

	const TArray<FIntPoint>* AnswerPath = FindAnswerPath(StateBoard->PuzzleState.PatternId);
	if (!AnswerPath)
	{
		return;
	}

	const TArray<FIntPoint>& Trail = StateBoard->PuzzleState.WalkedCells;
	const FVector LineOffset = GetActorUpVector() * 2.0f;

	//도착 칸만 표시하고 문양의 전체 경로는 직접 그리게 표시
	DrawDebugSphere(GetWorld(), GetCellWorldLocation(AnswerPath->Last()) + LineOffset,
		4.0f, 12, FColor::Cyan, false, 0.0f, 0, 1.5f);
#if WITH_EDITOR
	//테스트에서는 정답 경로를 얇은 청록색으로 그려 실제 이동 경로와 구분 (테스트)
	if (bShowDebugAnswerPath && GetWorld()->WorldType == EWorldType::PIE)
	{
		for (int32 Step = 1; Step < AnswerPath->Num(); ++Step)
		{
			DrawDebugLine(
				GetWorld(),
				GetCellWorldLocation((*AnswerPath)[Step - 1]) + LineOffset,
				GetCellWorldLocation((*AnswerPath)[Step]) + LineOffset,
				FColor::Cyan,
				false,
				0.0f,
				0,
				1.0f
			);
		}
	}
#endif

	for (int32 Step = 1; Step < Trail.Num(); ++Step)
	{
		DrawDebugLine(
			GetWorld(),
			GetCellWorldLocation(Trail[Step - 1]) + LineOffset,
			GetCellWorldLocation(Trail[Step]) + LineOffset,
			FColor(255, 195, 70),
			false,
			0.0f,
			0,
			3.0f
		);
	}
}

FVector AConstellationChessBoard::GetCellWorldLocation(const FIntPoint& Cell) const
{
	const FIntPoint DisplayCell = GetBoardWorld() == EPlayerWorld::Mirror
		? FIntPoint(7 - Cell.X, 7 - Cell.Y)
		: Cell;
	const int32 TileIndex = DisplayCell.X * 8 + DisplayCell.Y;
	const UStaticMeshComponent* Tile = Tiles[TileIndex];

	//타일의 실제 위치 위에 고양이를 올리기
	return Tile->GetComponentLocation() + GetActorUpVector() * PieceHeightOffset;
}

void AConstellationChessBoard::RefreshPieceVisual()
{
	const AConstellationChessBoard* StateBoard = GetStateBoard();
	const TArray<FIntPoint>* AnswerPath = StateBoard
		? FindAnswerPath(StateBoard->PuzzleState.PatternId)
		: nullptr;
	const bool bReady = Tiles.Num() == 64 && AnswerPath &&
		!StateBoard->PuzzleState.WalkedCells.IsEmpty();

	PieceMesh->SetVisibility(bReady);
	if (!bReady)
	{
		ResultText->SetText(NSLOCTEXT("ChessBoard", "Waiting", "Solve the constellation first"));
		ResultText->SetTextRenderColor(FColor::White);
		return;
	}

	const FIntPoint CurrentCell = GetCurrentCell();
	PieceMesh->SetWorldLocation(GetCellWorldLocation(CurrentCell));
	if (CurrentCell != AnswerPath->Last())
	{
		ResultText->SetText(FText::GetEmpty());
		return;
	}

	const bool bSolved = IsSolved();
	ResultText->SetText(bSolved
		? NSLOCTEXT("ChessBoard", "Solved", "Puzzle solved!")
		: NSLOCTEXT("ChessBoard", "WrongPath", "Wrong path"));
	ResultText->SetTextRenderColor(bSolved ? FColor::Green : FColor::Red);
}

void AConstellationChessBoard::AlignMirrorCameraWithHintShelf()
{
	if (GetBoardWorld() != EPlayerWorld::Mirror)
	{
		return;
	}

	for (TActorIterator<AMSAHintBookshelf> It(GetWorld()); It; ++It)
	{
		if (It->bMirrorWorld && It->bShowHalfBookAnswer && It->LinkedBoard == this)
		{
			// Screen-up points toward the shelf while the camera keeps a true top-down view.
			const FVector TowardShelf = -It->GetActorRightVector();
			TopViewCamera->SetWorldRotation(FRotator(-90.f, TowardShelf.Rotation().Yaw, 0.f));
			return;
		}
	}
}

bool AConstellationChessBoard::CacheTiles()
{
	Tiles.Reset();

	//체스판에 포함된 스태틱 메시 컴포넌트를 가져오기
	TArray<UStaticMeshComponent*> MeshComponents;
	GetComponents<UStaticMeshComponent>(MeshComponents);

	for (int32 Row = 0; Row < 8; ++Row)
	{
		for (int32 Column = 0; Column < 8; ++Column)
		{
			//에디터에서 지정한 이름을 그대로 사용
			const FName TileName(*FString::Printf(TEXT("Tile%d-%d"), Row, Column));
			UStaticMeshComponent* const* Found = MeshComponents.FindByPredicate(
				[TileName](const UStaticMeshComponent* Mesh)
				{
					return Mesh->GetFName() == TileName;
				});

			if (!Found)
			{
				Tiles.Reset();
				return false;
			}

			Tiles.Add(*Found);
		}
	}

	//에디터의 타일 번호가 어느 방향으로 매겨져 있어도 화면 기준으로 재정렬
	const FVector Origin = Tiles[0]->GetComponentLocation();
	const FVector NamedRow = (Tiles[56]->GetComponentLocation() - Origin).GetSafeNormal();
	const FVector NamedColumn = (Tiles[7]->GetComponentLocation() - Origin).GetSafeNormal();
	const FVector ScreenDown = -TopViewCamera->GetUpVector();
	const FVector ScreenRight = TopViewCamera->GetRightVector();

	const bool bSwapAxes = FMath::Abs(FVector::DotProduct(NamedColumn, ScreenDown)) >
		FMath::Abs(FVector::DotProduct(NamedRow, ScreenDown));
	const FVector RowDirection = bSwapAxes ? NamedColumn : NamedRow;
	const FVector ColumnDirection = bSwapAxes ? NamedRow : NamedColumn;
	const bool bReverseRows = FVector::DotProduct(RowDirection, ScreenDown) < 0.0;
	const bool bReverseColumns = FVector::DotProduct(ColumnDirection, ScreenRight) < 0.0;

	const TArray<TObjectPtr<UStaticMeshComponent>> NamedTiles = Tiles;
	for (int32 Row = 0; Row < 8; ++Row)
	{
		for (int32 Column = 0; Column < 8; ++Column)
		{
			const int32 ScreenRow = bReverseRows ? 7 - Row : Row;
			const int32 ScreenColumn = bReverseColumns ? 7 - Column : Column;
			const int32 NamedRowIndex = bSwapAxes ? ScreenColumn : ScreenRow;
			const int32 NamedColumnIndex = bSwapAxes ? ScreenRow : ScreenColumn;
			Tiles[Row * 8 + Column] = NamedTiles[NamedRowIndex * 8 + NamedColumnIndex];
		}
	}

	return true;
}

void AConstellationChessBoard::MulticastPieceMoved_Implementation(
	bool bReachedGoal, bool bSuccess)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	AConstellationChessBoard* ViewedBoard = nullptr;

	if (PC->GetViewTarget() == this)
	{
		ViewedBoard = this;
	}
	else if (AConstellationChessBoard* Board = OtherBoard.Get())
	{
		if (PC->GetViewTarget() == Board)
		{
			ViewedBoard = Board;
		}
	}

	if (!ViewedBoard)
	{
		return;
	}

	if (bReachedGoal)
	{
		ViewedBoard->OnChessResult(bSuccess);
	}
	else
	{
		ViewedBoard->OnPieceMoved();
	}
}