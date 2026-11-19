#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Scalability.h"
#include "Subsystems/WorldSubsystem.h"
#include "ArukielGraphicsSettings.generated.h"

class UDirectionalLightComponent;

enum class EArukielAntiAliasingMode : uint8
{
    Off, FXAA, TAA, TSR, DLSSQuality, DLAA
};

enum class EArukielFogQuality : uint8
{
    Off, Medium, Maximum
};

enum class EArukielScalabilityGroup : uint8
{
    ViewDistance, AntiAliasing, Shadow, GlobalIllumination, Reflection, PostProcess,
    Texture, Effects, Foliage, Shading, Landscape, Count
};

struct MSA_API FArukielGraphicsSettings
{
    FIntPoint Resolution = FIntPoint::ZeroValue;
    int32 Preset = INDEX_NONE;
    EArukielAntiAliasingMode AntiAliasing = EArukielAntiAliasingMode::TAA;
    EArukielFogQuality FogQuality = EArukielFogQuality::Maximum;
    bool bHardwareRayTracing = false;
    Scalability::FQualityLevels Quality;

    int32 GetQuality(EArukielScalabilityGroup Group) const;
    void SetQuality(EArukielScalabilityGroup Group, int32 Level);
    void SetPreset(int32 Level);
};

UCLASS()
class MSA_API UArukielGraphicsSettings : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    static FArukielGraphicsSettings GetCurrentSettings();
    static void GetSupportedResolutions(TArray<FIntPoint>& OutResolutions);
    static bool IsDLSSSupported();
    static bool IsHardwareRayTracingSupported();
    static bool ApplySettings(const FArukielGraphicsSettings& Requested, FText& OutStatus);

    void OnWorldBeginPlay(UWorld& InWorld) override;
    void Deinitialize() override;

protected:
    bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
    void UpdateDirectionalFogForShadows();

    TMap<TWeakObjectPtr<UDirectionalLightComponent>, float> DirectionalFogScattering;
    TOptional<FConsoleVariableSinkHandle> ShadowFogSink;
};
