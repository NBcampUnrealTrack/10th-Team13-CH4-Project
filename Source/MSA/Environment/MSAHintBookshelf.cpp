#include "MSAHintBookshelf.h"

#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "../Puzzle/ConstellationChessBoard.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

AMSAHintBookshelf::AMSAHintBookshelf()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetCollisionProfileName(TEXT("InvisibleWall"));

	PawnCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("PawnCollision"));
	PawnCollision->SetupAttachment(Body);
	PawnCollision->SetCollisionObjectType(ECC_WorldStatic);
	PawnCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PawnCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	PawnCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	PawnCollision->SetGenerateOverlapEvents(false);

	Interior = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Interior"));
	Interior->SetupAttachment(Body);
	Interior->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HintConnections = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("HintConnections"));
	HintConnections->SetupAttachment(Body);
	HintConnections->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HintConnections->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	HintConnections->SetStaticMesh(Cube.Object);

	Books.SetNum(NumBooks);
	for (int32 i = 0; i < NumBooks; ++i)
	{
		UStaticMeshComponent* B = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Book_%02d"), i));
		B->SetupAttachment(Body);
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Books[i] = B;
	}
}

void AMSAHintBookshelf::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMSAHintBookshelf, HighlightedBooks);
}

void AMSAHintBookshelf::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyAll();
}

void AMSAHintBookshelf::PostLoad()
{
	Super::PostLoad();
	ApplyAll();
}

#if WITH_EDITOR
void AMSAHintBookshelf::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	ApplyAll();
}
#endif

void AMSAHintBookshelf::RefreshBooks()
{
	ApplyAll();
}

void AMSAHintBookshelf::BeginPlay()
{
	Super::BeginPlay();
	ApplyAll();
}

FName AMSAHintBookshelf::ResolvePattern() const
{
	const FName Active = LinkedBoard ? LinkedBoard->GetActivePatternId() : NAME_None;
	return !Active.IsNone() || (GetWorld() && GetWorld()->IsGameWorld()) ? Active : PreviewPatternId;
}

void AMSAHintBookshelf::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bShowHalfBookAnswer && ResolvePattern() != LastPatternId)
	{
		ApplyAnswer();
	}
}

void AMSAHintBookshelf::SetHighlightedBooks(const TArray<int32>& BookIndices)
{
	HighlightedBooks = BookIndices;
	ApplyAll(); // 서버(리슨 서버 화면)에도 바로 반영
}

void AMSAHintBookshelf::ClearHighlights()
{
	SetHighlightedBooks({});
}

void AMSAHintBookshelf::OnRep_HighlightedBooks()
{
	ApplyAll();
}

void AMSAHintBookshelf::ApplyAll()
{
	FLightingChannels Ch;
	Ch.bChannel0 = !bMirrorWorld;
	Ch.bChannel1 = bMirrorWorld;

	Body->SetStaticMesh(BodyMesh);
	if (BodyMesh && PawnCollision)
	{
		const FBox Bounds = BodyMesh->GetBoundingBox();
		PawnCollision->SetRelativeLocation(Bounds.GetCenter());
		PawnCollision->SetBoxExtent(Bounds.GetExtent());
		PawnCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	else if (PawnCollision)
	{
		PawnCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Body->SetLightingChannels(Ch.bChannel0, Ch.bChannel1, Ch.bChannel2);
	Interior->SetStaticMesh(InteriorMesh);
	Interior->SetLightingChannels(Ch.bChannel0, Ch.bChannel1, Ch.bChannel2);
	for (int32 i = 0; i < NumBooks; ++i)
	{
		UStaticMeshComponent* B = Books[i];
		if (!B)
		{
			continue;
		}
		B->SetStaticMesh(BookMeshes.IsValidIndex(i) ? BookMeshes[i] : nullptr);
		B->SetRelativeLocation(BookOffsets.IsValidIndex(i) ? BookOffsets[i] : FVector::ZeroVector);
		UMaterialInterface* M = HighlightedBooks.Contains(i) ? HighlightMaterial : BookMaterial;
		if (M)
		{
			B->SetMaterial(0, M);
		}
		B->SetLightingChannels(Ch.bChannel0, Ch.bChannel1, Ch.bChannel2);
	}
	HintConnections->SetLightingChannels(Ch.bChannel0, Ch.bChannel1, Ch.bChannel2);
	ApplyAnswer();
}

void AMSAHintBookshelf::ApplyAnswer()
{
	LastPatternId = ResolvePattern();
	HintConnections->ClearInstances();
	if (!bShowHalfBookAnswer || !HalfBookMaterial)
	{
		return;
	}
	TArray<FIntPoint> Path = AConstellationChessBoard::GetAnswerCells(LastPatternId);
	// Only the reality shelf needs the shelf-to-screen row reversal.
	if (!bMirrorWorld)
	{
		for (FIntPoint& Cell : Path)
		{
			Cell.X = 7 - Cell.X;
		}
	}
	HalfBookInstances.SetNum(NumBooks);
	const FLinearColor Route(0.95f, 0.48f, 0.06f);
	const FLinearColor Start(0.08f, 0.95f, 0.42f);
	const FLinearColor Goal(0.65f, 0.18f, 1.0f);
	for (int32 Index = 0; Index < NumBooks; ++Index)
	{
		UStaticMeshComponent* Book = Books[Index];
		if (!Book || !Book->GetStaticMesh()) continue;
		UMaterialInstanceDynamic* MID = HalfBookInstances[Index];
		if (!MID || MID->Parent != HalfBookMaterial)
		{
			MID = UMaterialInstanceDynamic::Create(HalfBookMaterial, this);
			HalfBookInstances[Index] = MID;
		}
		const FIntPoint Top(7 - (Index / 8) * 2, Index % 8);
		const FIntPoint Bottom(Top.X - 1, Top.Y);
		auto Tint = [&](const FIntPoint& Cell)
		{
			return !Path.IsEmpty() && Cell == Path[0] ? Start
				: !Path.IsEmpty() && Cell == Path.Last() ? Goal : Route;
		};
		MID->SetScalarParameterValue(TEXT("TopActive"), Path.Contains(Top) ? 1.0f : 0.0f);
		MID->SetScalarParameterValue(TEXT("BottomActive"), Path.Contains(Bottom) ? 1.0f : 0.0f);
		MID->SetScalarParameterValue(TEXT("SplitWorldZ"), Book->CalcBounds(Book->GetComponentTransform()).Origin.Z);
		MID->SetVectorParameterValue(TEXT("TopTint"), Tint(Top));
		MID->SetVectorParameterValue(TEXT("BottomTint"), Tint(Bottom));
		Book->SetMaterial(0, MID);
	}
	if (HighlightMaterial) HintConnections->SetMaterial(0, HighlightMaterial);
	auto CellLocation = [&](const FIntPoint& Cell)
	{
		const int32 Index = ((7 - Cell.X) / 2) * 8 + Cell.Y;
		const UStaticMeshComponent* Book = Books[Index];
		const FBox Bounds = Book->GetStaticMesh()->GetBoundingBox();
		FVector Point = Book->GetRelativeLocation();
		Point.Z += Bounds.Min.Z + Bounds.GetSize().Z * (Cell.X % 2 ? 0.75f : 0.25f);
		Point.Y = 17.0f;
		return Point;
	};
	for (int32 Step = 1; Step < Path.Num(); ++Step)
	{
		const FVector From = CellLocation(Path[Step - 1]);
		const FVector To = CellLocation(Path[Step]);
		const FVector Direction = To - From;
		HintConnections->AddInstance(FTransform(FRotationMatrix::MakeFromX(Direction).ToQuat(),
			(From + To) * 0.5f, FVector(Direction.Size() / 100.0f, 0.012f, 0.012f)));
	}
}
