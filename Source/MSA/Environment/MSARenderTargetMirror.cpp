#include "MSARenderTargetMirror.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/Package.h"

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
	const TCHAR* CommandLine = FCommandLine::Get();
	const bool bBenchmarkRenderer = FParse::Param(CommandLine, TEXT("MSARoomBenchMeasure"));
	const FString WorldPackage = GetWorld()->GetPackage()->GetName();
	const FString NormalizedMap = UWorld::RemovePIEPrefix(WorldPackage);
	FString BenchmarkRole;
	FString Variant;
	FParse::Value(CommandLine, TEXT("MSARoomBenchVariant="), Variant);
	const bool bPresentation = !bBenchmarkRenderer
		&& !FParse::Value(CommandLine, TEXT("MSARoomBenchRole="), BenchmarkRole)
		&& Variant != TEXT("baseline")
		&& NormalizedMap == TEXT("/Game/MainLevel/Maps/MainLevel_DecorStream_AB");
	bBenchmarkAdaptiveCapture = bPresentation || (bBenchmarkRenderer && FParse::Param(CommandLine, TEXT("MSARoomBenchAdaptiveMirror")));
	bBenchmarkCaptureDiagnostics = bBenchmarkRenderer && FParse::Param(CommandLine, TEXT("MSARoomBenchFinalMirrorView"));
	if (bBenchmarkAdaptiveCapture)
	{
		FParse::Value(CommandLine, TEXT("MSARoomBenchMirrorHz="), BenchmarkCaptureHz);
		FParse::Value(CommandLine, TEXT("MSARoomBenchMirrorScaleCap="), BenchmarkCaptureScaleCap);
		BenchmarkCaptureHz = FMath::Clamp(BenchmarkCaptureHz, 1.f, 120.f);
		BenchmarkCaptureScaleCap = FMath::Clamp(BenchmarkCaptureScaleCap, 0.25f, 1.f);
	}
	SetupMirror();
	if (bBenchmarkCaptureDiagnostics || bPresentation)
	{
		UE_LOG(LogTemp, Display, TEXT("MIRROR_BENCH setup actor=%s adaptive=%d cap_hz=%.3f scale_cap=%.3f authored_scale=%.3f target=%dx%d surface=%s world=%s normalized_map=%s"),
			*GetPathName(), int32(bBenchmarkAdaptiveCapture), bBenchmarkAdaptiveCapture ? BenchmarkCaptureHz : 0.f,
			bBenchmarkAdaptiveCapture ? BenchmarkCaptureScaleCap : ResolutionScale, ResolutionScale,
			RTSize.X, RTSize.Y, *GetNameSafe(SurfaceActor), *WorldPackage, *NormalizedMap);
	}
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
	float Scale = ResolutionScale;
	if (bBenchmarkAdaptiveCapture)
	{
		Scale = FMath::Min(Scale, BenchmarkCaptureScaleCap);
		const int32 ShortEdge = FMath::Min(ViewportSize.X, ViewportSize.Y);
		if (ShortEdge > 0 && ShortEdge * Scale < 64.f)
		{
			// Use the same scaling on both axes when satisfying the legacy 64px floor.
			Scale = FMath::Min(1.f, 64.f / ShortEdge);
		}
	}
	const FIntPoint Want(FMath::Max(64, FMath::RoundToInt(ViewportSize.X * Scale)),
	                     FMath::Max(64, FMath::RoundToInt(ViewportSize.Y * Scale)));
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
	const double Distance = FVector::Dist(ViewLoc, GetActorLocation());
	const bool bInRangeAndVisible = Distance <= MaxCaptureDistance && SurfaceMesh->WasRecentlyRendered(0.2f);
	const bool bInFront = FVector::DotProduct(ViewLoc - GetActorLocation(), GetActorForwardVector()) > 0.0;
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (bBenchmarkCaptureDiagnostics && Now - LastCaptureReportTime >= 5.0)
	{
		UE_LOG(LogTemp, Display, TEXT("MIRROR_BENCH sample actor=%s adaptive=%d captures=%llu interval_captures=%llu seconds=%.3f target=%dx%d distance_cm=%.2f in_range_visible=%d in_front=%d"),
			*GetPathName(), int32(bBenchmarkAdaptiveCapture), CaptureCount, CaptureCount - LastReportedCaptureCount,
			Now - LastCaptureReportTime, RTSize.X, RTSize.Y, Distance, int32(bInRangeAndVisible), int32(bInFront));
		LastCaptureReportTime = Now;
		LastReportedCaptureCount = CaptureCount;
	}
	if (!bInRangeAndVisible || (bBenchmarkAdaptiveCapture && (!bInFront || Now < NextAutomaticCaptureTime)))
	{
		return;
	}
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		FVector2D Size;
		Viewport->GetViewportSize(Size);
		if (Size.X > 0 && Size.Y > 0)
		{
			EnsureRenderTargetSize(FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)));
		}
	}
	CaptureFromView(ViewLoc, Cam->GetCameraRotation(), Cam->GetFOVAngle());
	if (bBenchmarkAdaptiveCapture)
	{
		NextAutomaticCaptureTime = Now + 1.0 / BenchmarkCaptureHz;
	}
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
	if (bBenchmarkCaptureDiagnostics)
	{
		++CaptureCount;
	}
}
