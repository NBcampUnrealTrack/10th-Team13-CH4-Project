#include "MSAHintBookshelf.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"

AMSAHintBookshelf::AMSAHintBookshelf()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = false;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetCollisionProfileName(TEXT("InvisibleWall"));

	Interior = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Interior"));
	Interior->SetupAttachment(Body);
	Interior->SetCollisionEnabled(ECollisionEnabled::NoCollision);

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
}
