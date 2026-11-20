#include "MSAPlayerController.h"

#include "MSAGameMode.h"
#include "MSAPlayerState.h"
#include "Cinematics/IntroSequenceDirector.h"
#include "Engine/World.h"
#include "Puzzle/FinalPuzzleInteractionComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/CapsuleComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "UI/ItemNotificationWidgetBase.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "EngineUtils.h"
#include "Player/ArukielCharacter.h"


void AMSAPlayerController::RequestSwapRoles()
{
    // 이 PC의 플레이어만 요청을 보냄
    if (!IsLocalController())
    {
        return;
    }

    ServerRequestSwapRoles();
}

void AMSAPlayerController::ServerRequestSwapRoles_Implementation()
{
    UWorld* World = GetWorld();

    if (!World)
    {
        return;
    }

    AMSAGameMode* GameMode =
        World->GetAuthGameMode<AMSAGameMode>();

    if (!GameMode)
    {
        return;
    }

    GameMode->TrySwapRoles(this);
}

void AMSAPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();

    if (!InputComponent)
    {
        return;
    }

    InputComponent->BindKey(
        EKeys::One, IE_Pressed, this,
        &AMSAPlayerController::ConfirmRealityForTest
    );

    InputComponent->BindKey(
        EKeys::Two, IE_Pressed, this,
        &AMSAPlayerController::ConfirmMirrorForTest
    );
}

void AMSAPlayerController::UpdateCameraManager(float DeltaSeconds)
{
    Super::UpdateCameraManager(DeltaSeconds);
    const AArukielCharacter* Viewer = Cast<AArukielCharacter>(GetPawn());
    if (!IsLocalController() || !Viewer || !PlayerCameraManager)
    {
        return;
    }

    const bool bEnteringInteraction = Viewer->IsUsingInteractionCamera() &&
        PlayerCameraManager->ViewTarget.Target == Viewer && PlayerCameraManager->PendingViewTarget.Target;
    if (GetViewTarget() == Viewer || bEnteringInteraction)
    {
        // Use the blended POV consumed by the local viewport.
        FMinimalViewInfo View = PlayerCameraManager->GetCameraCacheView();
        if (Viewer->ConstrainFirstPersonView(View))
        {
            PlayerCameraManager->SetCameraCachePOV(View);
        }
    }
}

void AMSAPlayerController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
    Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);
    const AArukielCharacter* Viewer = Cast<AArukielCharacter>(GetPawn());
    if (!Viewer || !IsLocalController() || !PlayerCameraManager)
    {
        return;
    }

    const bool bInteraction = Viewer->IsUsingInteractionCamera();
    const bool bFirstPerson = GetViewTarget() == Viewer;
    if (!bInteraction && !bFirstPerson)
    {
        return;
    }

    const FVector ViewRay = PlayerCameraManager->GetCameraRotation().Vector() * 300.0;
    const bool bHideOwnBody = bInteraction ||
        (bFirstPerson && Viewer->IsFirstPersonEquipmentObstructed(ViewLocation));
    for (TActorIterator<AArukielCharacter> It(GetWorld()); It; ++It)
    {
        const AArukielCharacter* VisibleCharacter = *It;
        const FBox BodyBounds = VisibleCharacter->GetCapsuleComponent()->Bounds.GetBox();
        const bool bInTheWay = bInteraction && FMath::LineBoxIntersection(BodyBounds.ExpandBy(24.0),
            ViewLocation, ViewLocation + ViewRay, ViewRay);
        const bool bHide = VisibleCharacter == Viewer ? bHideOwnBody
            : BodyBounds.ExpandBy(14.0).IsInsideOrOn(ViewLocation) || bInTheWay;
        if (bHide)
        {
            for (const UPrimitiveComponent* Primitive : TInlineComponentArray<UPrimitiveComponent*>(VisibleCharacter))
            {
                if (Primitive->IsRegistered())
                {
                    HiddenComponents.Add(Primitive->GetPrimitiveSceneId());
                }
            }
        }
    }
}

void AMSAPlayerController::ClientShowDrawerNotification_Implementation(const FText& Message, EPlayerWorld DrawerWorld)
{
    const AMSAPlayerState* State = GetPlayerState<AMSAPlayerState>();
    if (DrawerWorld == EPlayerWorld::Unassigned || (State && State->GetPlayerWorld() == DrawerWorld))
    {
        UItemNotificationWidgetBase::NotifyPlayer(this, Message);
    }
}

void AMSAPlayerController::ShowClearNotification(TSubclassOf<UUserWidget> WidgetClass)
{
    if (!IsLocalController() || ClearNotification.IsValid())
    {
        return;
    }

    UUserWidget* Widget = CreateWidget<UUserWidget>(this, WidgetClass);
    if (!Widget || !Widget->AddToPlayerScreen(100))
    {
        return;
    }

    ClearNotification = Widget;
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Widget, [Widget](float)
    {
        Widget->RemoveFromParent();
        return false;
    }), 10.f);
}

void AMSAPlayerController::HideClearNotification()
{
    if (UUserWidget* Widget = ClearNotification.Get())
    {
        Widget->RemoveFromParent();
    }
    ClearNotification.Reset();
}

void AMSAPlayerController::ConfirmWorldRole(EPlayerWorld DesiredWorld)
{
    if (IsLocalController())
    {
        ServerConfirmWorldRole(DesiredWorld);
    }
}

void AMSAPlayerController::RequestIntroSkip()
{
    if (IsLocalController())
    {
        ServerRequestIntroSkip();
    }
}

void AMSAPlayerController::ServerRequestIntroSkip_Implementation()
{
    AIntroSequenceDirector::RequestMainIntroSkip(*this);
}

void AMSAPlayerController::ServerConfirmWorldRole_Implementation(
    EPlayerWorld DesiredWorld
)
{
    if (UWorld* World = GetWorld())
    {
        if (AMSAGameMode* GameMode =
            World->GetAuthGameMode<AMSAGameMode>())
        {
            GameMode->TryConfirmWorldRole(this, DesiredWorld);
        }
    }
}

void AMSAPlayerController::ConfirmRealityForTest()
{
    ConfirmWorldRole(EPlayerWorld::Reality);
}

void AMSAPlayerController::ConfirmMirrorForTest()
{
    ConfirmWorldRole(EPlayerWorld::Mirror);
}

void AMSAPlayerController::PreClientTravel(
    const FString& PendingURL,
    ETravelType TravelType,
    bool bIsSeamlessTravel
)
{
    if (IsLocalController())
    {
        OnBeforeMapTravel();
    }

    Super::PreClientTravel(
        PendingURL,
        TravelType,
        bIsSeamlessTravel
    );
}

// 테스트용 아이템 지급
void AMSAPlayerController::GiveTestLenses()
{
#if WITH_EDITOR
    if (IsLocalController() && GetWorld() && GetWorld()->WorldType == EWorldType::PIE)
    {
        ServerGiveTestLenses();
    }
#endif
}

// 테스트용 아이템 지급
void AMSAPlayerController::ServerGiveTestLenses_Implementation()
{
#if WITH_EDITOR
    if (!GetWorld() || GetWorld()->WorldType != EWorldType::PIE)
    {
        return;
    }

    APawn* PlayerPawn = GetPawn();
    UFinalPuzzleInteractionComponent* Interaction = PlayerPawn
        ? PlayerPawn->FindComponentByClass<UFinalPuzzleInteractionComponent>() : nullptr;
    if (Interaction)
    {
        Interaction->TryGiveTestLenses();
    }
#endif
}
