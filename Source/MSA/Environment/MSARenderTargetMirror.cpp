#include "MSARenderTargetMirror.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"

AMSARenderTargetMirror::AMSARenderTargetMirror()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // 카메라 갱신 뒤에 촬영
	bReplicates = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
	Capture->SetupAttachment(Root);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = true;
	Capture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR; // 톤매핑 1회만
	Capture->bEnableClipPlane = true; // 거울 뒤 제외
}

void AMSARenderTargetMirror::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickEnabled(false);
		return;
	}
	SetupMirror();
}

void AMSARenderTargetMirror::SetupMirror()
{
	if (!SurfaceActor || !MirrorMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: SurfaceActor or MirrorMaterial is not set"), *GetName());
		return;
	}
	SurfaceMesh = SurfaceActor->FindComponentByClass<UStaticMeshComponent>();
	if (!SurfaceMesh)
	{
		return;
	}
	int32 Slot = INDEX_NONE;
	for (int32 i = 0; i < SurfaceMesh->GetNumMaterials(); ++i)
	{
		const UMaterialInterface* M = SurfaceMesh->GetMaterial(i);
		if (M && M->GetName().Contains(SurfaceMaterialMatch))
		{
			Slot = i;
			break;
		}
	}
	if (Slot == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: material slot matching '%s' not found"), *GetName(), *SurfaceMaterialMatch);
		return;
	}
	if (!RenderTarget)
	{
		EnsureRenderTargetSize(FIntPoint(1280, 720));
	}
	MirrorMID = UMaterialInstanceDynamic::Create(MirrorMaterial, this);
	MirrorMID->SetTextureParameterValue(TEXT("MirrorRT"), RenderTarget);
	SurfaceMesh->SetMaterial(Slot, MirrorMID);
	Capture->HideActorComponents(SurfaceActor);
	for (AActor* A : CaptureHiddenActors)
	{
		if (A)
		{
			Capture->HideActorComponents(A);
		}
	}
}

void AMSARenderTargetMirror::SetViewportSize(int32 Width, int32 Height)
{
	EnsureRenderTargetSize(FIntPoint(Width, Height));
}

void AMSARenderTargetMirror::EnsureRenderTargetSize(const FIntPoint& ViewportSize)
{
	const FIntPoint Want(FMath::Max(64, FMath::RoundToInt(ViewportSize.X * ResolutionScale)),
	                     FMath::Max(64, FMath::RoundToInt(ViewportSize.Y * ResolutionScale)));
	if (RenderTarget && Want == RTSize)
	{
		return;
	}
	RTSize = Want;
	if (!RenderTarget)
	{
		RenderTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, Want.X, Want.Y, RTF_RGBA16f);
	}
	else
	{
		RenderTarget->ResizeTarget(Want.X, Want.Y);
	}
	Capture->TextureTarget = RenderTarget;
}

void AMSARenderTargetMirror::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!MirrorMID || !SurfaceMesh)
	{
		return;
	}
	APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Cam)
	{
		return;
	}
	const FVector ViewLoc = Cam->GetCameraLocation();
	// 안 보이거나 멀면 건너뜀
	if (!SurfaceMesh->WasRecentlyRendered(0.2f) || FVector::Dist(ViewLoc, GetActorLocation()) > MaxCaptureDistance)
	{
		return;
	}
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 0 && Size.Y > 0)
		{
			EnsureRenderTargetSize(FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)));
		}
	}
	CaptureFromView(ViewLoc, Cam->GetCameraRotation(), Cam->GetFOVAngle());
}

void AMSARenderTargetMirror::CaptureFromView(FVector ViewLocation, FRotator ViewRotation, float FOVDegrees)
{
	if (!Capture->TextureTarget)
	{
		return;
	}
	const FVector P = GetActorLocation();
	const FVector N = GetActorForwardVector();
	if (FVector::DotProduct(ViewLocation - P, N) <= 0.f)
	{
		return; // 거울 뒤
	}
	const FVector Loc = ViewLocation - 2.f * FVector::DotProduct(ViewLocation - P, N) * N;
	const FRotationMatrix R(ViewRotation);
	const FVector Fwd = R.GetUnitAxis(EAxis::X).MirrorByVector(N);
	const FVector Up = R.GetUnitAxis(EAxis::Z).MirrorByVector(N);
	Capture->SetWorldLocationAndRotation(Loc, FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator());
	Capture->FOVAngle = FOVDegrees;
	Capture->ClipPlaneBase = P;
	Capture->ClipPlaneNormal = N;
	Capture->CaptureScene();
}
