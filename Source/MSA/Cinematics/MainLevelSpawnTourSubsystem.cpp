#include "MainLevelSpawnTourSubsystem.h"
#include "IntroSequenceDirector.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/LevelStreaming.h"
#include "GameFramework/Actor.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "MSA/MSAPlayerState.h"
#include "MSA/Player/ArukielCharacter.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogMainLevelSpawnTour, Log, All);

namespace
{
constexpr float FramesPerSecond = 24.0f;
constexpr float FadeStartFrame = 2.0f;
constexpr float FadeEndFrame = 15.0f;
constexpr float JoinFrame = 58.0f;
constexpr float ArcTravelFrames = 40.0f;
constexpr float ArcStartFrame = JoinFrame - ArcTravelFrames * 0.5f;
constexpr float LandingFrame = JoinFrame + ArcTravelFrames * 0.5f;
constexpr float JoinEaseFrames = 6.0f;
constexpr float LandingGlideStartFrame = JoinFrame - 3.0f;
constexpr float BodyFocusStartFrame = JoinFrame - 18.0f;
constexpr float BodyFocusEndFrame = JoinFrame + 4.0f;
constexpr float BodyAimBrakeStartFrame = JoinFrame - 2.0f;
constexpr float BodyAimBrakeEndFrame = LandingFrame - 8.0f;
constexpr float CeilingTiltStartFrame = JoinFrame - 3.0f;
constexpr float HideBodyFrame = LandingFrame - 3.0f;
constexpr float RiseStartFrame = LandingFrame + 7.0f;
constexpr float RiseEndFrame = RiseStartFrame + 30.0f;
constexpr float TourFrames = RiseEndFrame + 5.0f;
constexpr float LensBlendStartFrame = 40.0f;
constexpr float OverviewFOVIncrease = 18.0f;
constexpr float MaxOverviewFOV = 170.0f;
constexpr double ArcRadius = 150.0;
constexpr double ArcStartHeight = 48.0;
const FName TourCameraTag(TEXT("ArukielSpawnTourCamera"));
const FName TourBodyTag(TEXT("ArukielSpawnTourBody"));
const FName HeadBone(TEXT("Head"));

double EaseCameraMotion(double Start, double End, double Frame)
{
    const double Alpha = FMath::Clamp((Frame - Start) / (End - Start), 0.0, 1.0);
    // Arrive with zero speed and acceleration at both ends of the blend.
    return Alpha * Alpha * Alpha * (Alpha * (Alpha * 6.0 - 15.0) + 10.0);
}

FRotator BlendCameraAim(const FRotator& From, const FRotator& To, double Alpha)
{
    return FRotator(FMath::Lerp(From.Pitch, To.Pitch, Alpha),
        From.Yaw + FMath::FindDeltaAngleDegrees(From.Yaw, To.Yaw) * Alpha,
        FMath::Lerp(From.Roll, To.Roll, Alpha));
}

FVector GetSweepPosition(const FVector& Origin, const FVector& LyingEye, const FVector& Forward,
    const FVector& Outward, double Frame)
{
    const FVector Up = FVector::UpVector;
    FVector Offset;
    if (Frame < JoinFrame)
    {
        const double ApproachFrames = JoinFrame - FadeStartFrame;
        const double Approach = FMath::Max((Frame - FadeStartFrame) / ApproachFrames, 0.0);
        const double MidpointArcRate = 1.5 / ArcTravelFrames;
        const FVector Overview = Outward * 570.0 + Forward * 185.0 + Up * 335.0;
        const FVector Midpoint = Outward * ArcRadius - Forward * ArcRadius + Up * (ArcStartHeight * 0.5);
        const FVector MidpointTangent = (-Outward * (ArcRadius * UE_DOUBLE_PI) - Up * ArcStartHeight)
            * (MidpointArcRate * ApproachFrames);
        Offset = FMath::CubicInterp(Overview, FVector::ZeroVector, Midpoint, MidpointTangent, Approach);

        // Match acceleration at the join while keeping the shared position and tangent.
        const FVector ApproachAcceleration = (6.0 * (Overview - Midpoint) + 4.0 * MidpointTangent)
            / FMath::Square(ApproachFrames);
        const FVector ArcAcceleration = Forward * (ArcRadius * FMath::Square(UE_DOUBLE_PI * MidpointArcRate));
        const double TimeToJoin = JoinFrame - Frame;
        const double Ease = FMath::Max(1.0 - TimeToJoin / JoinEaseFrames, 0.0);
        Offset += (ArcAcceleration - ApproachAcceleration) * (0.5 * FMath::Square(TimeToJoin) * Ease * Ease * Ease);
    }
    else
    {
        const double Tail = (Frame - JoinFrame) / (LandingFrame - JoinFrame);
        const double ArcRemaining = (LandingFrame - Frame) / ArcTravelFrames;
        // Cancel the arc's end acceleration without changing its position or speed at the join.
        const double ArcProgress = FMath::SmoothStep(static_cast<double>(ArcStartFrame), static_cast<double>(LandingFrame), Frame)
            + 3.0 * FMath::Square(ArcRemaining) * FMath::Square(Tail * Tail);
        const double Angle = UE_DOUBLE_PI * ArcProgress;
        Offset = Outward * (ArcRadius * (1.0 + FMath::Cos(Angle)))
            - Forward * (ArcRadius * FMath::Sin(Angle)) + Up * (ArcStartHeight * (1.0 - ArcProgress));
    }

    const FVector EyeOffset = (LyingEye - Origin) * EaseCameraMotion(LandingGlideStartFrame, LandingFrame, Frame);
    return Origin + Offset + EyeOffset;
}

double GetBodyAimFrame(double Frame)
{
    const double Duration = BodyAimBrakeEndFrame - BodyAimBrakeStartFrame;
    const double Alpha = FMath::Clamp((Frame - BodyAimBrakeStartFrame) / Duration, 0.0, 1.0);
    // Integrate a smooth reduction in tracking speed so the aim stops before it gets too close to the mesh.
    return FMath::Min(Frame, static_cast<double>(BodyAimBrakeStartFrame))
        + Duration * (Alpha - Alpha * Alpha * Alpha * (1.0 - 0.5 * Alpha));
}

void AimArmBone(UPoseableMeshComponent& Mesh, FName Bone, FName Child, const FVector& Direction)
{
    if (Mesh.GetBoneIndex(Bone) == INDEX_NONE || Mesh.GetBoneIndex(Child) == INDEX_NONE)
    {
        return;
    }

    FTransform Transform = Mesh.GetBoneTransformByName(Bone, EBoneSpaces::WorldSpace);
    const FVector CurrentDirection = (Mesh.GetBoneLocationByName(Child, EBoneSpaces::WorldSpace)
        - Transform.GetLocation()).GetSafeNormal();
    if (!CurrentDirection.IsNearlyZero())
    {
        Transform.SetRotation(FQuat::FindBetweenNormals(CurrentDirection, Direction.GetSafeNormal())
            * Transform.GetRotation());
        Mesh.SetBoneTransformByName(Bone, Transform, EBoneSpaces::WorldSpace);
        Mesh.RefreshBoneTransforms();
    }
}

AActor* SpawnLyingBody(AArukielCharacter& Character, const FVector& Forward, FVector& Eye, FVector& Focus)
{
    const UCapsuleComponent& Capsule = *Character.GetCapsuleComponent();
    const double FloorZ = Capsule.GetComponentLocation().Z - Capsule.GetScaledCapsuleHalfHeight();
    Eye = Capsule.GetComponentLocation() - Forward * 65.0;
    Eye.Z = FloorZ + 32.0;
    Focus = Capsule.GetComponentLocation();
    Focus.Z = FloorZ + 22.0;

    USkeletalMeshComponent* Source = Character.GetMesh();
    if (!Source || !Source->GetSkinnedAsset())
    {
        return nullptr;
    }

    FActorSpawnParameters Params;
    Params.ObjectFlags = RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* Body = Character.GetWorld()->SpawnActor<AActor>(Params);
    if (!Body)
    {
        return nullptr;
    }

    Body->Tags.Add(TourBodyTag);
    UPoseableMeshComponent* Mesh = NewObject<UPoseableMeshComponent>(Body, TEXT("LyingWizard"), RF_Transient);
    Body->SetRootComponent(Mesh);
    Body->AddInstanceComponent(Mesh);
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetLightingChannels(Source->LightingChannels.bChannel0, Source->LightingChannels.bChannel1,
        Source->LightingChannels.bChannel2);
    Mesh->SetSkinnedAssetAndUpdate(Source->GetSkinnedAsset());
    for (int32 Index = 0; Index < Source->GetNumMaterials(); ++Index)
    {
        Mesh->SetMaterial(Index, Source->GetMaterial(Index));
    }

    const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
    // Keep the body centered on the spawn marker as it rotates onto its back.
    const FQuat Tilt(Right, -UE_DOUBLE_PI * 0.5);
    const FVector Pivot = Capsule.GetComponentLocation();
    FTransform Transform = Source->GetComponentTransform();
    Transform.SetLocation(Pivot + Tilt.RotateVector(Transform.GetLocation() - Pivot));
    Transform.SetRotation(Tilt * Transform.GetRotation());
    Mesh->SetWorldTransform(Transform);
    Mesh->RegisterComponent();
    Mesh->CopyPoseFromSkeletalComponent(Source);
    Mesh->RefreshBoneTransforms();
    AimArmBone(*Mesh, TEXT("LeftArm"), TEXT("LeftForeArm"), Forward - Right * 0.24);
    AimArmBone(*Mesh, TEXT("RightArm"), TEXT("RightForeArm"), Forward + Right * 0.24);
    AimArmBone(*Mesh, TEXT("LeftForeArm"), TEXT("LeftHand"), Forward + Right * 0.12);
    AimArmBone(*Mesh, TEXT("RightForeArm"), TEXT("RightHand"), Forward - Right * 0.12);

    const FBox Bounds = Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
    Body->AddActorWorldOffset(FVector::UpVector * (FloorZ + 2.5 - Bounds.Min.Z));
    Focus = Mesh->CalcBounds(Mesh->GetComponentTransform()).Origin;
    if (Mesh->GetBoneIndex(HeadBone) != INDEX_NONE)
    {
        Eye = Mesh->GetBoneLocationByName(HeadBone, EBoneSpaces::WorldSpace) + FVector::UpVector * 20.0;
    }
    return Body;
}
}

bool UMainLevelSpawnTourSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* World = Cast<UWorld>(Outer);
    return World && Super::ShouldCreateSubsystem(Outer)
        && UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) == TEXT("/Game/MainLevel/Maps/MainLevel");
}

TStatId UMainLevelSpawnTourSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UMainLevelSpawnTourSubsystem, STATGROUP_Tickables);
}

void UMainLevelSpawnTourSubsystem::QueueMainLevelMusic(const UObject* WorldContextObject, USoundBase* Sound)
{
    UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
    UMainLevelSpawnTourSubsystem* Tour = World ? World->GetSubsystem<UMainLevelSpawnTourSubsystem>() : nullptr;
    if (!Tour || !Sound || World->GetNetMode() == NM_DedicatedServer || Tour->bGameplayMusicStarted)
    {
        return;
    }

    Tour->PendingGameplayMusic = Sound;
    if (!World->URL.HasOption(TEXT("PlaySpawnTour")) || Tour->bGameplayViewReady)
    {
        Tour->StartGameplayMusic();
    }
}

void UMainLevelSpawnTourSubsystem::StartGameplayMusic()
{
    if (!PendingGameplayMusic || bGameplayMusicStarted)
    {
        return;
    }

    bGameplayMusicStarted = true;
    UGameplayStatics::PlaySound2D(this, PendingGameplayMusic);
    UE_LOG(LogMainLevelSpawnTour, Log, TEXT("GAMEPLAY_BGM_STARTED world=%s sound=%s"),
        *FPackageName::GetShortName(GetWorldRef().GetOutermost()->GetName()), *PendingGameplayMusic->GetName());
    PendingGameplayMusic = nullptr;
}

void UMainLevelSpawnTourSubsystem::Tick(float DeltaTime)
{
    UWorld& World = GetWorldRef();
    if (!World.HasBegunPlay() || World.GetNetMode() == NM_DedicatedServer || !World.URL.HasOption(TEXT("PlaySpawnTour")))
    {
        return;
    }

    for (int32 Index = ActiveTours.Num() - 1; Index >= 0; --Index)
    {
        FTour& Tour = ActiveTours[Index];
        APlayerController* Controller = Tour.Controller.Get();
        const bool bStillPossessed = Controller && Tour.Character.IsValid() && Tour.Camera.IsValid()
            && Controller->PlayerCameraManager && Controller->GetPawn() == Tour.Character.Get();
        Tour.Elapsed += DeltaTime;
        if (!bStillPossessed || Tour.Elapsed * FramesPerSecond >= TourFrames)
        {
            FinishTour(Tour, bStillPossessed);
            if (bStillPossessed)
            {
                bGameplayViewReady = true;
                StartGameplayMusic();
            }
            ActiveTours.RemoveAtSwap(Index);
            continue;
        }
        const float Frame = Tour.Elapsed * FramesPerSecond;
        if (AActor* Body = Tour.LyingBody.Get(); Body && Frame >= HideBodyFrame && !Body->IsHidden())
        {
            Body->SetActorHiddenInGame(true);
        }
        if (!Tour.bRiseStarted && Frame >= RiseStartFrame)
        {
            Tour.bRiseStarted = true;
            UE_LOG(LogMainLevelSpawnTour, Log, TEXT("SPAWN_TOUR_RISE %s pawn_hidden=%d body_hidden=%d"),
                Tour.bMirror ? TEXT("Mirror") : TEXT("Reality"), Controller->HiddenActors.Contains(Tour.Character.Get()),
                !Tour.LyingBody.IsValid() || Tour.LyingBody->IsHidden());
        }
        UpdateCamera(Tour, DeltaTime);
    }

    for (auto It = World.GetPlayerControllerIterator(); It; ++It)
    {
        APlayerController* Controller = It->Get();
        if (!Controller || !Controller->IsLocalController() || !Controller->PlayerCameraManager
            || StartedControllers.Contains(Controller))
        {
            continue;
        }

        const bool bFromMainIntro = World.URL.HasOption(TEXT("PlayIntro"));
        if (bFromMainIntro)
        {
            HoldIntroInput(*Controller);
            if (AIntroSequenceDirector::IsMainIntroBlocking(&World) ||
                World.GetWorldSettings()->ActorHasTag(TEXT("ArukielIntro.Active")))
            {
                continue;
            }
        }

        AArukielCharacter* Character = Cast<AArukielCharacter>(Controller->GetPawn());
        const AMSAPlayerState* PlayerState = Controller->GetPlayerState<AMSAPlayerState>();
        if (!Character || Character->GetController() != Controller || !PlayerState
            || (World.GetNetMode() == NM_Client && Controller->AcknowledgedPawn != Character))
        {
            continue;
        }
        const EPlayerWorld Role = PlayerState->GetPlayerWorld();
        if (Role == EPlayerWorld::Reality || Role == EPlayerWorld::Mirror)
        {
            if (bFromMainIntro && !IsRoleDecorReady(Role == EPlayerWorld::Mirror))
            {
                continue;
            }
            ReleaseIntroInput(*Controller);
            StartedControllers.Add(Controller);
            BeginTour(*Controller, *Character, Role == EPlayerWorld::Mirror);
        }
    }
}

void UMainLevelSpawnTourSubsystem::HoldIntroInput(APlayerController& Controller)
{
    FIntroInputHold* Hold = IntroInputHolds.FindByPredicate([&Controller](const FIntroInputHold& Item)
    {
        return Item.Controller.Get() == &Controller;
    });
    if (!Hold)
    {
        Hold = &IntroInputHolds.AddDefaulted_GetRef();
        Hold->Controller = &Controller;
        Hold->bControllerInput = Controller.InputEnabled();
        Controller.FlushPressedKeys();
    }
    Controller.DisableInput(&Controller);
    if (APawn* Pawn = Controller.GetPawn())
    {
        if (Hold->Pawn.Get() != Pawn)
        {
            if (APawn* Prior = Hold->Pawn.Get(); Prior && Hold->bPawnInput)
            {
                Prior->EnableInput(&Controller);
            }
            Hold->Pawn = Pawn;
            Hold->bPawnInput = Pawn->InputEnabled();
        }
        Pawn->DisableInput(&Controller);
    }
    TArray<UUserWidget*> Widgets;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&Controller, Widgets, UUserWidget::StaticClass(), true);
    for (UUserWidget* Widget : Widgets)
    {
        if (!Widget || Widget->GetOwningPlayer() != &Controller)
        {
            continue;
        }
        const FString Name = Widget->GetClass()->GetName();
        if (Name == TEXT("IntroSkipPrompt") || Name.StartsWith(TEXT("WBP_Loading"))
            || Name.StartsWith(TEXT("WBP_CharacterSelect")) || Name.StartsWith(TEXT("WBP_MainMenu")))
        {
            continue;
        }
        if (!Hold->HiddenWidgets.Contains(Widget))
        {
            Hold->HiddenWidgets.Add(Widget, Widget->GetVisibility());
        }
        Widget->SetVisibility(ESlateVisibility::Hidden);
    }
}

void UMainLevelSpawnTourSubsystem::ReleaseIntroInput(APlayerController& Controller)
{
    const int32 Index = IntroInputHolds.IndexOfByPredicate([&Controller](const FIntroInputHold& Item)
    {
        return Item.Controller.Get() == &Controller;
    });
    if (Index == INDEX_NONE)
    {
        return;
    }
    FIntroInputHold Hold = MoveTemp(IntroInputHolds[Index]);
    IntroInputHolds.RemoveAtSwap(Index);
    if (Hold.bControllerInput)
    {
        Controller.EnableInput(&Controller);
    }
    if (APawn* Pawn = Hold.Pawn.Get(); Pawn && Hold.bPawnInput && Controller.GetPawn() == Pawn)
    {
        Pawn->EnableInput(&Controller);
    }
    for (const auto& Item : Hold.HiddenWidgets)
    {
        if (UUserWidget* Widget = Item.Key.Get())
        {
            Widget->SetVisibility(Item.Value);
        }
    }
    Controller.FlushPressedKeys();
}

bool UMainLevelSpawnTourSubsystem::IsRoleDecorReady(bool bMirror) const
{
    const TCHAR* Package = bMirror ? TEXT("/Game/MainLevel/Maps/MainLevel_Decor_Mirror")
        : TEXT("/Game/MainLevel/Maps/MainLevel_Decor_Reality");
    for (const ULevelStreaming* Level : GetWorldRef().GetStreamingLevels())
    {
        if (Level && Level->bClientOnlyVisible && Level->IsLevelLoaded() && Level->IsLevelVisible() &&
            Level->PackageNameToLoad.ToString().StartsWith(Package))
        {
            return true;
        }
    }
    return false;
}

void UMainLevelSpawnTourSubsystem::BeginTour(APlayerController& Controller, AArukielCharacter& Character, bool bMirror)
{
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ACameraActor* Camera = GetWorldRef().SpawnActor<ACameraActor>(Params);
    if (!Camera)
    {
        bGameplayViewReady = true;
        StartGameplayMusic();
        return;
    }

    FTour& Tour = ActiveTours.AddDefaulted_GetRef();
    Tour.Controller = &Controller;
    Tour.Character = &Character;
    Tour.Camera = Camera;
    Camera->Tags.Add(TourCameraTag);
    Tour.bMirror = bMirror;
    FMinimalViewInfo GameplayView;
    Character.CalcCamera(0.0f, GameplayView);
    Tour.SweepOrigin = GameplayView.Location;
    Tour.SweepYaw = GameplayView.Rotation.Yaw;
    const FVector Forward = FRotator(0.0, Tour.SweepYaw, 0.0).Vector();
    Tour.LyingBody = SpawnLyingBody(Character, Forward, Tour.LyingEye, Tour.BodyFocus);
    Tour.bHidGameplayPawn = !Controller.HiddenActors.Contains(&Character);
    if (Tour.bHidGameplayPawn)
    {
        Controller.HiddenActors.Add(&Character);
    }
    Tour.bAutoManageCamera = Controller.bAutoManageActiveCameraTarget;
    Tour.bClientSimulatingViewTarget = Controller.PlayerCameraManager->bClientSimulatingViewTarget;
    Tour.bRestoreControllerInput = Controller.InputEnabled();
    Tour.bRestoreCharacterInput = Character.InputEnabled();
    TArray<UUserWidget*> Widgets;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&Controller, Widgets, UUserWidget::StaticClass(), true);
    for (UUserWidget* Widget : Widgets)
    {
        if (!Widget || Widget->GetOwningPlayer() != &Controller)
        {
            continue;
        }
        const FString Name = Widget->GetClass()->GetName();
        if (Name.StartsWith(TEXT("WBP_Loading")) || Name.StartsWith(TEXT("WBP_CharacterSelect")) || Name.StartsWith(TEXT("WBP_MainMenu")))
        {
            Widget->RemoveFromParent();
        }
        else
        {
            Tour.HiddenWidgets.Add(Widget, Widget->GetVisibility());
            Widget->SetVisibility(ESlateVisibility::Hidden);
        }
    }
    if (AHUD* HUD = Controller.GetHUD(); HUD && HUD->bShowHUD)
    {
        Tour.HiddenHUD = HUD;
        HUD->bShowHUD = false;
    }

    Controller.FlushPressedKeys();
    Controller.SetIgnoreMoveInput(true);
    Controller.SetIgnoreLookInput(true);
    Controller.DisableInput(&Controller);
    Character.DisableInput(&Controller);
    Controller.bAutoManageActiveCameraTarget = false;
    Controller.PlayerCameraManager->bClientSimulatingViewTarget = true;
    Controller.SetInputMode(FInputModeGameOnly());
    Controller.SetShowMouseCursor(false);
    UpdateCamera(Tour, 0.0f);
    Controller.SetViewTarget(Camera);
    UE_LOG(LogMainLevelSpawnTour, Log, TEXT("SPAWN_TOUR_STARTED %s body=%d pawn_hidden=%d eye=%s"),
        bMirror ? TEXT("Mirror") : TEXT("Reality"), Tour.LyingBody.IsValid(), Controller.HiddenActors.Contains(&Character),
        *Tour.LyingEye.ToCompactString());
}

void UMainLevelSpawnTourSubsystem::UpdateCamera(const FTour& Tour, float DeltaTime) const
{
    APlayerController& Controller = *Tour.Controller.Get();
    ACameraActor& Camera = *Tour.Camera.Get();
    FMinimalViewInfo GameplayView;
    Tour.Character->CalcCamera(DeltaTime, GameplayView);

    const double Frame = Tour.Elapsed * FramesPerSecond;
    FVector Position = GameplayView.Location;
    FQuat Rotation = GameplayView.Rotation.Quaternion();
    const FVector Forward = FRotator(0.0, Tour.SweepYaw, 0.0).Vector();
    const FRotator Ceiling(82.0, Tour.SweepYaw, Tour.bMirror ? -4.0 : 4.0);
    if (Frame < LandingFrame)
    {
        const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
        const FVector Outward = Right * (Tour.bMirror ? 1.0 : -1.0);
        Position = GetSweepPosition(Tour.SweepOrigin, Tour.LyingEye, Forward, Outward, Frame);
        const double AimFrame = GetBodyAimFrame(Frame);
        const FVector AimOrigin = GetSweepPosition(Tour.SweepOrigin, Tour.LyingEye, Forward, Outward, AimFrame);
        const double OverviewAim = EaseCameraMotion(FadeStartFrame, JoinFrame, AimFrame);
        const FVector OverviewLook = Tour.SweepOrigin + Forward * FMath::Lerp(1400.0, 600.0, OverviewAim)
            + FVector::UpVector * FMath::Lerp(70.0, 0.0, OverviewAim);
        const FRotator RoomAim = (OverviewLook - AimOrigin).Rotation();
        const FRotator BodyAim = (Tour.BodyFocus - AimOrigin).Rotation();
        // Blend the angles so the more distant room target cannot hold the gaze until the end of the handoff.
        const FRotator Aim = BlendCameraAim(RoomAim, BodyAim, EaseCameraMotion(BodyFocusStartFrame, BodyFocusEndFrame, Frame));
        const double Tilt = EaseCameraMotion(CeilingTiltStartFrame, LandingFrame, Frame);
        // Blend yaw and pitch explicitly to avoid introducing extra roll while looking up.
        Rotation = BlendCameraAim(Aim, Ceiling, Tilt).Quaternion();
    }
    else if (Frame < RiseEndFrame)
    {
        const double Rise = EaseCameraMotion(RiseStartFrame, RiseEndFrame, Frame);
        const FVector Lean = FMath::Lerp(Tour.LyingEye, GameplayView.Location, 0.60) + Forward * 30.0;
        Position = FMath::Lerp(FMath::Lerp(Tour.LyingEye, Lean, Rise),
            FMath::Lerp(Lean, GameplayView.Location, Rise), Rise);
        Rotation = FQuat::Slerp(Ceiling.Quaternion(), Rotation, Rise);
    }
    Camera.SetActorLocationAndRotation(Position, Rotation);

    UCameraComponent* Lens = Camera.GetCameraComponent();
    const float WideFOV = FMath::Max(GameplayView.FOV, FMath::Min(GameplayView.FOV + OverviewFOVIncrease, MaxOverviewFOV));
    const double LensBlend = EaseCameraMotion(LensBlendStartFrame, LandingFrame, Frame);
    Lens->SetFieldOfView(FMath::Lerp(WideFOV, GameplayView.FOV, LensBlend));
    Lens->SetAspectRatio(GameplayView.AspectRatio);
    Lens->SetConstraintAspectRatio(GameplayView.bConstrainAspectRatio);
    Lens->SetPostProcessBlendWeight(GameplayView.PostProcessBlendWeight);
    if (GameplayView.PostProcessBlendWeight > 0.0f)
    {
        Lens->PostProcessSettings = GameplayView.PostProcessSettings;
    }
    Controller.PlayerCameraManager->SetManualCameraFade(
        1.0f - FMath::SmoothStep(FadeStartFrame, FadeEndFrame, static_cast<float>(Frame)), FLinearColor::Black, false);
}

void UMainLevelSpawnTourSubsystem::FinishTour(const FTour& Tour, bool bCompleted) const
{
    if (APlayerController* Controller = Tour.Controller.Get())
    {
        Controller->bAutoManageActiveCameraTarget = Tour.bAutoManageCamera;
        if (bCompleted || Controller->GetViewTarget() == Tour.Camera.Get())
        {
            AActor* Target = Controller->GetPawn();
            Controller->SetViewTarget(Target ? Target : Controller);
        }
        if (Tour.bHidGameplayPawn)
        {
            Controller->HiddenActors.Remove(Tour.Character.Get());
        }
        if (Controller->PlayerCameraManager)
        {
            Controller->PlayerCameraManager->bClientSimulatingViewTarget = Tour.bClientSimulatingViewTarget;
            Controller->PlayerCameraManager->StopCameraFade();
        }
        Controller->FlushPressedKeys();
        Controller->SetIgnoreMoveInput(false);
        Controller->SetIgnoreLookInput(false);
        if (Tour.bRestoreControllerInput)
        {
            Controller->EnableInput(Controller);
        }
    }
    if (AArukielCharacter* Character = Tour.Character.Get(); Character && Tour.bRestoreCharacterInput)
    {
        Character->EnableInput(nullptr);
    }
    if (AHUD* HUD = Tour.HiddenHUD.Get())
    {
        HUD->bShowHUD = true;
    }
    for (const auto& Entry : Tour.HiddenWidgets)
    {
        if (UUserWidget* Widget = Entry.Key.Get())
        {
            Widget->SetVisibility(Entry.Value);
        }
    }
    if (ACameraActor* Camera = Tour.Camera.Get())
    {
        Camera->Destroy();
    }
    if (AActor* Body = Tour.LyingBody.Get())
    {
        Body->Destroy();
    }
    const APlayerController* Controller = Tour.Controller.Get();
    UE_LOG(LogMainLevelSpawnTour, Log, TEXT("SPAWN_TOUR_FINISHED %s completed=%d pawn_hidden=%d"),
        Tour.bMirror ? TEXT("Mirror") : TEXT("Reality"), bCompleted,
        Controller && Controller->HiddenActors.Contains(Tour.Character.Get()));
}

void UMainLevelSpawnTourSubsystem::Deinitialize()
{
    for (const FTour& Tour : ActiveTours)
    {
        FinishTour(Tour, false);
    }
    ActiveTours.Reset();
    while (!IntroInputHolds.IsEmpty())
    {
        if (APlayerController* Controller = IntroInputHolds.Last().Controller.Get())
        {
            ReleaseIntroInput(*Controller);
        }
        else
        {
            IntroInputHolds.Pop();
        }
    }
    StartedControllers.Reset();
    Super::Deinitialize();
}
