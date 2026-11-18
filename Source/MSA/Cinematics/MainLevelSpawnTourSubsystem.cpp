#include "MainLevelSpawnTourSubsystem.h"
#include "IntroSequenceDirector.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Engine/LevelStreaming.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "MSA/MSAPlayerState.h"
#include "MSA/Player/ArukielCharacter.h"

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
constexpr float TourFrames = LandingFrame + 6.0f;
constexpr float LensBlendStartFrame = 40.0f;
constexpr float OverviewFOVIncrease = 18.0f;
constexpr float MaxOverviewFOV = 170.0f;
constexpr double ArcRadius = 150.0;
constexpr double ArcStartHeight = 48.0;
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
            ActiveTours.RemoveAtSwap(Index);
            continue;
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
        if (Name.StartsWith(TEXT("WBP_Loading")) || Name.StartsWith(TEXT("WBP_CharacterSelect")) || Name.StartsWith(TEXT("WBP_MainMenu")))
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
        return;
    }

    FTour& Tour = ActiveTours.AddDefaulted_GetRef();
    Tour.Controller = &Controller;
    Tour.Character = &Character;
    Tour.Camera = Camera;
    Tour.bMirror = bMirror;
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

    UE_LOG(LogMainLevelSpawnTour, Log, TEXT("Spawn tour started: %s"), bMirror ? TEXT("Mirror") : TEXT("Reality"));
}

void UMainLevelSpawnTourSubsystem::UpdateCamera(const FTour& Tour, float DeltaTime) const
{
    APlayerController& Controller = *Tour.Controller.Get();
    ACameraActor& Camera = *Tour.Camera.Get();
    FMinimalViewInfo GameplayView;
    Tour.Character->CalcCamera(DeltaTime, GameplayView);

    const float Frame = Tour.Elapsed * FramesPerSecond;
    FVector Position = GameplayView.Location;
    FQuat Rotation = GameplayView.Rotation.Quaternion();
    if (Frame < LandingFrame)
    {
        const FVector Forward = FRotator(0.0, GameplayView.Rotation.Yaw, 0.0).Vector();
        const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
        const FVector Outward = Right * (Tour.bMirror ? 1.0 : -1.0);
        const FVector Up = FVector::UpVector;
        double LookDistance = 600.0;
        double LookHeight = 0.0;
        float Handoff = 0.0f;

        if (Frame < JoinFrame)
        {
            const float ApproachFrames = JoinFrame - FadeStartFrame;
            const float Alpha = FMath::Clamp((Frame - FadeStartFrame) / ApproachFrames, 0.0f, 1.0f);
            const FVector Overview = Outward * 570.0 + Forward * 185.0 + Up * 335.0;
            const FVector Midpoint = Outward * ArcRadius - Forward * ArcRadius + Up * (ArcStartHeight * 0.5);
            // Match the position derivative of the existing arc at its midpoint.
            const FVector MidpointTangent = (-Outward * (ArcRadius * UE_DOUBLE_PI) - Up * ArcStartHeight)
                * (1.5 * ApproachFrames / ArcTravelFrames);
            Position += FMath::CubicInterp(Overview, FVector::ZeroVector, Midpoint, MidpointTangent, Alpha);
            const float AimBlend = FMath::SmoothStep(0.0f, 1.0f, Alpha);
            LookDistance = FMath::Lerp(1400.0, LookDistance, AimBlend);
            LookHeight = FMath::Lerp(70.0, LookHeight, AimBlend);
        }
        else
        {
            const float Progress = FMath::SmoothStep(ArcStartFrame, LandingFrame, Frame);
            const double Angle = UE_DOUBLE_PI * Progress;
            Position += Outward * (ArcRadius * (1.0 + FMath::Cos(Angle)))
                - Forward * (ArcRadius * FMath::Sin(Angle))
                + Up * (ArcStartHeight * (1.0 - Progress));
            Handoff = FMath::SmoothStep(0.65f, 1.0f, Progress);
        }

        const FVector LookAt = GameplayView.Location + Forward * LookDistance + Up * LookHeight;
        const FQuat ArcRotation = (LookAt - Position).Rotation().Quaternion();
        Rotation = FQuat::Slerp(ArcRotation, Rotation, Handoff);
    }
    Camera.SetActorLocationAndRotation(Position, Rotation);

    UCameraComponent* Lens = Camera.GetCameraComponent();
    const float WideFOV = FMath::Max(GameplayView.FOV, FMath::Min(GameplayView.FOV + OverviewFOVIncrease, MaxOverviewFOV));
    const float LensBlend = FMath::SmoothStep(LensBlendStartFrame, LandingFrame, Frame);
    Lens->SetFieldOfView(FMath::Lerp(WideFOV, GameplayView.FOV, LensBlend));
    Lens->SetAspectRatio(GameplayView.AspectRatio);
    Lens->SetConstraintAspectRatio(GameplayView.bConstrainAspectRatio);
    Lens->SetPostProcessBlendWeight(GameplayView.PostProcessBlendWeight);
    if (GameplayView.PostProcessBlendWeight > 0.0f)
    {
        Lens->PostProcessSettings = GameplayView.PostProcessSettings;
    }
    Controller.PlayerCameraManager->SetManualCameraFade(
        1.0f - FMath::SmoothStep(FadeStartFrame, FadeEndFrame, Frame), FLinearColor::Black, false);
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
    UE_LOG(LogMainLevelSpawnTour, Log, TEXT("Spawn tour %s: %s"),
        bCompleted ? TEXT("finished") : TEXT("interrupted"), Tour.bMirror ? TEXT("Mirror") : TEXT("Reality"));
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
