#include "FinalCrystalBoard.h"

#include "Camera/CameraComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

AFinalCrystalBoard::AFinalCrystalBoard()
{
	bAlwaysRelevant = true;

	BoardMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BoardMesh"));
	BoardMesh->SetupAttachment(SceneRoot);

	CrystalPivot = CreateDefaultSubobject<USceneComponent>(TEXT("CrystalPivot"));
	CrystalPivot->SetupAttachment(SceneRoot);
	CrystalPivot->SetMobility(EComponentMobility::Movable);

	CrystalStandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrystalStandMesh"));
	CrystalStandMesh->SetupAttachment(CrystalPivot);
	CrystalStandMesh->SetMobility(EComponentMobility::Movable);
	CrystalStandMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ReceiverMesh->SetupAttachment(CrystalPivot);
	ReceiverMesh->SetMobility(EComponentMobility::Movable);
	ReceiverMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 100.0f));
	ReceiverMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 수정구슬의 빛 도달 확인
	CrystalHitVolume = CreateDefaultSubobject<USphereComponent>(TEXT("CrystalHitVolume"));
	CrystalHitVolume->SetupAttachment(ReceiverMesh);
	CrystalHitVolume->InitSphereRadius(50.0f);
	CrystalHitVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CrystalHitVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	CrystalHitVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	CrystalHitVolume->SetGenerateOverlapEvents(false);

	TopViewCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("TopViewCamera"));
	TopViewCamera->SetupAttachment(SceneRoot);
	TopViewCamera->SetFieldOfView(60.0f);
	TopViewCamera->bUsePawnControlRotation = false;
}

void AFinalCrystalBoard::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyCellTransform();
	UpdateTopViewCamera();
}

void AFinalCrystalBoard::BeginPlay()
{
	Super::BeginPlay();
	ApplyCellTransform();
	UpdateTopViewCamera();

	for (int32 Slot = 0; Slot < ReceiverMesh->GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* Original = ReceiverMesh->GetMaterial(Slot);
		OriginalMaterials.Add(Original);
		UMaterialInterface* Parent = RevealMaterial ? RevealMaterial.Get() : Original;
		ColorMaterials.Add(Parent ? UMaterialInstanceDynamic::Create(Parent, this) : nullptr);
	}

	bMaterialsReady = true;
	ApplyColorState();
}

FIntPoint AFinalCrystalBoard::GetCurrentCoordinates() const
{
	return IsValidCell(CurrentCell)
		? FIntPoint(CurrentCell % GridSide, CurrentCell / GridSide)
		: FIntPoint(INDEX_NONE, INDEX_NONE);
}

bool AFinalCrystalBoard::IsGridLayoutValid() const
{
	return !GridOrigin.ContainsNaN() &&
		FMath::IsFinite(CellSpacing.X) && FMath::IsFinite(CellSpacing.Y) &&
		CellSpacing.X > KINDA_SMALL_NUMBER && CellSpacing.Y > KINDA_SMALL_NUMBER;
}

bool AFinalCrystalBoard::CanMoveCrystal(FIntPoint CellDelta) const
{
	// 한 번에 상하좌우 한 칸
	const bool bCardinal = ((CellDelta.X == -1 || CellDelta.X == 1) && CellDelta.Y == 0) ||
		((CellDelta.Y == -1 || CellDelta.Y == 1) && CellDelta.X == 0);
	if (!bCardinal || !IsValidCell(CurrentCell) || !IsGridLayoutValid())
	{
		return false;
	}

	const FIntPoint Target = GetCurrentCoordinates() + CellDelta;
	return Target.X >= 0 && Target.X < GridSide && Target.Y >= 0 && Target.Y < GridSide;
}

bool AFinalCrystalBoard::TryMoveCrystal(FIntPoint CellDelta)
{
	if (!HasAuthority() || !CanMoveCrystal(CellDelta))
	{
		return false;
	}
	const FIntPoint Target = GetCurrentCoordinates() + CellDelta;
	return SetCurrentCell(Target.Y * GridSide + Target.X);
}

bool AFinalCrystalBoard::SetCurrentCell(int32 NewCell)
{
	if (!HasAuthority() || !IsValidCell(NewCell) || !IsGridLayoutValid())
	{
		return false;
	}
	if (CurrentCell == NewCell)
	{
		return true;
	}

	CurrentCell = NewCell;
	LastCellChangeFrame = GFrameCounter;
	OnRep_CurrentCell();
	ForceNetUpdate();
	return true;
}

bool AFinalCrystalBoard::HasUpdatedLightSample() const
{
	// 이동 전 빛 판정 제외
	return GFrameCounter > LastCellChangeFrame;
}

void AFinalCrystalBoard::OnRep_CurrentCell()
{
	ApplyCellTransform();
	OnCellChanged.Broadcast(CurrentCell);
}

void AFinalCrystalBoard::ApplyCellTransform()
{
	if (!IsValidCell(CurrentCell) || !IsGridLayoutValid())
	{
		return;
	}
	const FIntPoint Cell = GetCurrentCoordinates();
	CrystalPivot->SetRelativeLocation(GridOrigin +
		FVector(Cell.X * CellSpacing.X, Cell.Y * CellSpacing.Y, 0.0f));
}

void AFinalCrystalBoard::UpdateTopViewCamera()
{
	if (!TopViewCamera || !IsGridLayoutValid())
	{
		return;
	}
	// 4×4 격자 중앙을 위에서 내려다봄
	const float Half = (GridSide - 1) * 0.5f;
	TopViewCamera->SetRelativeLocation(GridOrigin +
		FVector(Half * CellSpacing.X, Half * CellSpacing.Y, TopViewHeight));
	TopViewCamera->SetRelativeRotation(FRotator(-90.0f, TopViewYaw, 0.0f));
}

bool AFinalCrystalBoard::IsReceivingFrom(const AActor* Source) const
{
	if (!HasAuthority() || !IsValid(Source))
	{
		return false;
	}

	for (const TWeakObjectPtr<AActor>& LightSource : LightSources)
	{
		if (LightSource.Get() == Source)
		{
			return true;
		}
	}
	return false;
}

void AFinalCrystalBoard::SetObservedColor(bool bVisible, const FLinearColor& Color)
{
	if (!HasAuthority() ||
		(ColorState.bVisible == bVisible && ColorState.Color.Equals(Color)))
	{
		return;
	}

	ColorState.bVisible = bVisible;
	ColorState.Color = Color;
	ApplyColorState();
	ForceNetUpdate();
}

void AFinalCrystalBoard::OnRep_ColorState()
{
	ApplyColorState();
}

void AFinalCrystalBoard::ApplyColorState()
{
	if (!bMaterialsReady)
	{
		return;
	}

	// 조건에 맞는 색 적용
	for (int32 Slot = 0; Slot < OriginalMaterials.Num(); ++Slot)
	{
		UMaterialInstanceDynamic* Material = ColorMaterials[Slot];
		if (ColorState.bVisible && Material)
		{
			Material->SetVectorParameterValue(ColorParameter, ColorState.Color);
			Material->SetVectorParameterValue(EmissiveParameter, ColorState.Color * GlowStrength);
			ReceiverMesh->SetMaterial(Slot, Material);
		}
		else
		{
			ReceiverMesh->SetMaterial(Slot, OriginalMaterials[Slot]);
		}
	}
	OnColorRevealChanged(ColorState.bVisible, ColorState.Color);
}

void AFinalCrystalBoard::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AFinalCrystalBoard, CurrentCell);
	DOREPLIFETIME(AFinalCrystalBoard, ColorState);
}
