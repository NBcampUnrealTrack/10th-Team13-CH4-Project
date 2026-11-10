#include "ConstellationChessBoard.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "DrawDebugHelpers.h"


AConstellationChessBoard::AConstellationChessBoard()
{
 	PrimaryActorTick.bCanEverTick = true;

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

bool AConstellationChessBoard::TryMove(EPlayerWorld PlayerWorld, const FIntPoint& ViewDelta)
{
	//마지막칸에 도착한뒤에는 이동 못함
	if (Tiles.Num() != 64 || !PathCells.IsValidIndex(PathStep + 1))
	{
		return false;
	}

	FIntPoint BoardDelta = ViewDelta;

	if (PlayerWorld == EPlayerWorld::Reality)
	{
		//현실플레이어는 위 또는 아래로 이동가능 (1칸)
		if (ViewDelta.Y != 0 || (ViewDelta.X != -1 && ViewDelta.X != 1))
		{
			//방향이 경로와 다르면 말과 불빛을 그대로
			UE_LOG(LogTemp, Log, TEXT("[Chess] Wrong direction"));
			return false;
		}

	}

	else if (PlayerWorld == EPlayerWorld::Mirror)
	{
		//거울 플레이어는 왼쪽 또는 오른쪽만 이동가능 (1칸)
		if (ViewDelta.X != 0 || (ViewDelta.Y != -1 && ViewDelta.Y != 1))
		{
			return false;
		}

		//거울 화면의 왼쪽이동은 현실 판에서 오른쪽 이동
		BoardDelta.Y = -ViewDelta.Y;
	}

	else
	{
		return false;
	}

	//다음 경로가 일치할때만 말이 움직임
	if (GetCurrentCell() + BoardDelta != PathCells[PathStep + 1])
	{
		return false;
	}

	++PathStep;
	RefreshPieceVisual();

	//맞는 칸에 갈 때마다 알려주기 (테스트용)
	UE_LOG(LogTemp, Log, TEXT("[Chess] Correct step: %d / %d"),
		PathStep, PathCells.Num() - 1);

	//마지막 칸에 도착했을 때 한 번만 성공을 기록
	if (PathStep == PathCells.Num() - 1)
	{
		UE_LOG(LogTemp, Log, TEXT("[Chess] Puzzle solved!"));
	}

	return true;
}

FIntPoint AConstellationChessBoard::GetCurrentCell() const
{
	return PathCells[PathStep];
}

void AConstellationChessBoard::BeginPlay()
{
	Super::BeginPlay();
	
	//타일을 모두 찾은 뒤에 말 배치
	if (!CacheTiles())
	{
		return;
	}

	//시작하자마자 말을 경로의 첫 칸에 배치
	RefreshPieceVisual();

	if (bPreviewFirstTwoMoves)
	{
		//거울 A: 현실 판에서 오른쪽으로 한 칸 이동합니다.
		TryMove(EPlayerWorld::Mirror, FIntPoint(0, -1));

		//현실 W: 현실 판에서 위로 한 칸 이동합니다.
		TryMove(EPlayerWorld::Reality, FIntPoint(-1, 0));
	}
}

void AConstellationChessBoard::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const FVector LineOffset = GetActorUpVector() * 2.0f;

	//PathStep이 2라면 처음 두 구간만 금빛으로 그리기
	for (int32 Step = 0; Step < PathStep; ++Step)
	{
		DrawDebugLine(
			GetWorld(),
			GetCellWorldLocation(PathCells[Step]) + LineOffset,
			GetCellWorldLocation(PathCells[Step + 1]) + LineOffset,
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
	//X는 행, Y는 열
	const int32 TileIndex = Cell.X * 8 + Cell.Y;
	const UStaticMeshComponent* Tile = Tiles[TileIndex];

	//타일의 실제 위치 위에 고양이를 올리기
	return Tile->GetComponentLocation() + GetActorUpVector() * PieceHeightOffset;
}

void AConstellationChessBoard::RefreshPieceVisual()
{
	PieceMesh->SetWorldLocation(GetCellWorldLocation(GetCurrentCell()));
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

