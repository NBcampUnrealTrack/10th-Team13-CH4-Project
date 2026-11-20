#include "RoomBenchLocalLevel.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/LightComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "RHI.h"
#include "SceneInterface.h"
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoomBench, Log, All);

namespace
{
    constexpr double StartupTimeout = 150.0;
    constexpr double WarmSeconds = 30.0;
    constexpr double SampleSeconds = 10.0;
    const FRotator CameraRotation(5.0, -90.0, 0.0);
    const FVector FinalMirrorCameraLocation(6400.0, -4290.0, 150.0);
    const FRotator FinalMirrorCameraRotation(0.0, -90.0, 0.0);
    constexpr float FinalMirrorCameraFov = 82.f;
    const TCHAR* MainMap = TEXT("/Game/MainLevel/Maps/MainLevel");
    const TCHAR* RealityDecor = TEXT("/Game/MainLevel/Maps/MainLevel_Decor_Reality");
    const TCHAR* MirrorDecor = TEXT("/Game/MainLevel/Maps/MainLevel_Decor_Mirror");
    constexpr const TCHAR* GIGroup = TEXT("sg.GlobalIlluminationQuality");
    constexpr const TCHAR* ShadowGroup = TEXT("sg.ShadowQuality");
    const FName RoomLampTag(TEXT("ArukielRoomLamp"));
    const FName RealityLampTag(TEXT("ArukielLamp.Reality"));
    const FName MirrorLampTag(TEXT("ArukielLamp.Mirror"));
    const FName FixtureLightTag(TEXT("ArukielFixtureLight"));
    constexpr const TCHAR* LampReplacementTagPrefix = TEXT("ArukielLamp.Replaces.");

    enum class EPhase
    {
        Join,
        Roles,
        Settle,
        Measure,
        SaveCsv,
        SaveRhi,
        Peer,
        Finished
    };

    UWorld* FindGameWorld()
    {
        if (GEngine)
        {
            for (const FWorldContext& Context : GEngine->GetWorldContexts())
            {
                if (Context.WorldType == EWorldType::Game && Context.World())
                {
                    return Context.World();
                }
            }
        }
        return nullptr;
    }

    int64 GetPlayerWorldRole(const APlayerController& Controller)
    {
        const APlayerState* State = Controller.GetPlayerState<APlayerState>();
        if (State)
        {
            if (const FEnumProperty* Role = FindFProperty<FEnumProperty>(State->GetClass(), TEXT("PlayerWorld")))
            {
                return Role->GetUnderlyingProperty()->GetSignedIntPropertyValue(Role->ContainerPtrToValuePtr<void>(State));
            }
        }
        return INDEX_NONE;
    }

    bool TwoPlayers(const UWorld& World)
    {
        const AGameStateBase* State = World.GetGameState();
        return State && State->PlayerArray.Num() == 2;
    }

    int32 IntCVar(const TCHAR* Name)
    {
        const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
        return Variable ? Variable->GetInt() : INDEX_NONE;
    }

    class FRoomMediumLightingView final : public FSceneViewExtensionBase
    {
    public:
        explicit FRoomMediumLightingView(const FAutoRegister& AutoRegister)
            : FSceneViewExtensionBase(AutoRegister)
        {
        }

        void SetupViewFamily(FSceneViewFamily&) override {}
        void BeginRenderViewFamily(FSceneViewFamily&) override {}

        void SetupView(FSceneViewFamily& ViewFamily, FSceneView& View) override
        {
            if (IntCVar(GIGroup) != 1 || IntCVar(TEXT("r.Lumen.DiffuseIndirect.Allow")) != 0
                || View.bIsSceneCapture || View.bIsReflectionCapture || View.bIsPlanarReflection)
            {
                return;
            }
            const UWorld* World = ViewFamily.Scene ? ViewFamily.Scene->GetWorld() : nullptr;
            if (!World || UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) != MainMap)
            {
                return;
            }

            // Lift dark surfaces in Medium using the existing color grading pass.
            FPostProcessSettings& Settings = View.FinalPostProcessSettings;
            Settings.ColorGammaShadows.W *= 1.18;
            Settings.AutoExposureBias += 0.28f;
        }
    };

    constexpr const TCHAR* QualityGroups[] = {
        TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), ShadowGroup,
        GIGroup, TEXT("sg.ReflectionQuality"), TEXT("sg.PostProcessQuality"),
        TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"), TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality"),
        TEXT("sg.LandscapeQuality")
    };

    struct FLampTarget
    {
        FName ActorName;
        FName ComponentName;
        TWeakObjectPtr<ULightComponent> Component;
    };

    struct FLampState
    {
        TArray<FLampTarget> Targets;
        int32 OtherLightsBefore = 0;
    };

    struct FPresentationWorldState
    {
        FLampState Lamps;
        TWeakObjectPtr<ULevelStreamingDynamic> LocalDecor;
        int64 Role = 0;
        bool bDecorLogged = false;
    };

    FString DescribeWorld(const UWorld& World)
    {
        const FWorldContext* Context = GEngine->GetWorldContextFromWorld(&World);
        return FString::Printf(TEXT("world=%s normalized_map=%s pie_instance=%d net=%d"), *World.GetPathName(),
            *UWorld::RemovePIEPrefix(World.GetPackage()->GetName()), Context ? Context->PIEInstance : INDEX_NONE,
            int32(World.GetNetMode()));
    }

    bool InScene(const ULightComponent& Lamp)
    {
        return Lamp.IsRegistered() && Lamp.ShouldComponentAddToScene() && Lamp.ShouldRender()
            && Lamp.bAffectsWorld && Lamp.Intensity > 0.0f;
    }

    bool IsRoomLampFixture(const AActor& Actor)
    {
        return !Actor.GetIsReplicated() && Actor.ActorHasTag(RoomLampTag)
            && Actor.ActorHasTag(RealityLampTag) != Actor.ActorHasTag(MirrorLampTag);
    }

    void Console(UWorld& World, const TCHAR* Command)
    {
        GEngine->Exec(&World, Command, *GLog);
    }

    FString Position(const FVector& Vector)
    {
        return FString::Printf(TEXT("(%.3f,%.3f,%.3f)"), Vector.X, Vector.Y, Vector.Z);
    }

    FString Rotation(const FRotator& Rotator)
    {
        return FString::Printf(TEXT("(%.3f,%.3f,%.3f)"), Rotator.Pitch, Rotator.Yaw, Rotator.Roll);
    }
}

class FMSARoomBenchModule final : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        if (!GUsingNullRHI && !IsRunningDedicatedServer())
        {
            MediumLightingView = FSceneViewExtensions::NewExtension<FRoomMediumLightingView>();
        }
        const TCHAR* CommandLine = FCommandLine::Get();
        if (!FParse::Value(CommandLine, TEXT("MSARoomBenchRole="), RoleName))
        {
            bPresentation = true;
            Variant = TEXT("stream");
            LampMode = TEXT("off");
            PresentationLampList = FPaths::ConvertRelativePathToFull(
                FPaths::Combine(FPaths::ProjectDir(), TEXT("Tools/Performance/room_lamps.txt")));
            bPresentationLampListOverridden = FParse::Value(CommandLine, TEXT("MSARoomBenchLampList="), PresentationLampList);
            TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FMSARoomBenchModule::Tick));
            Log(TEXT("PRESENTATION"), TEXT("stage=awaiting_local_role"));
            return;
        }

        FParse::Value(CommandLine, TEXT("MSARoomBenchVariant="), Variant);
        if (Variant == TEXT("baseline"))
        {
            Finish(false, TEXT("Use the pre-promotion checkout for the baseline benchmark"));
            return;
        }
        FParse::Value(CommandLine, TEXT("MSARoomBenchId="), RunId);
        FParse::Value(CommandLine, TEXT("MSARoomBenchLampMode="), LampMode);
        if (!LampMode.IsEmpty())
        {
            Quality = 4;
            TargetWidth = 2554;
            TargetHeight = 1352;
        }
        FParse::Value(CommandLine, TEXT("MSARoomBenchQuality="), Quality);
        GIQuality = Quality;
        ShadowQuality = Quality;
        FParse::Value(CommandLine, TEXT("MSARoomBenchGI="), GIQuality);
        FParse::Value(CommandLine, TEXT("MSARoomBenchShadows="), ShadowQuality);
        FParse::Value(CommandLine, TEXT("MSARoomBenchWidth="), TargetWidth);
        FParse::Value(CommandLine, TEXT("MSARoomBenchHeight="), TargetHeight);
        bMeasure = FParse::Param(CommandLine, TEXT("MSARoomBenchMeasure"));
        bFinalMirrorView = FParse::Param(CommandLine, TEXT("MSARoomBenchFinalMirrorView"));
        if ((!RoleName.Equals(TEXT("Reality"), ESearchCase::IgnoreCase) && !RoleName.Equals(TEXT("Mirror"), ESearchCase::IgnoreCase))
            || Variant != TEXT("stream")
            || Quality < 0 || Quality > 4 || GIQuality < 0 || GIQuality > 4 || ShadowQuality < 0 || ShadowQuality > 4
            || TargetWidth <= 0 || TargetHeight <= 0
            || (!LampMode.IsEmpty() && LampMode != TEXT("on") && LampMode != TEXT("off")))
        {
            Finish(false, TEXT("invalid role, variant, lamp mode, quality, or viewport"));
            return;
        }
        bReality = RoleName.Equals(TEXT("Reality"), ESearchCase::IgnoreCase);
        RoleValue = bReality ? 1 : 2;
        if (bFinalMirrorView && (!bMeasure || bReality))
        {
            Finish(false, TEXT("Final mirror camera is only for the rendered Mirror client benchmark"));
            return;
        }
        if (bMeasure && !LampMode.IsEmpty())
        {
            FString ListPath;
            FParse::Value(CommandLine, TEXT("MSARoomBenchLampList="), ListPath);
            FString Failure;
            if (!ReadLampList(ListPath, RoleName, BenchmarkLamps, Failure))
            {
                Finish(false, Failure);
                return;
            }
        }
        BootTime = FPlatformTime::Seconds();
        PhaseStart = BootTime;
        TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FMSARoomBenchModule::Tick));
        Log(TEXT("BOOT"), FString::Printf(TEXT("lamp_mode=%s requested_quality=%d requested_gi=%d requested_shadow=%d requested_viewport=%dx%d"),
            LampMode.IsEmpty() ? TEXT("none") : *LampMode, Quality, GIQuality, ShadowQuality, TargetWidth, TargetHeight));
    }

    virtual void ShutdownModule() override
    {
        MediumLightingView.Reset();
        if (TickHandle.IsValid())
        {
            FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
        }
    }

private:
    void Log(const TCHAR* Event, const FString& Values = FString(), const TCHAR* LocalRole = nullptr) const
    {
        if (bPresentation)
        {
            return;
        }
        UE_LOG(LogRoomBench, Display, TEXT("ROOM_BENCH %s utc=%s id=%s role=%s variant=%s measure=%d %s"), Event,
            *FDateTime::UtcNow().ToIso8601(), *RunId, LocalRole ? LocalRole : *RoleName, *Variant, int32(bMeasure), *Values);
    }

    void Enter(EPhase Next, double Now)
    {
        Phase = Next;
        PhaseStart = Now;
    }

    bool Finish(bool bSuccess, const FString& Details = FString())
    {
        Log(bSuccess ? TEXT("COMPLETE") : TEXT("FAILED"), Details);
        Phase = EPhase::Finished;
        FPlatformMisc::RequestExitWithStatus(false, bSuccess ? 0 : 1);
        return false;
    }

    bool ReadLampList(const FString& Path, const FString& SelectedRole, FLampState& Lamps, FString& Failure)
    {
        Lamps.Targets.Reset();
        TArray<FString> Lines;
        if (Path.IsEmpty() || FPaths::IsRelative(Path) || !FFileHelper::LoadFileToStringArray(Lines, *Path))
        {
            Failure = TEXT("launcher must supply an absolute readable -MSARoomBenchLampList= path");
            return false;
        }

        TSet<FName> AllActors;
        int32 RealityRows = 0, MirrorRows = 0;
        for (const FString& Source : Lines)
        {
            const FString Line = Source.TrimStartAndEnd();
            if (Line.IsEmpty() || Line.StartsWith(TEXT("#")))
            {
                continue;
            }
            TArray<FString> Fields;
            Line.ParseIntoArray(Fields, TEXT("\t"), false);
            if (Fields.Num() != 3 || (Fields[0] != TEXT("Reality") && Fields[0] != TEXT("Mirror"))
                || Fields[1].IsEmpty() || Fields[2].IsEmpty() || AllActors.Contains(FName(*Fields[1])))
            {
                Failure = FString::Printf(TEXT("invalid or repeated lamp entry: %s"), *Line);
                return false;
            }

            const FName ActorName(*Fields[1]);
            AllActors.Add(ActorName);
            if (Fields[0] == TEXT("Reality"))
            {
                ++RealityRows;
            }
            else
            {
                ++MirrorRows;
            }
            if (Fields[0].Equals(SelectedRole, ESearchCase::IgnoreCase))
            {
                Lamps.Targets.Add({ActorName, FName(*Fields[2]), {}});
            }
        }
        if (RealityRows == 0 || MirrorRows == 0)
        {
            Failure = TEXT("lamp list must identify opposite-room lights for both render roles");
            return false;
        }
        return true;
    }

    int32 CountOtherLights(const UWorld& World, const FLampState& Lamps) const
    {
        TSet<const ULightComponent*> Targets;
        for (const FLampTarget& Target : Lamps.Targets)
        {
            Targets.Add(Target.Component.Get());
        }

        TSet<const ULightComponent*> OtherLights;
        for (const AActor* Actor : World.PersistentLevel->Actors)
        {
            if (!Actor)
            {
                continue;
            }
            if (Actor->GetClass() == APointLight::StaticClass())
            {
                const ULightComponent* Light = CastChecked<APointLight>(Actor)->GetLightComponent();
                if (Light && InScene(*Light) && !Targets.Contains(Light))
                {
                    OtherLights.Add(Light);
                }
            }
            if (IsRoomLampFixture(*Actor))
            {
                const TInlineComponentArray<ULightComponent*> FixtureLights(Actor);
                for (const ULightComponent* Light : FixtureLights)
                {
                    if (Light->ComponentHasTag(FixtureLightTag) && InScene(*Light) && !Targets.Contains(Light))
                    {
                        OtherLights.Add(Light);
                    }
                }
            }
        }
        return OtherLights.Num();
    }

    bool ApplyLampMode(UWorld& World, FLampState& Lamps, FString& Failure, const TCHAR* LocalRole = nullptr)
    {
        if (LampMode.IsEmpty())
        {
            return true;
        }

        const bool bLocalReality = LocalRole ? FCString::Stricmp(LocalRole, TEXT("Reality")) == 0 : bReality;
        const FName& OppositeLampTag = bLocalReality ? MirrorLampTag : RealityLampTag;
        TMap<FName, AActor*> Actors;
        TSet<FName> ReplacedActors;
        TSet<ULightComponent*> SeenLights;
        TArray<FLampTarget> Targets;
        for (AActor* Actor : World.PersistentLevel->Actors)
        {
            if (!Actor)
            {
                continue;
            }
            const FName ActorName = Actor->GetFName();
            Actors.Add(ActorName, Actor);
            if (!IsRoomLampFixture(*Actor) || !Actor->ActorHasTag(OppositeLampTag))
            {
                continue;
            }

            const int32 TargetCountBefore = Targets.Num();
            const TInlineComponentArray<ULightComponent*> FixtureLights(Actor);
            for (ULightComponent* Light : FixtureLights)
            {
                if (Light->ComponentHasTag(FixtureLightTag) && InScene(*Light) && !SeenLights.Contains(Light))
                {
                    SeenLights.Add(Light);
                    Targets.Add({ActorName, Light->GetFName(), Light});
                }
            }
            if (Targets.Num() > TargetCountBefore)
            {
                // A migrated fixture identifies the specific legacy lights it replaced.
                for (const FName& Tag : Actor->Tags)
                {
                    FString OldActor = Tag.ToString();
                    if (OldActor.RemoveFromStart(LampReplacementTagPrefix) && !OldActor.IsEmpty())
                    {
                        ReplacedActors.Add(FName(*OldActor));
                    }
                }
            }
        }
        for (const FLampTarget& Target : Lamps.Targets)
        {
            AActor* Actor = Actors.FindRef(Target.ActorName);
            if (!Actor && ReplacedActors.Contains(Target.ActorName))
            {
                continue;
            }
            ULightComponent* Lamp = Actor && Actor->GetClass() == APointLight::StaticClass()
                ? CastChecked<APointLight>(Actor)->GetLightComponent() : nullptr;
            if (!Lamp || Lamp->GetFName() != Target.ComponentName || !InScene(*Lamp) || Actor->GetIsReplicated())
            {
                Failure = FString::Printf(TEXT("expected a visible nonreplicated native point light at %s.%s"),
                    *Target.ActorName.ToString(), *Target.ComponentName.ToString());
                return false;
            }
            if (!SeenLights.Contains(Lamp))
            {
                SeenLights.Add(Lamp);
                Targets.Add({Target.ActorName, Target.ComponentName, Lamp});
            }
        }

        if (Targets.IsEmpty())
        {
            Failure = TEXT("no active opposite-room fixture lights or native point lights were found");
            return false;
        }

        Lamps.Targets = MoveTemp(Targets);
        Lamps.OtherLightsBefore = CountOtherLights(World, Lamps);
        if (LampMode == TEXT("off"))
        {
            for (const FLampTarget& Target : Lamps.Targets)
            {
                Target.Component->SetVisibility(false, false);
            }
        }
        DescribeLampStates(TEXT("APPLIED"), World, Lamps, !bPresentation, LocalRole);
        if (!VerifyLampStates(World, Lamps))
        {
            Failure = TEXT("lamp visibility readback did not match the requested mode");
            return false;
        }
        return true;
    }

    bool VerifyLampStates(const UWorld& World, const FLampState& Lamps) const
    {
        const bool bExpectedVisible = LampMode == TEXT("on");
        for (const FLampTarget& Target : Lamps.Targets)
        {
            const ULightComponent* Lamp = Target.Component.Get();
            if (!Lamp || Lamp->GetVisibleFlag() != bExpectedVisible || InScene(*Lamp) != bExpectedVisible)
            {
                return false;
            }
        }
        return Lamps.Targets.IsEmpty() || CountOtherLights(World, Lamps) == Lamps.OtherLightsBefore;
    }

    void DescribeLampStates(const TCHAR* Stage, const UWorld& World, const FLampState& Lamps, bool bEach,
                            const TCHAR* LocalRole = nullptr) const
    {
        if (Lamps.Targets.IsEmpty())
        {
            return;
        }
        int32 Active = 0;
        for (const FLampTarget& Target : Lamps.Targets)
        {
            const ULightComponent* Lamp = Target.Component.Get();
            const bool bActive = Lamp && InScene(*Lamp);
            Active += bActive ? 1 : 0;
            if (bEach && Lamp)
            {
                Log(TEXT("LAMP_LIGHT"), FString::Printf(TEXT("stage=%s lamp_mode=%s actor=%s component=%s pos=%s visible=%d active=%d mobility=%d casts_shadow=%d intensity=%.3f volumetric_intensity=%.3f"),
                    Stage, *LampMode, *Target.ActorName.ToString(), *Target.ComponentName.ToString(),
                    *Position(Lamp->GetComponentLocation()), int32(Lamp->GetVisibleFlag()), int32(bActive),
                    int32(Lamp->Mobility), int32(Lamp->CastShadows), Lamp->Intensity, Lamp->VolumetricScatteringIntensity));
            }
        }
        FString Detail = FString::Printf(TEXT("stage=%s mode=%s selected=%d enabled_before=%d enabled=%d untouched_before=%d untouched=%d"),
            Stage, *LampMode, Lamps.Targets.Num(), Lamps.Targets.Num(), Active, Lamps.OtherLightsBefore, CountOtherLights(World, Lamps));
        if (bPresentation)
        {
            Detail += TEXT(" ") + DescribeWorld(World);
        }
        Log(TEXT("LAMPS"), Detail, LocalRole);
    }

    bool CurrentPawnReady(const UWorld& World, const APlayerController& Controller) const
    {
        return World.GetPackage()->GetName() == MainMap
            && GetPlayerWorldRole(Controller) == RoleValue && IsValid(Controller.GetPawn());
    }

    bool ApplyCamera(UWorld& World, APlayerController& Controller)
    {
        if (!bFinalMirrorView)
        {
            Controller.SetControlRotation(CameraRotation);
            return true;
        }

        FActorSpawnParameters Spawn;
        Spawn.ObjectFlags |= RF_Transient;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ACameraActor* Camera = World.SpawnActor<ACameraActor>(FinalMirrorCameraLocation, FinalMirrorCameraRotation, Spawn);
        if (!Camera || !Camera->GetCameraComponent())
        {
            return false;
        }
        UCameraComponent* Component = Camera->GetCameraComponent();
        Component->SetFieldOfView(FinalMirrorCameraFov);
        Component->bConstrainAspectRatio = false;
        Controller.SetViewTarget(Camera);
        Log(TEXT("CAMERA"), TEXT("view=final_mirror local_only=1 pawn_unchanged=1"));
        return true;
    }

    bool CameraReady(const APlayerController& Controller) const
    {
        const APlayerCameraManager* Manager = Controller.PlayerCameraManager;
        return !bFinalMirrorView || (Manager && Manager->GetCameraLocation().Equals(FinalMirrorCameraLocation, 0.25)
            && Manager->GetCameraRotation().Equals(FinalMirrorCameraRotation, 0.05)
            && FMath::IsNearlyEqual(Manager->GetFOVAngle(), FinalMirrorCameraFov, 0.05f));
    }

    void Describe(const TCHAR* Stage, UWorld& World, const APlayerController& Controller) const
    {
        int32 SizeX = 0, SizeY = 0;
        Controller.GetViewportSize(SizeX, SizeY);
        const APlayerCameraManager* Camera = Controller.PlayerCameraManager;
        const APawn* Pawn = Controller.GetPawn();
        Log(TEXT("VIEW"), FString::Printf(TEXT("stage=%s net=%d map=%s pawn=%s pawn_pos=%s viewport=%dx%d camera_pos=%s camera_rot=%s fov=%.3f players=%d nullrhi=%d"),
            Stage, int32(World.GetNetMode()), *World.GetPackage()->GetName(), *GetNameSafe(Pawn ? Pawn->GetClass() : nullptr),
            Pawn ? *Position(Pawn->GetActorLocation()) : TEXT("None"), SizeX, SizeY,
            Camera ? *Position(Camera->GetCameraLocation()) : TEXT("None"),
            Camera ? *Rotation(Camera->GetCameraRotation()) : TEXT("None"), Camera ? Camera->GetFOVAngle() : 0.0,
            World.GetGameState() ? World.GetGameState()->PlayerArray.Num() : 0, int32(GUsingNullRHI)));
        for (const ULevelStreaming* Level : World.GetStreamingLevels())
        {
            if (Level)
            {
                Log(TEXT("LEVEL"), FString::Printf(TEXT("stage=%s package=%s source=%s loaded=%d visible=%d local_only=%d"),
                    Stage, *Level->GetWorldAssetPackageName(), *Level->PackageNameToLoad.ToString(),
                    int32(Level->IsLevelLoaded()), int32(Level->IsLevelVisible()), int32(Level->bClientOnlyVisible)));
            }
        }
        for (const ULevel* Level : World.GetLevels())
        {
            if (!Level)
            {
                continue;
            }
            int32 Actors = 0, Meshes = 0, PuzzleClasses = 0;
            for (const AActor* Actor : Level->Actors)
            {
                if (IsValid(Actor))
                {
                    ++Actors;
                    Meshes += Actor->IsA<AStaticMeshActor>() ? 1 : 0;
                    PuzzleClasses += Actor->GetClass()->GetName().Contains(TEXT("Puzzle")) ? 1 : 0;
                }
            }
            Log(TEXT("ACTORS"), FString::Printf(TEXT("stage=%s package=%s persistent=%d actors=%d static_mesh_actors=%d puzzle_named_actors=%d"),
                Stage, *Level->GetPackage()->GetName(), int32(Level == World.PersistentLevel), Actors, Meshes, PuzzleClasses));
        }
    }

    bool RoomReady(const UWorld& World) const
    {
        const ULevelStreamingDynamic* Local = LocalDecor.Get();
        if (bMeasure && (!Local || !Local->IsLevelLoaded() || !Local->IsLevelVisible()))
        {
            return false;
        }
        for (const ULevelStreaming* Level : World.GetStreamingLevels())
        {
            if (Level && Level != Local && Level->IsLevelLoaded())
            {
                const FString Package = Level->GetWorldAssetPackageName();
                if (Package.StartsWith(RealityDecor) || Package.StartsWith(MirrorDecor))
                {
                    return false;
                }
            }
        }
        return true;
    }

    bool RequestLocalRoom(UWorld& World, bool bForReality, TWeakObjectPtr<ULevelStreamingDynamic>& Decor,
                          const TCHAR* LocalRole = nullptr)
    {
        if (!bMeasure && !bPresentation)
        {
            return true;
        }

        const TCHAR* Package = bForReality ? RealityDecor : MirrorDecor;
        ULevelStreamingDynamic::FLoadLevelInstanceParams Params(&World, Package, FTransform::Identity);
        Params.OptionalLevelStreamingClass = URoomBenchLocalLevel::StaticClass();
        Params.LevelStreamingCreatedCallback = [](ULevelStreaming* Level) { Level->bClientOnlyVisible = true; };
        bool bRequested = false;
        Decor = ULevelStreamingDynamic::LoadLevelInstance(Params, bRequested);
        if (bRequested && Decor.IsValid())
        {
            FString Detail = FString::Printf(TEXT("package=%s"), Package);
            if (bPresentation)
            {
                Detail += TEXT(" ") + DescribeWorld(World);
            }
            Log(TEXT("DECOR_REQUEST"), Detail, LocalRole);
            return true;
        }
        return false;
    }

    void RestorePresentationLamps(const FLampState& Lamps)
    {
        for (const FLampTarget& Target : Lamps.Targets)
        {
            if (ULightComponent* Lamp = Target.Component.Get())
            {
                Lamp->SetVisibility(true, false);
            }
        }
    }

    void PresentLocalRole(UWorld& World, int64 LocalRole, FPresentationWorldState& State)
    {
        const bool bLocalReality = LocalRole == 1;
        const TCHAR* LocalRoleName = bLocalReality ? TEXT("Reality") : TEXT("Mirror");
        if (LocalRole != State.Role)
        {
            RestorePresentationLamps(State.Lamps);
            if (ULevelStreamingDynamic* PriorDecor = State.LocalDecor.Get())
            {
                PriorDecor->SetShouldBeVisible(false);
                PriorDecor->SetShouldBeLoaded(false);
                PriorDecor->SetIsRequestingUnloadAndRemoval(true);
            }

            State = FPresentationWorldState{};
            State.Role = LocalRole;
            const bool bRequestedRoom = RequestLocalRoom(World, bLocalReality, State.LocalDecor, LocalRoleName);

            FString Failure;
            const bool bUseFixtureTagsOnly = !bPresentationLampListOverridden && !IFileManager::Get().FileExists(*PresentationLampList);
            const bool bAppliedLamps = (bUseFixtureTagsOnly || ReadLampList(PresentationLampList, LocalRoleName, State.Lamps, Failure))
                && ApplyLampMode(World, State.Lamps, Failure, LocalRoleName);
            if (!bAppliedLamps)
            {
                RestorePresentationLamps(State.Lamps);
                State.Lamps.Targets.Reset();
                Log(TEXT("PRESENTATION"), FString::Printf(TEXT("stage=lamps_skipped %s reason=%s"), *DescribeWorld(World), *Failure),
                    LocalRoleName);
            }
            Log(TEXT("PRESENTATION"), FString::Printf(TEXT("stage=local_role %s role_value=%lld decor_requested=%d lamps_applied=%d gi=%d shadows=%d"),
                *DescribeWorld(World), LocalRole, int32(bRequestedRoom), int32(bAppliedLamps), IntCVar(GIGroup), IntCVar(ShadowGroup)),
                LocalRoleName);
        }

        const ULevelStreamingDynamic* Decor = State.LocalDecor.Get();
        if (State.bDecorLogged || !Decor || !Decor->IsLevelVisible())
        {
            return;
        }
        const TCHAR* OtherPackage = bLocalReality ? MirrorDecor : RealityDecor;
        const bool bOtherLoaded = World.GetStreamingLevels().ContainsByPredicate([OtherPackage](const ULevelStreaming* Level)
        {
            return Level && Level->IsLevelLoaded() && UWorld::RemovePIEPrefix(Level->GetWorldAssetPackageName()).StartsWith(OtherPackage);
        });
        State.bDecorLogged = true;
        Log(TEXT("PRESENTATION"), FString::Printf(TEXT("stage=local_decor_visible %s package=%s source=%s loaded=%d visible=1 opposite_loaded=%d"),
            *DescribeWorld(World), *Decor->GetWorldAssetPackageName(), *Decor->PackageNameToLoad.ToString(),
            int32(Decor->IsLevelLoaded()), int32(bOtherLoaded)), LocalRoleName);
    }

    bool TickPresentations()
    {
        if (!GEngine || GUsingNullRHI)
        {
            return true;
        }

        TSet<TWeakObjectPtr<UWorld>> ActiveWorlds;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            UWorld* World = Context.World();
            if (!World || (Context.WorldType != EWorldType::Game && Context.WorldType != EWorldType::PIE)
                || !World->HasBegunPlay() || !World->PersistentLevel
                || UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) != MainMap)
            {
                continue;
            }
            const TWeakObjectPtr<UWorld> Key(World);
            ActiveWorlds.Add(Key);
            if (World->IsInSeamlessTravel() || World->GetWorldSettings()->ActorHasTag(TEXT("ArukielIntro.Active")))
            {
                continue;
            }

            UGameInstance* Instance = World->GetGameInstance();
            APlayerController* Controller = Instance ? Instance->GetFirstLocalPlayerController(World) : nullptr;
            if (!Controller || Controller->GetWorld() != World || !Controller->IsLocalController() || !IsValid(Controller->GetPawn()))
            {
                continue;
            }
            const int64 LocalRole = GetPlayerWorldRole(*Controller);
            if (LocalRole != 1 && LocalRole != 2)
            {
                continue;
            }

            PresentLocalRole(*World, LocalRole, PresentationWorlds.FindOrAdd(Key));
        }
        for (auto Iterator = PresentationWorlds.CreateIterator(); Iterator; ++Iterator)
        {
            if (!ActiveWorlds.Contains(Iterator.Key()))
            {
                Iterator.RemoveCurrent();
            }
        }
        return true;
    }

    void ConfigureSample(UWorld& World)
    {
        const FString QualityCommand = FString::Printf(TEXT("scalability %d"), Quality);
        Console(World, *QualityCommand);
        if (GIQuality != Quality)
        {
            Console(World, *FString::Printf(TEXT("%s %d"), GIGroup, GIQuality));
        }
        if (ShadowQuality != Quality)
        {
            Console(World, *FString::Printf(TEXT("%s %d"), ShadowGroup, ShadowQuality));
        }
        Console(World, TEXT("r.ScreenPercentage 100"));
        Console(World, TEXT("r.DynamicRes.OperationMode 0"));
        Console(World, TEXT("r.VSync 0"));
        Console(World, TEXT("t.MaxFPS 0"));
        Console(World, TEXT("r.GPUCsvStatsEnabled 1"));
    }

    bool ReportQuality() const
    {
        bool bMatches = true;
        FString Details = FString::Printf(TEXT("quality_requested=%d gi_requested=%d shadow_requested=%d screen_percentage=%d hwrt=%d lumen_gi=%d lumen_reflections=%d dynamic_res=%d vsync=%d fog=%d fog_grid_pixel=%d fog_grid_z=%d lumen_probe_downsample=%d"),
            Quality, GIQuality, ShadowQuality, IntCVar(TEXT("r.ScreenPercentage")), IntCVar(TEXT("r.Lumen.HardwareRayTracing")),
            IntCVar(TEXT("r.Lumen.DiffuseIndirect.Allow")), IntCVar(TEXT("r.Lumen.Reflections.Allow")),
            IntCVar(TEXT("r.DynamicRes.OperationMode")), IntCVar(TEXT("r.VSync")), IntCVar(TEXT("r.VolumetricFog")),
            IntCVar(TEXT("r.VolumetricFog.GridPixelSize")), IntCVar(TEXT("r.VolumetricFog.GridSizeZ")),
            IntCVar(TEXT("r.Lumen.ScreenProbeGather.DownsampleFactor")));
        for (const TCHAR* Group : QualityGroups)
        {
            const int32 Expected = FCString::Strcmp(Group, GIGroup) == 0 ? GIQuality
                : FCString::Strcmp(Group, ShadowGroup) == 0 ? ShadowQuality : Quality;
            const int32 Value = IntCVar(Group);
            bMatches &= Value == Expected;
            Details += FString::Printf(TEXT(" %s=%d"), Group + 3, Value);
        }
        Log(TEXT("QUALITY"), Details);
        return bMatches && IntCVar(TEXT("r.ScreenPercentage")) == 100;
    }

    bool Tick(float /*DeltaSeconds*/)
    {
        const double Now = FPlatformTime::Seconds();
        const double Elapsed = Now - PhaseStart;
        if (bPresentation)
        {
            return TickPresentations();
        }
        UWorld* World = FindGameWorld();
        APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
        if (Phase == EPhase::Peer)
        {
            if (!World || !Controller || !CurrentPawnReady(*World, *Controller) || !TwoPlayers(*World))
            {
                return Finish(true, TEXT("peer disconnected or session ended"));
            }
            return true;
        }
        if ((Phase == EPhase::Join || Phase == EPhase::Roles || Phase == EPhase::Settle) && Now - BootTime > StartupTimeout)
        {
            if (World && Controller)
            {
                Describe(TEXT("TIMEOUT"), *World, *Controller);
            }
            return Finish(false, FString::Printf(TEXT("readiness timeout phase=%d"), int32(Phase)));
        }
        if (!World || !Controller || !Controller->IsLocalController() || !World->HasBegunPlay())
        {
            return true;
        }

        switch (Phase)
        {
        case EPhase::Join:
            if (World->GetNetMode() == (bReality ? NM_ListenServer : NM_Client) && TwoPlayers(*World))
            {
                if (GUsingNullRHI == bMeasure)
                {
                    return Finish(false, TEXT("rendering and NullRHI do not match launch contract"));
                }
                if (!bMeasure)
                {
                    Console(*World, TEXT("t.MaxFPS 60"));
                }
                UFunction* Select = Controller->FindFunction(TEXT("ConfirmWorldRole"));
                if (!Select || Select->ParmsSize != sizeof(RoleValue))
                {
                    return Finish(false, TEXT("role selection function not reflected"));
                }
                Log(TEXT("ROLE_REQUEST"), FString::Printf(TEXT("mode=%d map=%s value=%u"),
                    int32(World->GetNetMode()), *World->GetPackage()->GetName(), uint32(RoleValue)));
                uint8 Value = RoleValue;
                Controller->ProcessEvent(Select, &Value);
                Enter(EPhase::Roles, Now);
            }
            break;
        case EPhase::Roles:
            if (CurrentPawnReady(*World, *Controller) && TwoPlayers(*World))
            {
                if (!RequestLocalRoom(*World, bReality, LocalDecor))
                {
                    return Finish(false, TEXT("role decor level failed to stream"));
                }
                if (bMeasure)
                {
                    ConfigureSample(*World);
                    if (!ApplyCamera(*World, *Controller))
                    {
                        return Finish(false, TEXT("could not create the benchmark mirror camera"));
                    }
                    FString Failure;
                    if (!ApplyLampMode(*World, BenchmarkLamps, Failure))
                    {
                        return Finish(false, Failure);
                    }
                }
                Describe(TEXT("MAIN_READY"), *World, *Controller);
                Enter(EPhase::Settle, Now);
            }
            break;
        case EPhase::Settle:
            if (CurrentPawnReady(*World, *Controller) && TwoPlayers(*World) && RoomReady(*World))
            {
                if (!bMeasure)
                {
                    Describe(TEXT("PEER_READY"), *World, *Controller);
                    Enter(EPhase::Peer, Now);
                    break;
                }
                int32 SizeX = 0, SizeY = 0;
                Controller->GetViewportSize(SizeX, SizeY);
                if (!WarmStart && SizeX == TargetWidth && SizeY == TargetHeight && CameraReady(*Controller))
                {
                    WarmStart = Now;
                    Describe(TEXT("WARM_BEGIN"), *World, *Controller);
                    Log(TEXT("WARM_BEGIN"));
                }
                if (WarmStart && Now - WarmStart >= WarmSeconds)
                {
                    if (SizeX != TargetWidth || SizeY != TargetHeight || !CameraReady(*Controller))
                    {
                        return Finish(false, TEXT("viewport resolution or mirror camera changed during warmup"));
                    }
                    Describe(TEXT("STEADY_BEGIN"), *World, *Controller);
                    DescribeLampStates(TEXT("STEADY_BEGIN"), *World, BenchmarkLamps, false);
                    if (!ReportQuality() || !VerifyLampStates(*World, BenchmarkLamps))
                    {
                        return Finish(false, TEXT("quality or lamp state did not match the benchmark"));
                    }
                    Log(TEXT("STEADY_BEGIN"));
                    Console(*World, TEXT("CsvProfile Start"));
                    Enter(EPhase::Measure, Now);
                }
            }
            break;
        case EPhase::Measure:
            if (!CurrentPawnReady(*World, *Controller) || !TwoPlayers(*World) || !RoomReady(*World) || !CameraReady(*Controller))
            {
                Console(*World, TEXT("CsvProfile Stop"));
                return Finish(false, TEXT("session or role decor changed while measuring"));
            }
            if (Elapsed >= SampleSeconds)
            {
                Log(TEXT("STEADY_END"));
                Console(*World, TEXT("CsvProfile Stop"));
                Describe(TEXT("STEADY_END"), *World, *Controller);
                DescribeLampStates(TEXT("STEADY_END"), *World, BenchmarkLamps, false);
                if (!VerifyLampStates(*World, BenchmarkLamps))
                {
                    return Finish(false, TEXT("lamp state changed during the sample"));
                }
                Enter(EPhase::SaveCsv, Now);
            }
            break;
        case EPhase::SaveCsv:
            if (Elapsed >= 5.0)
            {
                Log(TEXT("RHI_DUMP"));
                Console(*World, TEXT("rhi.DumpResourceMemory all -csvfile"));
                Enter(EPhase::SaveRhi, Now);
            }
            break;
        case EPhase::SaveRhi:
            if (Elapsed >= 3.0)
            {
                TArray<FString> Profiles, DumpFiles;
                const FString Folder = FPaths::ProjectSavedDir() / TEXT("Profiling");
                IFileManager::Get().FindFilesRecursive(Profiles, *Folder, TEXT("Profile*.csv"), true, false);
                IFileManager::Get().FindFilesRecursive(DumpFiles, *Folder, TEXT("rhiDumpResourceMemory-*.csv"), true, false);
                if (Profiles.Num() == 1 && DumpFiles.Num() == 1)
                {
                    return Finish(true, FString::Printf(TEXT("profile=%s rhi=%s"), *Profiles[0], *DumpFiles[0]));
                }
                if (Elapsed >= 20.0)
                {
                    return Finish(false, FString::Printf(TEXT("capture files missing or ambiguous profiles=%d dumps=%d"), Profiles.Num(), DumpFiles.Num()));
                }
            }
            break;
        case EPhase::Peer:
        case EPhase::Finished:
            break;
        }
        return true;
    }

    TSharedPtr<FRoomMediumLightingView, ESPMode::ThreadSafe> MediumLightingView;
    FTSTicker::FDelegateHandle TickHandle;
    TWeakObjectPtr<ULevelStreamingDynamic> LocalDecor;
    TMap<TWeakObjectPtr<UWorld>, FPresentationWorldState> PresentationWorlds;
    EPhase Phase = EPhase::Join;
    FString RoleName;
    FString Variant;
    FString RunId;
    FString LampMode;
    FString PresentationLampList;
    FLampState BenchmarkLamps;
    double BootTime = 0;
    double PhaseStart = 0;
    double WarmStart = 0;
    uint8 RoleValue = 0;
    int32 Quality = 1;
    int32 GIQuality = 1;
    int32 ShadowQuality = 1;
    int32 TargetWidth = 1920;
    int32 TargetHeight = 1080;
    bool bReality = false;
    bool bMeasure = false;
    bool bFinalMirrorView = false;
    bool bPresentation = false;
    bool bPresentationLampListOverridden = false;
};

IMPLEMENT_MODULE(FMSARoomBenchModule, MSARoomBench)
