#include "FinalPortalView.h"

#include "FinalPortalLayout.h"
#include "../MSAPlayerState.h"
#include "../Puzzle/FinalPuzzleController.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ConvexVolume.h"
#include "CoreGlobals.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "RHI.h"
#include "SceneView.h"

DEFINE_LOG_CATEGORY_STATIC(LogFinalPortalView, Log, All);
CSV_DEFINE_CATEGORY(FinalPortal, true);

namespace
{
	const FName PortalTextureParameter(TEXT("PortalView"));
	const FName PortalLiveParameter(TEXT("PortalLive"));
	const FName HiddenEndingKielTag(TEXT("Arukiel.BadEnding.Kiel"));
	constexpr double ActivationDistance = 750.0;
	constexpr double CaptureInterval = 1.0 / 30.0;
	constexpr double PrimitivesRefreshInterval = 1.0;
	constexpr float PlayerDistanceFromExit = 1750.0f;
	constexpr float PlayerBoundsMargin = 150.0f;
	constexpr float FillIntensity = 6.0f;
	constexpr double FillDistance = 115.0;
	TAutoConsoleVariable<int32> CVarFinalPortalCapture(TEXT("arukiel.FinalPortal.Capture"), 1,
		TEXT("Set to 0 to show the open portal without rendering its second view."));

	// PIE can submit both worlds' captures from successive world ticks in one engine frame.
	// Preserve deferred views' order so a second view also gets updates at low frame rates.
	struct FCaptureRequest
	{
		TWeakObjectPtr<UFinalPortalView> View;
		uint64 LastRequestedFrame = 0;
	};
	TArray<FCaptureRequest, TInlineAllocator<2>> DeferredCaptures;
	uint64 LastPortalCaptureFrame = MAX_uint64;

	bool TryAcquirePortalCaptureFrame(UFinalPortalView& View)
	{
		const uint64 Frame = GFrameCounter;
		DeferredCaptures.RemoveAll([Frame](const FCaptureRequest& Request)
		{
			return !Request.View.IsValid() || Frame - Request.LastRequestedFrame > 1;
		});
		FCaptureRequest* Request = DeferredCaptures.FindByPredicate([&View](const FCaptureRequest& Pending)
		{
			return Pending.View.Get() == &View;
		});
		if (Request)
		{
			Request->LastRequestedFrame = Frame;
		}
		else
		{
			DeferredCaptures.Add({&View, Frame});
		}
		if (LastPortalCaptureFrame == Frame || DeferredCaptures[0].View.Get() != &View)
		{
			return false;
		}
		DeferredCaptures.RemoveAt(0, 1, EAllowShrinking::No);
		LastPortalCaptureFrame = Frame;
		return true;
	}

	void CancelDeferredPortalCapture(UFinalPortalView& View)
	{
		DeferredCaptures.RemoveAll([&View](const FCaptureRequest& Request)
		{
			return Request.View.Get() == &View;
		});
	}

	bool IsPlayerAtExit(const APawn& Pawn, const FTransform& Exit)
	{
		return !Pawn.IsHidden() &&
			Exit.InverseTransformPositionNoScale(Pawn.GetActorLocation()).X >= 0.0 &&
			FVector::DistSquared(Pawn.GetActorLocation(), Exit.GetLocation()) < FMath::Square(PlayerDistanceFromExit);
	}

	ACharacter* FindPlayerAtExit(const APawn& Viewer, const FTransform& Exit, EPlayerWorld ExitRole)
	{
		const AGameStateBase* GameState = Viewer.GetWorld()->GetGameState();
		if (!GameState)
		{
			return nullptr;
		}
		for (const APlayerState* Player : GameState->PlayerArray)
		{
			const AMSAPlayerState* State = Cast<AMSAPlayerState>(Player);
			if (!State || State->GetPlayerWorld() != ExitRole)
			{
				continue;
			}
			ACharacter* Character = State->GetPawn<ACharacter>();
			if (!IsValid(Character) || Character == &Viewer || !IsPlayerAtExit(*Character, Exit))
			{
				continue;
			}
			const USkeletalMeshComponent* Body = Character->GetMesh();
			if (Body && Body->IsRegistered() && Body->IsVisible() && !Body->bHiddenInSceneCapture && !Body->bOnlyOwnerSee)
			{
				return Character;
			}
		}
		return nullptr;
	}

	double ProjectedCoverage(const FTransform& Transform, double HalfWidth, double HalfHeight,
		const FIntRect& Rect, const FMatrix& ViewProjection)
	{
		FBox2D ScreenBounds(ForceInit);
		for (double Right : {-HalfWidth, HalfWidth})
		{
			for (double Up : {-HalfHeight, HalfHeight})
			{
				FVector2D Screen;
				if (!FSceneView::ProjectWorldToScreen(Transform.TransformPositionNoScale(FVector(0, Right, Up)),
					Rect, ViewProjection, Screen))
				{
					return 1.0;
				}
				ScreenBounds += Screen;
			}
		}
		const FBox2D ViewBounds(FVector2D(Rect.Min), FVector2D(Rect.Max));
		const FVector2D Span = ScreenBounds.Overlap(ViewBounds).GetSize();
		return FMath::Clamp(FMath::Max(Span.X / Rect.Width(), Span.Y / Rect.Height()), 0.0, 1.0);
	}
}

void UFinalPortalView::OpenForPuzzle(AFinalPuzzleController& Puzzle)
{
	if (Puzzle.IsPuzzleSolved())
	{
		StartView(Puzzle, false);
	}
}

void UFinalPortalView::ShowHiddenEndingGlass(AFinalPuzzleController& Puzzle)
{
	StartView(Puzzle, true);
}

void UFinalPortalView::RestoreHiddenEndingGlass()
{
	if (bClosedGlass)
	{
		Close();
	}
}

void UFinalPortalView::StartView(AFinalPuzzleController& Puzzle, bool bShowClosedGlass)
{
	UWorld* World = GetWorld();
	if (WorldTickHandle.IsValid() || !World || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer ||
		GUsingNullRHI || Puzzle.GetWorld() != World)
	{
		return;
	}
	FFinalPortalLayout Layout;
	if (!FFinalPortalLayout::Resolve(Puzzle, Layout))
	{
		return;
	}
	UMaterialInterface* PortalMaterial = LoadObject<UMaterialInterface>(nullptr,
		bShowClosedGlass ? TEXT("/Game/Materials/Cinematics/Outro/M_ClosedEndingGlass.M_ClosedEndingGlass")
			: TEXT("/Game/Materials/Cinematics/Outro/M_FinalPortal_View.M_FinalPortal_View"));
	if (!PortalMaterial)
	{
		return;
	}

	HalfWidth = Layout.HalfWidth;
	HalfHeight = Layout.HalfHeight;
	Surfaces[0].Transform = Layout.Reality;
	Surfaces[0].Mesh = Layout.RealityMesh;
	Surfaces[0].Slot = Layout.RealitySlot;
	Surfaces[1].Transform = Layout.Mirror;
	Surfaces[1].Mesh = Layout.MirrorMesh;
	Surfaces[1].Slot = Layout.MirrorSlot;

	bClosedGlass = bShowClosedGlass;
	const int32 SurfaceCount = bClosedGlass ? 1 : UE_ARRAY_COUNT(Surfaces);
	for (int32 Index = 0; Index < SurfaceCount; ++Index)
	{
		FSurface& Surface = Surfaces[Index];
		UStaticMeshComponent* Mesh = Surface.Mesh.Get();
		if (!Mesh || !Mesh->GetMaterial(Surface.Slot))
		{
			Close();
			return;
		}
		OriginalMaterials.Add(Mesh->GetMaterial(Surface.Slot));
		Surface.Material = Mesh->CreateDynamicMaterialInstance(Surface.Slot, PortalMaterial);
		if (!Surface.Material.IsValid())
		{
			Close();
			return;
		}
		Surface.Material->SetScalarParameterValue(PortalLiveParameter, 0.0f);
	}
	CaptureCount = 0;
	WorldTickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UFinalPortalView::UpdateView);
	if (bClosedGlass)
	{
		UE_LOG(LogFinalPortalView, Display, TEXT("HIDDEN_ENDING_GLASS opened world=%s"), *World->GetName());
	}
	else
	{
		UE_LOG(LogFinalPortalView, Display, TEXT("FINAL_PORTAL_VIEW opened world=%s fog=0 shadows=0"), *World->GetName());
	}
}

bool UFinalPortalView::EnsureCapture()
{
	if (Capture)
	{
		return true;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	AActor* Owner = GetWorld()->SpawnActor<AActor>(Params);
	if (!Owner)
	{
		return false;
	}
	Capture = NewObject<USceneCaptureComponent2D>(Owner, TEXT("FinalPortalCapture"), RF_Transient);
	Owner->SetRootComponent(Capture);
	Owner->AddInstanceComponent(Capture);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = false;
	Capture->bExcludeFromSceneTextureExtents = true;
	Capture->bUseCustomProjectionMatrix = true;
	Capture->bEnableClipPlane = true;
	Capture->bUseRayTracingIfEnabled = false;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
	// The linked camera sits behind the exit. Its clip range includes that offset and the player's bounds.
	Capture->MaxViewDistanceOverride = PlayerDistanceFromExit + ActivationDistance + PlayerBoundsMargin;
	Capture->LODDistanceFactor = 1.5f;
	Capture->ShowFlags.SetDynamicShadows(false);
	Capture->ShowFlags.SetContactShadows(false);
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetVolumetricFog(false);
	Capture->ShowFlags.SetLumenGlobalIllumination(false);
	Capture->ShowFlags.SetLumenReflections(false);
	Capture->ShowFlags.SetScreenSpaceReflections(false);
	Capture->ShowFlags.SetEyeAdaptation(false);
	Capture->ShowFlags.SetMotionBlur(false);
	// The extra view channel admits the fill only in the portal. Regular views use channel 0.
	Capture->ViewLightingChannels.bViewChannel1 = true;
	Capture->RegisterComponent();

	PortalFill = NewObject<USpotLightComponent>(Owner, TEXT("FinalPortalFill"), RF_Transient);
	Owner->AddInstanceComponent(PortalFill);
	PortalFill->SetupAttachment(Capture);
	PortalFill->SetAbsolute(true, true, true);
	PortalFill->SetMobility(EComponentMobility::Movable);
	PortalFill->ViewLightingChannels.bViewChannel0 = false;
	PortalFill->ViewLightingChannels.bViewChannel1 = true;
	PortalFill->SetCastShadows(false);
	PortalFill->SetAffectReflection(false);
	PortalFill->SetAffectGlobalIllumination(false);
	PortalFill->SetAffectTranslucentLighting(false);
	PortalFill->SetIndirectLightingIntensity(0.0f);
	PortalFill->SetVolumetricScatteringIntensity(0.0f);
	PortalFill->SetSpecularScale(0.0f);
	PortalFill->SetIntensityUnits(ELightUnits::Candelas);
	PortalFill->SetIntensity(FillIntensity);
	PortalFill->SetInnerConeAngle(23.0f);
	PortalFill->SetOuterConeAngle(32.0f);
	PortalFill->SetAttenuationRadius(155.0f);
	PortalFill->SetVisibility(false);
	PortalFill->RegisterComponent();
	return Capture->IsRegistered();
}

bool UFinalPortalView::EnsureTarget(FIntPoint ViewportSize, double Coverage)
{
	const bool bCloseView = Coverage > 0.55;
	const double Scale = bCloseView ? 1.0 : (Coverage > 0.25 ? 0.5 : 0.375);
	const int32 LongEdge = FMath::Max(ViewportSize.X, ViewportSize.Y);
	const int32 MaxLongEdge = bClosedGlass ? 768 : (bCloseView ? 1920 : 1280);
	const int32 TargetLongEdge = FMath::Clamp(FMath::RoundToInt(LongEdge * Scale), 160, MaxLongEdge);
	const double TargetScale = static_cast<double>(TargetLongEdge) / LongEdge;
	const FIntPoint Want(FMath::Max(64, FMath::RoundToInt(ViewportSize.X * TargetScale)),
		FMath::Max(64, FMath::RoundToInt(ViewportSize.Y * TargetScale)));
	if (!RenderTarget)
	{
		RenderTarget = UKismetRenderingLibrary::CreateRenderTarget2D(this, Want.X, Want.Y, RTF_RGBA16f,
			FLinearColor::Black);
		if (!RenderTarget)
		{
			return false;
		}
		for (const FSurface& Surface : Surfaces)
		{
			if (UMaterialInstanceDynamic* Material = Surface.Material.Get())
			{
				Material->SetTextureParameterValue(PortalTextureParameter, RenderTarget);
			}
		}
		Capture->TextureTarget = RenderTarget;
		TargetSize = Want;
	}
	else if (Want.X > TargetSize.X || Want.Y > TargetSize.Y)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(FinalPortalTargetResize);
		CSV_SCOPED_TIMING_STAT(FinalPortal, TargetResize);
		// Grow as the player approaches. Hold the allocation when the aperture briefly shrinks or leaves view.
		RenderTarget->ResizeTarget(Want.X, Want.Y);
		TargetSize = Want;
	}
	return true;
}

void UFinalPortalView::UpdateCapturePrimitives(const FSurface& Destination, const APawn& Viewer)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(FinalPortalRebuildShowOnly);
	CSV_SCOPED_TIMING_STAT(FinalPortal, RebuildShowOnly);
	Capture->ClearShowOnlyComponents();
	const FTransform& Exit = Destination.Transform;
	const FBox CaptureBox = FBox(FVector(0.0, -640.0, -310.0), FVector(1060.0, 640.0, 390.0)).TransformBy(Exit);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const AActor* Actor = *It;
		if (Actor == &Viewer || Actor->IsHidden() || Actor->ActorHasTag(TEXT("ArukielSharedSkybox")))
		{
			continue;
		}
		const APawn* Pawn = Cast<APawn>(Actor);
		if (Pawn && Pawn->GetPlayerState())
		{
			continue;
		}
		const TInlineComponentArray<UPrimitiveComponent*> Primitives(Actor);
		for (UPrimitiveComponent* Primitive : Primitives)
		{
			if (Primitive->IsRegistered() && Primitive->IsVisible() && !Primitive->bHiddenInSceneCapture &&
				Primitive != Surfaces[0].Mesh.Get() && Primitive != Surfaces[1].Mesh.Get() &&
				CaptureBox.Intersect(Primitive->Bounds.GetBox()))
			{
				Capture->ShowOnlyComponent(Primitive);
			}
		}
	}
}

void UFinalPortalView::UpdateCapturePlayer(int32 ExitIndex, const APawn& Viewer)
{
	const EPlayerWorld ExitRole = ExitIndex == 0 ? EPlayerWorld::Reality : EPlayerWorld::Mirror;
	if (bClosedGlass && !HiddenEndingSubject.IsValid())
	{
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(HiddenEndingKielTag))
			{
				HiddenEndingSubject = *It;
				break;
			}
		}
	}
	AActor* Subject = bClosedGlass ? HiddenEndingSubject.Get() : FindPlayerAtExit(Viewer, Surfaces[ExitIndex].Transform, ExitRole);
	// Track the live pawn at capture cadence, separately from the slower scenery update.
	Capture->ShowOnlyActors.Reset(1);
	if (!Subject)
	{
		PortalFill->SetVisibility(false);
		return;
	}
	Capture->ShowOnlyActors.Add(Subject);

	// An almost horizontal cone reaches the face and clothes while staying above the floor.
	const FVector Aim = Subject->GetActorLocation() + (bClosedGlass ? FVector(0.0, 0.0, 63.0) : FVector::ZeroVector);
	const FVector ToCapture = (Capture->GetComponentLocation() - Aim).GetSafeNormal2D();
	PortalFill->SetWorldLocationAndRotation(Aim + ToCapture * FillDistance, (-ToCapture).Rotation());
	PortalFill->SetVisibility(true);
}

void UFinalPortalView::UpdateView(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (World != GetWorld() || World->bIsTearingDown)
	{
		return;
	}
	const UGameInstance* Instance = World->GetGameInstance();
	APlayerController* Controller = Instance ? Instance->GetFirstLocalPlayerController(World) : nullptr;
	const ULocalPlayer* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
	const UGameViewportClient* Viewport = LocalPlayer ? LocalPlayer->ViewportClient.Get() : nullptr;
	const APawn* Viewer = Controller ? Controller->GetPawn() : nullptr;
	const APlayerCameraManager* Camera = Controller ? Controller->PlayerCameraManager : nullptr;
	FSceneViewProjectionData Projection;
	if (CVarFinalPortalCapture.GetValueOnGameThread() == 0 || !Viewer || !Camera || !Viewport || !Viewport->Viewport ||
		!LocalPlayer->GetProjectionData(Viewport->Viewport, Projection))
	{
		SetActiveSurface(INDEX_NONE);
		return;
	}

	const FVector ViewLocation = Projection.ViewOrigin;
	const int32 EntryIndex = FVector::DistSquared(ViewLocation, Surfaces[0].Transform.GetLocation()) <
		FVector::DistSquared(ViewLocation, Surfaces[1].Transform.GetLocation()) ? 0 : 1;
	const FSurface& Entry = Surfaces[EntryIndex];
	const FVector Offset = ViewLocation - Entry.Transform.GetLocation();
	if (!Entry.Material.IsValid() || Offset.SizeSquared() > FMath::Square(ActivationDistance) ||
		FVector::DotProduct(Offset, Entry.Transform.GetUnitAxis(EAxis::X)) <= 1.0)
	{
		SetActiveSurface(INDEX_NONE);
		return;
	}

	const FMatrix ViewProjection = Projection.ComputeViewProjectionMatrix();
	FConvexVolume Frustum;
	GetViewFrustumBounds(Frustum, ViewProjection, true);
	const FBox WorldAperture = FBox(FVector(-3.0, -HalfWidth, -HalfHeight),
		FVector(3.0, HalfWidth, HalfHeight)).TransformBy(Entry.Transform);
	const FIntRect Rect = Projection.GetConstrainedViewRect();
	if (Rect.Width() <= 0 || Rect.Height() <= 0 ||
		!Frustum.IntersectBox(WorldAperture.GetCenter(), WorldAperture.GetExtent()))
	{
		SetActiveSurface(INDEX_NONE);
		return;
	}

	const double Now = World->GetRealTimeSeconds();
	if (ActiveSurface == EntryIndex && Now < NextCaptureTime)
	{
		return;
	}
	const FCollisionQueryParams OcclusionQuery(SCENE_QUERY_STAT(FinalPortalOcclusion), true, Viewer);
	const AActor* EntryOwner = Entry.Mesh.IsValid() ? Entry.Mesh->GetOwner() : nullptr;
	bool bUnoccluded = false;
	for (double Right : {0.0, -HalfWidth * 0.72, HalfWidth * 0.72})
	{
		FHitResult Hit;
		const FVector Point = Entry.Transform.TransformPositionNoScale(FVector(0, Right, 0));
		if (!World->LineTraceSingleByChannel(Hit, ViewLocation, Point, ECC_Visibility, OcclusionQuery) ||
			Hit.GetActor() == EntryOwner)
		{
			bUnoccluded = true;
			break;
		}
	}
	if (!bUnoccluded)
	{
		SetActiveSurface(INDEX_NONE);
		return;
	}
	if (!TryAcquirePortalCaptureFrame(*this))
	{
		CSV_CUSTOM_STAT(FinalPortal, DeferredViews, 1, ECsvCustomStatOp::Accumulate);
		return;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(FinalPortalPrepareAndSubmitCapture);
	CSV_SCOPED_TIMING_STAT(FinalPortal, PrepareAndSubmit);
	const double Coverage = ProjectedCoverage(Entry.Transform, HalfWidth, HalfHeight, Rect, ViewProjection);
	if (!EnsureCapture() || !EnsureTarget(Rect.Size(), Coverage))
	{
		SetActiveSurface(INDEX_NONE);
		return;
	}

	const int32 ExitIndex = 1 - EntryIndex;
	const FSurface& Exit = Surfaces[ExitIndex];
	if (ActiveSurface != EntryIndex || Now >= NextPrimitivesUpdate)
	{
		UpdateCapturePrimitives(Exit, *Viewer);
		NextPrimitivesUpdate = Now + PrimitivesRefreshInterval;
	}
	Capture->SetWorldLocationAndRotation(FFinalPortalLayout::TransformPosition(Entry.Transform, Exit.Transform, ViewLocation),
		FFinalPortalLayout::TransformRotation(Entry.Transform, Exit.Transform, Camera->GetCameraRotation().Quaternion()));
	Capture->FOVAngle = Camera->GetFOVAngle();
	Capture->CustomProjectionMatrix = Projection.ProjectionMatrix;
	Capture->ClipPlaneBase = Exit.Transform.GetLocation();
	Capture->ClipPlaneNormal = Exit.Transform.GetUnitAxis(EAxis::X);
	UpdateCapturePlayer(ExitIndex, *Viewer);
	Capture->CaptureSceneDeferred();
	CSV_CUSTOM_STAT(FinalPortal, SubmittedViews, 1, ECsvCustomStatOp::Accumulate);
	++CaptureCount;
	NextCaptureTime = Now + CaptureInterval;
	SetActiveSurface(EntryIndex);
}

void UFinalPortalView::SetActiveSurface(int32 Index)
{
	if (Index == INDEX_NONE)
	{
		CancelDeferredPortalCapture(*this);
		if (Capture)
		{
			Capture->ShowOnlyActors.Reset();
		}
		if (PortalFill)
		{
			PortalFill->SetVisibility(false);
		}
	}
	if (ActiveSurface == Index)
	{
		return;
	}
	if (ActiveSurface != INDEX_NONE)
	{
		if (UMaterialInstanceDynamic* Material = Surfaces[ActiveSurface].Material.Get())
		{
			Material->SetScalarParameterValue(PortalLiveParameter, 0.0f);
		}
		UE_LOG(LogFinalPortalView, Display, TEXT("FINAL_PORTAL_VIEW capture_stopped world=%s captures=%lld"),
			*GetNameSafe(GetWorld()), CaptureCount);
	}
	ActiveSurface = Index;
	if (Index != INDEX_NONE)
	{
		if (UMaterialInstanceDynamic* Material = Surfaces[Index].Material.Get())
		{
			Material->SetScalarParameterValue(PortalLiveParameter, 1.0f);
		}
		UE_LOG(LogFinalPortalView, Display,
			TEXT("FINAL_PORTAL_VIEW capture_started world=%s side=%s target=%dx%d show_only=%d captures=%lld"),
			*GetNameSafe(GetWorld()), Index == 0 ? TEXT("Reality") : TEXT("Mirror"), TargetSize.X, TargetSize.Y,
			Capture ? Capture->ShowOnlyComponents.Num() : 0, CaptureCount);
	}
}

void UFinalPortalView::Close()
{
	if (WorldTickHandle.IsValid())
	{
		FWorldDelegates::OnWorldPostActorTick.Remove(WorldTickHandle);
		WorldTickHandle.Reset();
	}
	SetActiveSurface(INDEX_NONE);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Surfaces); ++Index)
	{
		FSurface& Surface = Surfaces[Index];
		if (UStaticMeshComponent* Mesh = Surface.Mesh.Get(); Mesh && OriginalMaterials.IsValidIndex(Index) &&
			Mesh->GetMaterial(Surface.Slot) == Surface.Material.Get())
		{
			Mesh->SetMaterial(Surface.Slot, OriginalMaterials[Index]);
		}
		Surface = FSurface{};
	}
	OriginalMaterials.Reset();
	if (Capture)
	{
		Capture->TextureTarget = nullptr;
		if (AActor* Owner = Capture->GetOwner())
		{
			Owner->Destroy();
		}
		Capture = nullptr;
	}
	PortalFill = nullptr;
	RenderTarget = nullptr;
	TargetSize = FIntPoint::ZeroValue;
	HiddenEndingSubject.Reset();
	bClosedGlass = false;
}

void UFinalPortalView::Deinitialize()
{
	Close();
	Super::Deinitialize();
}
