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
#include "Engine/World.h"

namespace
{
const TArray<FIntPoint>* FindAnswerPath(FName PatternId)
{
	//¹®¾ç 8x8 ÆÇ ±×¸²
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
			// ¿©¿ì ¾ó±¼ ¾Æ·¡ÂÊ¿¡¼­ ½ÃÀÛÇØ ÄÚ³¡¿¡¼­ °æ·Î¸¦ ¸¶Ä¨´Ï´Ù.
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

	//µÎ ¼¼°è°¡ ¶³¾îÁ® ÀÖ¾îµµ ¾çÂÊ ÇÃ·¹ÀÌ¾î¿¡°Ô °°Àº °æ·Î¸¦ Àü´Þ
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

	//Ä«¸Þ¶ó ¾Õ¿¡ ¹èÄ¡ÇØ µÎ ÆÇÀÇ Å¾ºä¿¡¼­ °°Àº À§Ä¡¿¡ º¸ÀÓ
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

	//°Å¿ï º¸µåÀÇ ¿äÃ»µµ ½ÇÁ¦ »óÅÂ¸¦ °¡Áø Çö½Ç º¸µå·Î ³Ñ±è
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

	//ÀÌµ¿ ±â·Ï¿¡ ½ÃÀÛ Ä­¸¸ ³²°Ü °í¾çÀÌ¿Í °æ·Î Ç¥½Ã¸¦ ÃÊ±âÈ­ÇÔ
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

	//°Å¿ïÆÇÀÇ ¿äÃ»µµ Çö½Ç ÆÇÀÇ °ø¿ë °æ·Î¿¡ Àû¿ë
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

		//°Å¿ï È­¸éÀÇ ÁÂ¿ì ÀÔ·ÂÀ» Çö½Ç ÆÇ ±âÁØÀ¸·Î ¹Ù²Ù±â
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

			// StarLens ÀÚµ¿ Áö±Þ Á¦°Å
			// ¾ÆÀÌÅÛÀº EÅ°·Î Á÷Á¢ È¹µæ
		}
	}

	// ¼­¹ö È­¸éµµ Å¬¶óÀÌ¾ðÆ®ÀÇ º¹Á¦ ¾Ë¸²°ú °°Àº Ç¥½Ã °»½ÅÀ» »ç¿ë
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


	const TArray<FIntPoint>* AnswerPath = FindAnswerPath(StateBoard->PuzzleState.PatternId);
	if (!AnswerPath)
	{
		return;
	}

	const TArray<FIntPoint>& Trail = StateBoard->PuzzleState.WalkedCells;
	const FVector LineOffset = GetActorUpVector() * 2.0f;

	//µµÂø Ä­¸¸ Ç¥½ÃÇÏ°í ¹®¾çÀÇ ÀüÃ¼ °æ·Î´Â Á÷Á¢ ±×¸®°Ô Ç¥½Ã
	DrawDebugSphere(GetWorld(), GetCellWorldLocation(AnswerPath->Last()) + LineOffset,
		4.0f, 12, FColor::Cyan, false, 0.0f, 0, 1.5f);
#if WITH_EDITOR
	//Å×½ºÆ®¿¡¼­´Â Á¤´ä °æ·Î¸¦ ¾ãÀº Ã»·Ï»öÀ¸·Î ±×·Á ½ÇÁ¦ ÀÌµ¿ °æ·Î¿Í ±¸ºÐ (Å×½ºÆ®)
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

	//Å¸ÀÏÀÇ ½ÇÁ¦ À§Ä¡ À§¿¡ °í¾çÀÌ¸¦ ¿Ã¸®±â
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
	if (bReady)
	{
		PieceMesh->SetWorldLocation(GetCellWorldLocation(GetCurrentCell()));
	}
}

FText AConstellationChessBoard::GetStatusPrompt() const
{
	const AConstellationChessBoard* StateBoard = GetStateBoard();
	const TArray<FIntPoint>* AnswerPath = StateBoard
		? FindAnswerPath(StateBoard->PuzzleState.PatternId)
		: nullptr;
	if (!AnswerPath)
	{
		return FText::GetEmpty();
	}
	const TArray<FIntPoint>& WalkedCells = StateBoard->PuzzleState.WalkedCells;
	if (!WalkedCells.IsEmpty() && WalkedCells.Last() == AnswerPath->Last() && WalkedCells != *AnswerPath)
	{
		return NSLOCTEXT("ChessBoard", "WrongPathPrompt", "ê²½ë¡œê°€ í‹€ë ¸ì–´ìš”. Rë¡œ ë‹¤ì‹œ ì‹œìž‘í•˜ì„¸ìš”");
	}
	return FText::GetEmpty();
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

	//Ã¼½ºÆÇ¿¡ Æ÷ÇÔµÈ ½ºÅÂÆ½ ¸Þ½Ã ÄÄÆ÷³ÍÆ®¸¦ °¡Á®¿À±â
	TArray<UStaticMeshComponent*> MeshComponents;
	GetComponents<UStaticMeshComponent>(MeshComponents);

	for (int32 Row = 0; Row < 8; ++Row)
	{
		for (int32 Column = 0; Column < 8; ++Column)
		{
			//¿¡µðÅÍ¿¡¼­ ÁöÁ¤ÇÑ ÀÌ¸§À» ±×´ë·Î »ç¿ë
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

	//¿¡µðÅÍÀÇ Å¸ÀÏ ¹øÈ£°¡ ¾î´À ¹æÇâÀ¸·Î ¸Å°ÜÁ® ÀÖ¾îµµ È­¸é ±âÁØÀ¸·Î ÀçÁ¤·Ä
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