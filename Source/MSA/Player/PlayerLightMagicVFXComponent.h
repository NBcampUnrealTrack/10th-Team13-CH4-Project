#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "../Puzzle/ProjectorBeamVFXComponent.h"
#include "PlayerLightMagicVFXComponent.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class USceneComponent;
class USpotLightComponent;
class USkeletalMesh;

USTRUCT()
struct FPlayerLightMagicCastState
{
	GENERATED_BODY()

	UPROPERTY() bool bCasting = false;
	UPROPERTY() uint16 CastId = 0;
	UPROPERTY() float StartTime = 0.f;
	UPROPERTY() FVector_NetQuantize Origin;
	UPROPERTY() FVector_NetQuantize Target;
	UPROPERTY() FVector_NetQuantizeNormal HitNormal;
	UPROPERTY() bool bHit = false;
};

// Add the BP child to a character to opt into charging, particles and a traced beam.
UCLASS(Blueprintable, ClassGroup=(Magic), meta=(BlueprintSpawnableComponent))
class MSA_API UPlayerLightMagicVFXComponent : public UProjectorBeamVFXComponent
{
	GENERATED_BODY()

public:
	UPlayerLightMagicVFXComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintCallable, Category="Light Magic") void BeginCast();
	UFUNCTION(BlueprintCallable, Category="Light Magic") void EndCast();
	UFUNCTION(BlueprintPure, Category="Light Magic") bool IsCasting() const;
	UFUNCTION(BlueprintPure, Category="Light Magic") bool IsBeamActive() const;
	UFUNCTION(BlueprintPure, Category="Light Magic") float GetChargeProgress() const;
	UFUNCTION(BlueprintPure, Category="Light Magic") float GetBeamTravelProgress() const;
	UFUNCTION(BlueprintPure, Category="Light Magic") FVector GetBeamStart() const { return BeamStart; }
	UFUNCTION(BlueprintPure, Category="Light Magic") FVector GetBeamEnd() const { return BeamEnd; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;
	virtual void Deactivate() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Charge", meta=(ClampMin="0.05", ClampMax="3.0", Units="s"))
	float ChargeDuration = .55f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Charge", meta=(ClampMin="4", ClampMax="96"))
	int32 ParticleCount = 32;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Charge", meta=(ClampMin="1.0", ClampMax="100.0", Units="cm"))
	float ChargeRadius = 26.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Charge")
	TObjectPtr<UMaterialInterface> ParticleMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Lighting", meta=(ClampMin="0", ClampMax="8"))
	int32 ParticleLightCount = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Lighting", meta=(ClampMin="0.0"))
	float ParticleLightIntensity = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Lighting", meta=(ClampMin="1.0", Units="cm"))
	float ParticleLightRadius = 110.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Lighting", meta=(ClampMin="0.0"))
	float ParticleIndirectLightingIntensity = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Beam", meta=(ClampMin="100.0", Units="cm/s"))
	float BeamTravelSpeed = 3200.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Beam", meta=(ClampMin="0.0"))
	float BeamFlowSpeed = 2.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Beam", meta=(ClampMin="0.0"))
	float BeamFlowStrength = .65f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Wand")
	FName TipBone = TEXT("wand_r");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Wand", meta=(Units="cm"))
	FVector TipOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Light Magic|Wand")
	TMap<TSoftObjectPtr<USkeletalMesh>, FVector> MeshTipOffsets;

private:
	bool IsLocalCaster() const;
	float ClockTime() const;
	float Elapsed() const;
	void UpdateAim(FVector& Origin, FVector& Target, FVector& Normal, bool& bHit);
	FVector WandTip() const;
	void SetGameplayOutput(bool bEnabled);
	void UpdateParticles(const FVector& Origin, float Time, float Progress);
	void SetSprite(UStaticMeshComponent* Sprite, const FVector& Position, float Size, bool bVisible) const;
	void HideEffects();
	void DestroyEffects();
	UStaticMeshComponent* CreateSprite(FName Name);
	UPointLightComponent* CreateLight(FName Name, float Radius);
	void ApplyServerState(uint16 CastId, bool bCasting);
	bool ValidateAim(const FVector& Origin, const FVector& Target) const;

	UFUNCTION(Server, Reliable) void ServerBeginCast(uint16 CastId, FVector_NetQuantize Origin,
		FVector_NetQuantize Target, FVector_NetQuantizeNormal Normal, bool bHit);
	UFUNCTION(Server, Reliable) void ServerEndCast(uint16 CastId);
	UFUNCTION(Server, Unreliable) void ServerUpdateAim(uint16 CastId, FVector_NetQuantize Origin,
		FVector_NetQuantize Target, FVector_NetQuantizeNormal Normal, bool bHit);

	UPROPERTY(Replicated) FPlayerLightMagicCastState CastState;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> OriginComponent;
	UPROPERTY(Transient) TObjectPtr<USpotLightComponent> LegacySpotLight;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ChargeParticles;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> TipGlow;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ImpactGlow;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> ChargeLight;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> ImpactLight;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> TravelGlow;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> TravelLight;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> ParticleLights;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ParticleInstance;

	FVector BeamStart = FVector::ZeroVector;
	FVector BeamEnd = FVector::ZeroVector;
	FVector BeamTarget = FVector::ZeroVector;
	bool bLocalCasting = false;
	bool bGameplayOutput = false;
	float LocalStartTime = 0.f;
	float NextAimSendTime = 0.f;
	uint16 LocalCastId = 0;
};
