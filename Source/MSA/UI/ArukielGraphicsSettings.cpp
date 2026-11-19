#include "ArukielGraphicsSettings.h"

#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "RHI.h"
#include "RenderResource.h"
#include "RenderUtils.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "ArukielGraphicsSettings"

namespace
{
using EAA = EArukielAntiAliasingMode;
using EFog = EArukielFogQuality;
using FQualityLevels = Scalability::FQualityLevels;

constexpr TCHAR SettingsSection[] = TEXT("Arukiel.Graphics");
constexpr TCHAR AAModeKey[] = TEXT("AntiAliasingMode");
constexpr TCHAR FogQualityKey[] = TEXT("FogQuality");
constexpr TCHAR HardwareRTKey[] = TEXT("bHardwareRayTracing");
constexpr TCHAR MainLevelPackage[] = TEXT("/Game/MainLevel/Maps/MainLevel");
const FName RealityLightTag(TEXT("ArukielLamp.Reality"));
const FName MirrorLightTag(TEXT("ArukielLamp.Mirror"));
constexpr int32 MinHardwareRayTracingQuality = 2;
constexpr int32 CinematicQuality = 4;

constexpr int32 FQualityLevels::* QualityFields[] = {
    &FQualityLevels::ViewDistanceQuality,
    &FQualityLevels::AntiAliasingQuality,
    &FQualityLevels::ShadowQuality,
    &FQualityLevels::GlobalIlluminationQuality,
    &FQualityLevels::ReflectionQuality,
    &FQualityLevels::PostProcessQuality,
    &FQualityLevels::TextureQuality,
    &FQualityLevels::EffectsQuality,
    &FQualityLevels::FoliageQuality,
    &FQualityLevels::ShadingQuality,
    &FQualityLevels::LandscapeQuality,
};
static_assert(UE_ARRAY_COUNT(QualityFields) == static_cast<int32>(EArukielScalabilityGroup::Count));

IConsoleVariable* FindCVar(const TCHAR* Name)
{
    return IConsoleManager::Get().FindConsoleVariable(Name);
}

template <typename T>
void SetRenderCVar(const TCHAR* Name, T Value)
{
    if (IConsoleVariable* Variable = FindCVar(Name))
    {
        // Project and developer console values can already have higher priority than game settings.
        const auto Priority = static_cast<EConsoleVariableFlags>(Variable->GetFlags() & ECVF_SetByMask);
        Variable->Set(Value, Priority < ECVF_SetByGameOverride ? ECVF_SetByGameOverride : Priority);
    }
}

EAA ReadActiveAAMode()
{
    if (const IConsoleVariable* DLSS = FindCVar(TEXT("r.NGX.DLSS.Enable")); DLSS && DLSS->GetInt() != 0)
    {
        const IConsoleVariable* ScreenPercentage = FindCVar(TEXT("r.ScreenPercentage"));
        return ScreenPercentage && ScreenPercentage->GetFloat() >= 99.9f ? EAA::DLAA : EAA::DLSSQuality;
    }
    const IConsoleVariable* AA = FindCVar(TEXT("r.AntiAliasingMethod"));
    switch (AA ? AA->GetInt() : 2)
    {
    case 0: return EAA::Off;
    case 1: return EAA::FXAA;
    case 4: return EAA::TSR;
    default: return EAA::TAA;
    }
}

int32 EngineAAMethod(EAA Mode)
{
    switch (Mode)
    {
    case EAA::Off: return 0;
    case EAA::FXAA: return 1;
    case EAA::TSR: return 4;
    default: return 2;
    }
}

bool IsNvidiaMode(EAA Mode)
{
    return Mode == EAA::DLSSQuality || Mode == EAA::DLAA;
}

EFog ReadFogQuality()
{
    int32 SavedQuality = static_cast<int32>(EFog::Maximum);
    GConfig->GetInt(SettingsSection, FogQualityKey, SavedQuality, GGameUserSettingsIni);
    return static_cast<EFog>(FMath::Clamp(SavedQuality, static_cast<int32>(EFog::Off), static_cast<int32>(EFog::Maximum)));
}

void ApplyFogQuality(EFog Quality)
{
    const int32 Enabled = Quality != EFog::Off ? 1 : 0;
    SetRenderCVar(TEXT("r.Fog"), Enabled);
    SetRenderCVar(TEXT("r.VolumetricFog"), Enabled);
    SetRenderCVar(TEXT("r.LocalFogVolume"), Enabled);
    if (Enabled)
    {
        // Fog remains independently selectable even though Unreal's shadow scalability also sets the fog grid.
        const bool bMaximum = Quality == EFog::Maximum;
        SetRenderCVar(TEXT("r.VolumetricFog.GridPixelSize"), bMaximum ? 4 : 16);
        SetRenderCVar(TEXT("r.VolumetricFog.GridSizeZ"), bMaximum ? 128 : 64);
        SetRenderCVar(TEXT("r.VolumetricFog.HistoryMissSupersampleCount"), bMaximum ? 16 : 4);
        SetRenderCVar(TEXT("r.LocalFogVolume.GlobalStartDistance"), bMaximum ? 170.0f : 400.0f);
    }
}

void ApplyRenderSettings(EAA Mode, bool bHardwareRT, float ScalabilityPercentage)
{
    const bool bDLSS = IsNvidiaMode(Mode);
    SetRenderCVar(TEXT("r.AntiAliasingMethod"), EngineAAMethod(Mode));
#if WITH_EDITOR
    if (GIsEditor)
    {
        SetRenderCVar(TEXT("r.Editor.Viewport.OverridePIEScreenPercentage"), 0);
    }
#endif
    if (bDLSS)
    {
        SetRenderCVar(TEXT("r.TemporalAA.Upscaler"), 1);
        SetRenderCVar(TEXT("r.TemporalAA.Upsampling"), 1);
        SetRenderCVar(TEXT("r.NGX.DLSS.DenoiserMode"), 0);
    }
    // The installed NVIDIA plugin selects SR Quality at 66.7% and DLAA at 100%.
    const float ScreenPercentage = Mode == EAA::DLAA ? 100.0f
        : Mode == EAA::DLSSQuality ? 66.7f : ScalabilityPercentage;
    SetRenderCVar(TEXT("r.ScreenPercentage"), ScreenPercentage);
    SetRenderCVar(TEXT("r.NGX.DLSS.Enable"), bDLSS ? 1 : 0);

    if (UArukielGraphicsSettings::IsHardwareRayTracingSupported())
    {
        if (IConsoleVariable* RT = FindCVar(TEXT("r.RayTracing.Enable")); RT && (RT->GetInt() != 0) != bHardwareRT)
        {
            SetRenderCVar(TEXT("r.RayTracing.Enable"), bHardwareRT ? 1 : 0);
        }
    }
}

void ClampForHardwareRT(FQualityLevels& Quality)
{
    for (auto Field : QualityFields)
    {
        Quality.*Field = FMath::Max(Quality.*Field, MinHardwareRayTracingQuality);
    }
}
} // namespace

int32 FArukielGraphicsSettings::GetQuality(EArukielScalabilityGroup Group) const
{
    return Quality.*QualityFields[static_cast<int32>(Group)];
}

void FArukielGraphicsSettings::SetQuality(EArukielScalabilityGroup Group, int32 Level)
{
    Quality.*QualityFields[static_cast<int32>(Group)] = FMath::Clamp(Level, 0, CinematicQuality);
    Preset = Quality.GetSingleQualityLevel();
}

void FArukielGraphicsSettings::SetPreset(int32 Level)
{
    Preset = FMath::Clamp(Level, 0, CinematicQuality);
    Quality.SetFromSingleQualityLevel(Preset);
}

FArukielGraphicsSettings UArukielGraphicsSettings::GetCurrentSettings()
{
    FArukielGraphicsSettings Result;
    if (const UGameUserSettings* UserSettings = UGameUserSettings::GetGameUserSettings())
    {
        Result.Resolution = UserSettings->GetScreenResolution();
        if (Result.Resolution.X <= 0 || Result.Resolution.Y <= 0)
        {
            Result.Resolution = UserSettings->GetDesktopResolution();
        }
    }
    Result.Quality = Scalability::GetQualityLevels();
    Result.Preset = Result.Quality.GetSingleQualityLevel();
    Result.AntiAliasing = ReadActiveAAMode();
    Result.FogQuality = ReadFogQuality();
    Result.bHardwareRayTracing = IsHardwareRayTracingSupported() && IsRayTracingEnabled();
    return Result;
}

void UArukielGraphicsSettings::GetSupportedResolutions(TArray<FIntPoint>& OutResolutions)
{
    OutResolutions.Reset();
    UKismetSystemLibrary::GetSupportedFullscreenResolutions(OutResolutions);
    const FIntPoint Current = GetCurrentSettings().Resolution;
    if (Current.X > 0 && Current.Y > 0)
    {
        OutResolutions.AddUnique(Current);
    }
    OutResolutions.Sort([](const FIntPoint& A, const FIntPoint& B)
    {
        return A.X == B.X ? A.Y < B.Y : A.X < B.X;
    });
}

bool UArukielGraphicsSettings::IsDLSSSupported()
{
    // Query at runtime so the options screen compiles on team builds without the optional NVIDIA plugin.
    UClass* Library = FindObject<UClass>(nullptr, TEXT("/Script/DLSSBlueprint.DLSSLibrary"));
    UFunction* SupportQuery = Library ? Library->FindFunctionByName(TEXT("IsDLSSSupported")) : nullptr;
    const FBoolProperty* ReturnValue = SupportQuery ? CastField<FBoolProperty>(SupportQuery->GetReturnProperty()) : nullptr;
    if (!ReturnValue || !FindCVar(TEXT("r.NGX.DLSS.Enable")))
    {
        return false;
    }
    FStructOnScope Parameters(SupportQuery);
    Library->GetDefaultObject()->ProcessEvent(SupportQuery, Parameters.GetStructMemory());
    return ReturnValue->GetPropertyValue_InContainer(Parameters.GetStructMemory());
}

bool UArukielGraphicsSettings::IsHardwareRayTracingSupported()
{
    return GIsRHIInitialized && GetRayTracingMode() == ERayTracingMode::Dynamic;
}

bool UArukielGraphicsSettings::ApplySettings(const FArukielGraphicsSettings& Requested, FText& OutStatus)
{
    UGameUserSettings* UserSettings = UGameUserSettings::GetGameUserSettings();
    if (!UserSettings)
    {
        OutStatus = LOCTEXT("SettingsUnavailable", "게임 설정을 불러올 수 없어.");
        return false;
    }
    if ((IsNvidiaMode(Requested.AntiAliasing) && !IsDLSSSupported())
        || (Requested.bHardwareRayTracing && !IsHardwareRayTracingSupported()))
    {
        OutStatus = LOCTEXT("UnsupportedMode", "현재 그래픽 환경에서 지원하지 않는 옵션이야.");
        return false;
    }

    TArray<FIntPoint> Resolutions;
    GetSupportedResolutions(Resolutions);
    if (!Resolutions.Contains(Requested.Resolution))
    {
        OutStatus = LOCTEXT("UnsupportedResolution", "지원되는 해상도를 선택해 줘.");
        return false;
    }

    FQualityLevels Quality = Requested.Quality;
    const bool bRaisedQuality = Requested.bHardwareRayTracing && Quality.GetMinQualityLevel() < MinHardwareRayTracingQuality;
    if (Requested.bHardwareRayTracing)
    {
        ClampForHardwareRT(Quality);
    }
    if (GetCurrentSettings().Resolution != Requested.Resolution)
    {
        // Borderless fullscreen follows the desktop size. Use windowed mode for a different output size.
        if (UserSettings->GetFullscreenMode() == EWindowMode::WindowedFullscreen
            && Requested.Resolution != UserSettings->GetDesktopResolution())
        {
            UserSettings->SetFullscreenMode(EWindowMode::Windowed);
        }
        UserSettings->SetScreenResolution(Requested.Resolution);
        UserSettings->ApplyResolutionSettings(false);
        UserSettings->ConfirmVideoMode();
    }
    UserSettings->ScalabilityQuality = Quality;
    UserSettings->ApplyNonResolutionSettings();
    ApplyRenderSettings(Requested.AntiAliasing, Requested.bHardwareRayTracing, Quality.ResolutionQuality);
    ApplyFogQuality(Requested.FogQuality);
    IConsoleManager::Get().CallAllConsoleVariableSinks();
    GConfig->SetInt(SettingsSection, AAModeKey, static_cast<int32>(Requested.AntiAliasing), GGameUserSettingsIni);
    GConfig->SetInt(SettingsSection, FogQualityKey, static_cast<int32>(Requested.FogQuality), GGameUserSettingsIni);
    GConfig->SetBool(SettingsSection, HardwareRTKey, Requested.bHardwareRayTracing, GGameUserSettingsIni);
    UserSettings->SaveSettings();
    GConfig->Flush(false, GGameUserSettingsIni);

    OutStatus = bRaisedQuality
        ? LOCTEXT("RaisedQuality", "레이트레이싱을 켜고 성능 설정을 높음 이상으로 맞췄어.")
        : LOCTEXT("SettingsApplied", "그래픽 설정을 적용했어.");
    return true;
}

bool UArukielGraphicsSettings::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UArukielGraphicsSettings::OnWorldBeginPlay(UWorld& InWorld)
{
    if (InWorld.GetNetMode() == NM_DedicatedServer
        || FParse::Param(FCommandLine::Get(), TEXT("MSAReviewMatchBenchmarkRender")))
    {
        return;
    }
    int32 SavedAA = static_cast<int32>(EAA::TAA);
    bool bHardwareRT = false;
    const bool bHasAA = GConfig->GetInt(SettingsSection, AAModeKey, SavedAA, GGameUserSettingsIni);
    const bool bHasRT = GConfig->GetBool(SettingsSection, HardwareRTKey, bHardwareRT, GGameUserSettingsIni);
    if (bHasAA || bHasRT)
    {
        EAA Mode = static_cast<EAA>(FMath::Clamp(SavedAA, static_cast<int32>(EAA::Off), static_cast<int32>(EAA::DLAA)));
        if (IsNvidiaMode(Mode) && !IsDLSSSupported())
        {
            Mode = EAA::TAA;
        }
        bHardwareRT = bHardwareRT && IsHardwareRayTracingSupported();
        FQualityLevels Quality = Scalability::GetQualityLevels();
        if (bHardwareRT && Quality.GetMinQualityLevel() < MinHardwareRayTracingQuality)
        {
            ClampForHardwareRT(Quality);
            Scalability::SetQualityLevels(Quality);
        }
        ApplyRenderSettings(Mode, bHardwareRT, Quality.ResolutionQuality);
    }
    ApplyFogQuality(ReadFogQuality());
    if (UWorld::RemovePIEPrefix(InWorld.GetPackage()->GetName()) == MainLevelPackage)
    {
        for (TActorIterator<ADirectionalLight> It(&InWorld); It; ++It)
        {
            ADirectionalLight* Light = *It;
            if (Light->GetLevel() == InWorld.PersistentLevel
                && (Light->ActorHasTag(RealityLightTag) || Light->ActorHasTag(MirrorLightTag)))
            {
                if (UDirectionalLightComponent* Component = Light->FindComponentByClass<UDirectionalLightComponent>())
                {
                    DirectionalFogScattering.Add(Component, Component->VolumetricScatteringIntensity);
                }
            }
        }
        if (!DirectionalFogScattering.IsEmpty())
        {
            ShadowFogSink = IConsoleManager::Get().RegisterConsoleVariableSink_Handle(
                FConsoleCommandDelegate::CreateUObject(this, &UArukielGraphicsSettings::UpdateDirectionalFogForShadows));
            UpdateDirectionalFogForShadows();
        }
    }
    IConsoleManager::Get().CallAllConsoleVariableSinks();
}

void UArukielGraphicsSettings::UpdateDirectionalFogForShadows()
{
    const IConsoleVariable* ShadowQuality = FindCVar(TEXT("r.ShadowQuality"));
    if (!ShadowQuality)
    {
        return;
    }

    // Without shadow maps the room's directional light scatters through walls and fills the room with haze.
    const IConsoleVariable* DynamicShadows = FindCVar(TEXT("ShowFlag.DynamicShadows"));
    const bool bShadowsEnabled = ShadowQuality->GetInt() > 0 && (!DynamicShadows || DynamicShadows->GetInt() != 0);
    for (const auto& Entry : DirectionalFogScattering)
    {
        if (UDirectionalLightComponent* Light = Entry.Key.Get())
        {
            const float Scattering = bShadowsEnabled ? Entry.Value : 0.0f;
            if (Light->VolumetricScatteringIntensity != Scattering)
            {
                Light->SetVolumetricScatteringIntensity(Scattering);
            }
        }
    }
}

void UArukielGraphicsSettings::Deinitialize()
{
    if (ShadowFogSink.IsSet())
    {
        IConsoleManager::Get().UnregisterConsoleVariableSink_Handle(ShadowFogSink.GetValue());
        ShadowFogSink.Reset();
    }
    DirectionalFogScattering.Reset();
    Super::Deinitialize();
}

#undef LOCTEXT_NAMESPACE
