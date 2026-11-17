#include "Containers/UnrealString.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleManager.h"
#include "PlayInEditorDataTypes.h"
#include "Slate/SceneViewport.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPIETravelBench, Log, All);

static void RequestPIE(const TArray<FString>& Args)
{
    if (!GEditor || Args.Num() != 1)
    {
        UE_LOG(LogPIETravelBench, Error, TEXT("Expected a PIE starting map path"));
        return;
    }

    FRequestPlaySessionParams Params;
    Params.GlobalMapOverride = Args[0];
    Params.bAllowOnlineSubsystem = false;
    UE_LOG(LogPIETravelBench, Display, TEXT("Requesting PIE from %s"), *Args[0]);
    GEditor->RequestPlaySession(Params);
}

static void DescribePIEWorlds()
{
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (Context.WorldType == EWorldType::PIE && World)
        {
            UE_LOG(LogPIETravelBench, Display, TEXT("PIE=%d world=%s mode=%d tick=%d seamless=%d loaded=%s URL=%s nextURL=%s nextSwitch=%f"),
                Context.PIEInstance, *World->GetPathName(), int32(World->GetNetMode()), int32(World->ShouldTick()),
                int32(World->IsInSeamlessTravel()), *GetPathNameSafe(Context.SeamlessTravelHandler.GetLoadedWorld()), *Context.LastURL.ToString(), *World->NextURL, World->NextSwitchCountdown);
        }
    }
}

static void QueueRoleSelections()
{
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (Context.WorldType != EWorldType::PIE || !World)
        {
            continue;
        }

        APlayerController* Player = World->GetFirstPlayerController();
        if (!Player || !Player->IsLocalController())
        {
            continue;
        }

        const uint8 SelectedRole = World->GetNetMode() == NM_Client ? 2 : 1;
        World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Player, [Player, SelectedRole]()
        {
            UFunction* Function = Player->FindFunction(TEXT("ConfirmWorldRole"));
            if (!Function || Function->ParmsSize != sizeof(SelectedRole))
            {
                UE_LOG(LogPIETravelBench, Error, TEXT("Expected the reflected role selection API"));
                return;
            }

            uint8 RoleParameter = SelectedRole;
            UE_LOG(LogPIETravelBench, Display, TEXT("Selecting role=%u world=%s mode=%d"), uint32(SelectedRole),
                *Player->GetWorld()->GetPathName(), int32(Player->GetNetMode()));
            Player->ProcessEvent(Function, &RoleParameter);
        }));
    }
}

static FSceneViewport* GetPIESceneViewport(const FWorldContext& Context)
{
    if (Context.WorldType != EWorldType::PIE || !Context.World() || !Context.GameViewport)
    {
        return nullptr;
    }
    return Context.GameViewport->GetGameViewport();
}

static const SWindow* GetFloatingPIEWindow(const FWorldContext& Context)
{
    const FSlatePlayInEditorInfo* Info = GEditor ? GEditor->SlatePlayInEditorMap.Find(Context.ContextHandle) : nullptr;
    return Info ? Info->SlatePlayInEditorWindow.Pin().Get() : nullptr;
}

static void SetPIEViewportSize(const TArray<FString>& Args)
{
    int32 Width = 0;
    int32 Height = 0;
    if (Args.Num() != 2 || !LexTryParseString(Width, *Args[0]) || !LexTryParseString(Height, *Args[1])
        || Width <= 0 || Height <= 0)
    {
        UE_LOG(LogPIETravelBench, Error, TEXT("Usage: PIETravelBench.SetViewportSize <width> <height>"));
        return;
    }

    int32 Applied = 0;
    if (GEngine)
    {
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            FSceneViewport* Viewport = GetPIESceneViewport(Context);
            if (!Viewport)
            {
                continue;
            }

            Viewport->SetFixedViewportSize(Width, Height);
            ++Applied;
            const FIntPoint Size = Viewport->GetSizeXY();
            const FIntPoint Target = Viewport->GetRenderTargetTextureSizeXY();
            UE_LOG(LogPIETravelBench, Display,
                TEXT("ViewportSize PIE=%d requested=%dx%d viewport=%dx%d target=%dx%d fixed=%d floatingWindow=%p"),
                Context.PIEInstance, Width, Height, Size.X, Size.Y, Target.X, Target.Y,
                int32(Viewport->HasFixedSize()), static_cast<const void*>(GetFloatingPIEWindow(Context)));
        }
    }

    if (Applied == 0)
    {
        UE_LOG(LogPIETravelBench, Warning, TEXT("No active PIE scene viewports to resize"));
    }
}

struct FPIEDrawSize
{
    FIntPoint Viewport;
    FIntPoint Target;

    bool operator==(const FPIEDrawSize& Other) const
    {
        return Viewport == Other.Viewport && Target == Other.Target;
    }
};

struct FPIEDrawAudit
{
    uint64 Draws = 0;
    TSet<const SWindow*> FloatingWindows;
    TArray<FPIEDrawSize, TInlineAllocator<2>> Sizes;
};

static TMap<int32, FPIEDrawAudit> PIEAudits;
static FDelegateHandle PIEAuditHandle;

static void RecordPIEDraw(FViewport* RenderedViewport)
{
    if (!GEngine)
    {
        return;
    }
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        const FSceneViewport* Viewport = GetPIESceneViewport(Context);
        if (!Viewport || Viewport != RenderedViewport || Context.GameViewport->bDisableWorldRendering)
        {
            continue;
        }

        const UGameInstance* Instance = Context.GameViewport->GetGameInstance();
        if (!Instance || !Instance->GetFirstLocalPlayerController(Context.World()))
        {
            return;
        }

        FPIEDrawAudit& Audit = PIEAudits.FindOrAdd(Context.PIEInstance);
        ++Audit.Draws;
        if (const SWindow* Window = GetFloatingPIEWindow(Context))
        {
            Audit.FloatingWindows.Add(Window);
        }
        Audit.Sizes.AddUnique(FPIEDrawSize{Viewport->GetSizeXY(), Viewport->GetRenderTargetTextureSizeXY()});
        return;
    }
}

static void StopDrawAudit()
{
    if (PIEAuditHandle.IsValid())
    {
        UGameViewportClient::OnViewportRendered().Remove(PIEAuditHandle);
        PIEAuditHandle.Reset();
    }
}

static void BeginDrawAudit()
{
    StopDrawAudit();
    PIEAudits.Reset();
    if (GEngine)
    {
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            if (GetPIESceneViewport(Context))
            {
                PIEAudits.FindOrAdd(Context.PIEInstance);
            }
        }
    }
    PIEAuditHandle = UGameViewportClient::OnViewportRendered().AddStatic(&RecordPIEDraw);
    UE_LOG(LogPIETravelBench, Display, TEXT("DrawAuditBegin worlds=%d"), PIEAudits.Num());
}

static void EndDrawAudit()
{
    if (!PIEAuditHandle.IsValid())
    {
        UE_LOG(LogPIETravelBench, Warning, TEXT("Draw audit is not active"));
        return;
    }

    StopDrawAudit();
    TSet<const SWindow*> FloatingWindows;
    uint64 TotalDraws = 0;
    for (const TPair<int32, FPIEDrawAudit>& Entry : PIEAudits)
    {
        const FPIEDrawAudit& Audit = Entry.Value;
        TotalDraws += Audit.Draws;
        UE_LOG(LogPIETravelBench, Display, TEXT("DrawAudit PIE=%d draws=%llu floatingWindows=%d"),
            Entry.Key, Audit.Draws, Audit.FloatingWindows.Num());

        for (const FPIEDrawSize& Size : Audit.Sizes)
        {
            UE_LOG(LogPIETravelBench, Display, TEXT("DrawAuditSize PIE=%d viewport=%dx%d target=%dx%d"),
                Entry.Key, Size.Viewport.X, Size.Viewport.Y, Size.Target.X, Size.Target.Y);
        }
        for (const SWindow* Window : Audit.FloatingWindows)
        {
            FloatingWindows.Add(Window);
            UE_LOG(LogPIETravelBench, Display, TEXT("DrawAuditWindow PIE=%d floatingWindow=%p"),
                Entry.Key, static_cast<const void*>(Window));
        }
    }
    UE_LOG(LogPIETravelBench, Display, TEXT("DrawAuditSummary worlds=%d draws=%llu floatingWindows=%d"),
        PIEAudits.Num(), TotalDraws, FloatingWindows.Num());
    PIEAudits.Reset();
}

static FAutoConsoleCommand RolesCommand(TEXT("PIETravelBench.SelectRoles"), TEXT("Select one role in each local PIE world."),
    FConsoleCommandDelegate::CreateStatic(QueueRoleSelections));
static FAutoConsoleCommand StartCommand(TEXT("PIETravelBench.Start"), TEXT("Start PIE from an override map."),
    FConsoleCommandWithArgsDelegate::CreateStatic(RequestPIE));
static FAutoConsoleCommand WorldsCommand(TEXT("PIETravelBench.Worlds"), TEXT("Log the current PIE world contexts."),
    FConsoleCommandDelegate::CreateStatic(DescribePIEWorlds));
static FAutoConsoleCommand SetViewportSizeCommand(TEXT("PIETravelBench.SetViewportSize"),
    TEXT("Set the fixed render size of each active PIE scene viewport."),
    FConsoleCommandWithArgsDelegate::CreateStatic(SetPIEViewportSize));
static FAutoConsoleCommand DrawAuditBeginCommand(TEXT("PIETravelBench.DrawAuditBegin"),
    TEXT("Start counting rendered PIE viewports and floating windows."),
    FConsoleCommandDelegate::CreateStatic(BeginDrawAudit));
static FAutoConsoleCommand DrawAuditEndCommand(TEXT("PIETravelBench.DrawAuditEnd"),
    TEXT("Print the PIE viewport draw counts and observed dimensions."),
    FConsoleCommandDelegate::CreateStatic(EndDrawAudit));

class FPIETravelBenchModule final : public FDefaultModuleImpl
{
    void ShutdownModule() override
    {
        StopDrawAudit();
        PIEAudits.Reset();
    }
};

IMPLEMENT_MODULE(FPIETravelBenchModule, PIETravelBench)
