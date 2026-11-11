#include "ConstellationChessBoard.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"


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
	DOREPLIFETIME(AConstellationChessBoard, WalkedCells);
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

bool AConstellationChessBoard::IsSolved() const
{
	const AConstellationChessBoard* StateBoard = GetStateBoard();
	return StateBoard && StateBoard->WalkedCells == StateBoard->PathCells;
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

	if (WalkedCells.IsEmpty() || IsSolved())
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

	if (NextCell == PathCells.Last())
	{
		UE_LOG(LogTemp, Log, TEXT("[Chess] %s"),
			IsSolved() ? TEXT("Puzzle solved!") : TEXT("Goal reached, but the path is different"));
	}

	//서버 화면도 클라이언트의 복제 알림과 같은 표시 갱신을 사용
	OnRep_WalkedCells();
	ForceNetUpdate();
	return true;
}

FIntPoint AConstellationChessBoard::GetCurrentCell() const
{
	const AConstellationChessBoard* StateBoard = GetStateBoard();
	return StateBoard && !StateBoard->WalkedCells.IsEmpty()
		? StateBoard->WalkedCells.Last()
		: PathCells[0];
}

void AConstellationChessBoard::BeginPlay()
{
	Super::BeginPlay();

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

	if (HasAuthority() && BoardWorld != EPlayerWorld::Mirror)
	{
		WalkedCells.Add(PathCells[0]);
		OnRep_WalkedCells();
	}

	RefreshPieceVisual();

	if (bPreviewFirstTwoMoves && GetNetMode() == NM_Standalone && BoardWorld != EPlayerWorld::Mirror)
	{
		TryMove(EPlayerWorld::Mirror, FIntPoint(0, -1));
		TryMove(EPlayerWorld::Reality, FIntPoint(-1, 0));
	}
}

void AConstellationChessBoard::OnRep_WalkedCells()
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

	const TArray<FIntPoint>& Trail = StateBoard->WalkedCells;
	const FVector LineOffset = GetActorUpVector() * 2.0f;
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
	//거울 판에 그릴 때만 같은 경로의 상하와 좌우를 반전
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
	if (Tiles.Num() == 64)
	{
		PieceMesh->SetWorldLocation(GetCellWorldLocation(GetCurrentCell()));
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
				//이름이 빠졌으면 어느 타일인지 로그에 남기기
				UE_LOG(LogTemp, Warning, TEXT("%s: Missing tile %s"),
					*GetName(), *TileName.ToString());
				Tiles.Reset();
				return false;
			}

			Tiles.Add(*Found);
		}
	}

	return true;
}

