#include "PlayerLightMagicVFXComponent.h"

#include "../MSAPlayerState.h"
#include "../Puzzle/FinalPuzzleInteractionComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float MagicRange = 1000.f;
	constexpr float AimSendInterval = .05f;
	constexpr float PlaneSize = 100.f;
	const FName ParticleTag(TEXT("PlayerLightMagicChargeParticles"));
	const FName TipTag(TEXT("PlayerLightMagicTipGlow"));
	const FName ImpactTag(TEXT("PlayerLightMagicImpactGlow"));
	const FName TravelTag(TEXT("PlayerLightMagicTravelGlow"));
	const FName ParticleLightTag(TEXT("PlayerLightMagicParticleLight"));

	void ConfigureVisual(UStaticMeshComponent* Visual)
	{
		Visual->SetMobility(EComponentMobility::Movable);
		Visual->SetAbsolute(true, true, true);
		Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Visual->SetGenerateOverlapEvents(false);
		Visual->SetCanEverAffectNavigation(false);
		Visual->SetCastShadow(false);
		Visual->SetRenderInDepthPass(false);
		Visual->SetReceivesDecals(false);
		Visual->SetVisibleInRayTracing(false);
		Visual->SetHiddenInSceneCapture(true);
		Visual->bVisibleInReflectionCaptures = false;
		Visual->bVisibleInRealTimeSkyCaptures = false;
		Visual->SetAffectDynamicIndirectLighting(false);
		Visual->SetAffectDistanceFieldLighting(false);
		Visual->SetVisibility(false);
	}
}

UPlayerLightMagicVFXComponent::UPlayerLightMagicVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetIsReplicatedByDefault(true);
	BeamWidth = 10.f;
	LightColor = FLinearColor(1.f, .92f, .74f);
	OutletIntensity = 2.5f;
	PathIntensity = 1.2f;
	bCastPathShadows = false;
}

void UPlayerLightMagicVFXComponent::BeginPlay()
{
	if (BeamMaterial)
	{
		UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(BeamMaterial, this);
		Instance->SetVectorParameterValue(TEXT("BeamColor"), LightColor);
		Instance->SetScalarParameterValue(TEXT("FlowSpeed"), BeamFlowSpeed);
		Instance->SetScalarParameterValue(TEXT("FlowStrength"), BeamFlowStrength);
		BeamMaterial = Instance;
	}
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	TInlineComponentArray<USceneComponent*> Components(Owner);
	for (USceneComponent* Component : Components)
	{
		if (Component->GetFName() == TEXT("LightOrigin"))
		{
			OriginComponent = Component;
		}
		if (Component->GetFName() == TEXT("LightMagicSpotLight"))
		{
			LegacySpotLight = Cast<USpotLightComponent>(Component);
		}
	}
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (!ParticleMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerLightMagicVFX: set ParticleMaterial on the component BP."));
		return;
	}
	ParticleInstance = UMaterialInstanceDynamic::Create(ParticleMaterial, this);
	ParticleInstance->SetVectorParameterValue(TEXT("GlowColor"), LightColor);
	static UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	ChargeParticles = NewObject<UInstancedStaticMeshComponent>(Owner, TEXT("PlayerLightMagicChargeParticles"), RF_Transient);
	ChargeParticles->SetupAttachment(Owner->GetRootComponent());
	ConfigureVisual(ChargeParticles);
	ChargeParticles->ComponentTags.Add(ParticleTag);
	ChargeParticles->SetStaticMesh(Plane);
	ChargeParticles->SetMaterial(0, ParticleInstance);
	ChargeParticles->NumCustomDataFloats = 1;
	ChargeParticles->RegisterComponent();
	for (int32 Index = 0; Index < FMath::Clamp(ParticleCount, 4, 96); ++Index)
	{
		ChargeParticles->AddInstance(FTransform::Identity);
	}
	TipGlow = CreateSprite(TipTag);
	ImpactGlow = CreateSprite(ImpactTag);
	TravelGlow = CreateSprite(TravelTag);
	ChargeLight = CreateLight(TEXT("PlayerLightMagicChargeLight"), 90.f);
	ImpactLight = CreateLight(TEXT("PlayerLightMagicImpactLight"), 110.f);
	TravelLight = CreateLight(TEXT("PlayerLightMagicTravelLight"), 140.f);
	TravelLight->SetIndirectLightingIntensity(1.f);
	for (int32 Index = 0; Index < FMath::Clamp(ParticleLightCount, 0, 8); ++Index)
	{
		const FName Name(*FString::Printf(TEXT("PlayerLightMagicParticleLight_%d"), Index));
		UPointLightComponent* Light = CreateLight(Name, ParticleLightRadius);
		Light->ComponentTags.Add(ParticleLightTag);
		Light->SetSourceRadius(3.f);
		Light->SetIndirectLightingIntensity(ParticleIndirectLightingIntensity);
		ParticleLights.Add(Light);
	}
}

UStaticMeshComponent* UPlayerLightMagicVFXComponent::CreateSprite(FName Name)
{
	UStaticMeshComponent* Sprite = NewObject<UStaticMeshComponent>(GetOwner(), Name, RF_Transient);
	Sprite->SetupAttachment(GetOwner()->GetRootComponent());
	ConfigureVisual(Sprite);
	Sprite->ComponentTags.Add(Name);
	Sprite->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
	Sprite->SetMaterial(0, ParticleInstance);
	Sprite->RegisterComponent();
	return Sprite;
}

UPointLightComponent* UPlayerLightMagicVFXComponent::CreateLight(FName Name, float Radius)
{
	UPointLightComponent* Light = NewObject<UPointLightComponent>(GetOwner(), Name, RF_Transient);
	Light->SetupAttachment(GetOwner()->GetRootComponent());
	Light->SetAbsolute(true, true, true);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetLightColor(LightColor);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetAttenuationRadius(Radius);
	Light->SetLightingChannels(true, true, false);
	Light->SetIntensity(0.f);
	Light->SetVisibility(false);
	Light->SetCastShadows(false);
	Light->SetCastVolumetricShadow(false);
	Light->SetSpecularScale(0.f);
	Light->SetAffectReflection(false);
	Light->SetAffectTranslucentLighting(false);
	Light->SetIndirectLightingIntensity(.25f);
	Light->SetVolumetricScatteringIntensity(.2f);
	Light->ComponentTags.Add(Name);
	Light->RegisterComponent();
	return Light;
}

bool UPlayerLightMagicVFXComponent::IsLocalCaster() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn && Pawn->IsLocallyControlled();
}

float UPlayerLightMagicVFXComponent::ClockTime() const
{
	if (const AGameStateBase* State = GetWorld() ? GetWorld()->GetGameState() : nullptr)
	{
		return State->GetServerWorldTimeSeconds();
	}
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

bool UPlayerLightMagicVFXComponent::IsCasting() const
{
	return IsActive() && (IsLocalCaster() ? bLocalCasting : CastState.bCasting);
}

float UPlayerLightMagicVFXComponent::Elapsed() const
{
	return FMath::Max(0.f, ClockTime() - (IsLocalCaster() ? LocalStartTime : CastState.StartTime));
}

float UPlayerLightMagicVFXComponent::GetChargeProgress() const
{
	return IsCasting() ? FMath::Clamp(Elapsed() / FMath::Max(.05f, ChargeDuration), 0.f, 1.f) : 0.f;
}

bool UPlayerLightMagicVFXComponent::IsBeamActive() const
{
	return IsCasting() && GetChargeProgress() >= 1.f && GetBeamTravelProgress() >= 1.f;
}

float UPlayerLightMagicVFXComponent::GetBeamTravelProgress() const
{
	if (!IsCasting() || GetChargeProgress() < 1.f)
	{
		return 0.f;
	}
	const double Distance = FVector::Distance(BeamStart, BeamTarget);
	const double Travel = FMath::Max(0.f, Elapsed() - ChargeDuration) * FMath::Max(100.f, BeamTravelSpeed);
	return Distance <= .1 ? 1.f : static_cast<float>(FMath::Clamp(Travel / Distance, 0.0, 1.0));
}

void UPlayerLightMagicVFXComponent::BeginCast()
{
	if (!IsActive() || !IsLocalCaster() || bLocalCasting)
	{
		return;
	}
	bLocalCasting = true;
	LocalStartTime = ClockTime();
	NextAimSendTime = 0.f;
	++LocalCastId;
	if (LegacySpotLight)
	{
		LegacySpotLight->SetVisibility(false);
	}
	FVector Origin, Target, Normal;
	bool bHit = false;
	UpdateAim(Origin, Target, Normal, bHit);
	BeamStart = Origin;
	BeamTarget = Target;
	BeamEnd = Origin;
	ServerBeginCast(LocalCastId, Origin, Target, Normal, bHit);
}

void UPlayerLightMagicVFXComponent::EndCast()
{
	const bool bWasCasting = bLocalCasting;
	bLocalCasting = false;
	SetGameplayOutput(false);
	HideEffects();
	if (bWasCasting && GetOwner())
	{
		if (GetOwner()->HasAuthority())
		{
			ApplyServerState(LocalCastId, false);
		}
		else
		{
			ServerEndCast(LocalCastId);
		}
	}
}

void UPlayerLightMagicVFXComponent::SetGameplayOutput(bool bEnabled)
{
	if (LegacySpotLight)
	{
		LegacySpotLight->SetVisibility(bEnabled);
	}
	if (IsLocalCaster() && bGameplayOutput != bEnabled)
	{
		if (UFinalPuzzleInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UFinalPuzzleInteractionComponent>())
		{
			Interaction->SetLightInput(bEnabled);
		}
		bGameplayOutput = bEnabled;
	}
}

FVector UPlayerLightMagicVFXComponent::WandTip() const
{
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(GetOwner());
	USkeletalMeshComponent* WandMesh = nullptr;
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (Mesh->GetSkeletalMeshAsset() && Mesh->DoesSocketExist(TipBone))
		{
			WandMesh = Mesh;
			if (Mesh->GetName().StartsWith(TEXT("FPSArms")))
			{
				break;
			}
		}
	}
	if (WandMesh)
	{
		const FVector* MeshOffset = MeshTipOffsets.Find(TSoftObjectPtr<USkeletalMesh>(WandMesh->GetSkeletalMeshAsset()));
		return WandMesh->GetSocketTransform(TipBone).TransformPosition(MeshOffset ? *MeshOffset : TipOffset);
	}
	return OriginComponent ? OriginComponent->GetComponentLocation() : GetOwner()->GetActorLocation();
}

void UPlayerLightMagicVFXComponent::UpdateAim(FVector& Origin, FVector& Target, FVector& Normal, bool& bHit)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	Origin = WandTip();
	const FRotator AimRotation = Pawn->GetBaseAimRotation();
	if (OriginComponent)
	{
		OriginComponent->SetWorldLocationAndRotation(Origin, AimRotation);
	}
	const AMSAPlayerState* State = Pawn->GetPlayerState<AMSAPlayerState>();
	const UCameraComponent* Camera = Pawn->FindComponentByClass<UCameraComponent>();
	const bool bCameraTrace = State && State->GetPlayerWorld() == EPlayerWorld::Mirror && Camera;
	const FVector Start = bCameraTrace ? Camera->GetComponentLocation() : Origin;
	Target = Start + AimRotation.Vector() * MagicRange;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerLightMagicVisual), false, Pawn);
	FHitResult Hit;
	bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, Target, ECC_Visibility, Params);
	Normal = bHit ? Hit.ImpactNormal : FVector::ZeroVector;
	if (bHit)
	{
		Target = Hit.ImpactPoint;
	}
}

bool UPlayerLightMagicVFXComponent::ValidateAim(const FVector& Origin, const FVector& Target) const
{
	return !Origin.ContainsNaN() && !Target.ContainsNaN() && GetOwner() &&
		FVector::DistSquared(Origin, GetOwner()->GetActorLocation()) <= FMath::Square(350.f) &&
		FVector::DistSquared(Origin, Target) <= FMath::Square(MagicRange + 350.f);
}

void UPlayerLightMagicVFXComponent::ApplyServerState(uint16 CastId, bool bCasting)
{
	CastState.CastId = CastId;
	CastState.bCasting = bCasting;
	if (bCasting)
	{
		CastState.StartTime = ClockTime();
	}
	GetOwner()->ForceNetUpdate();
}

void UPlayerLightMagicVFXComponent::ServerBeginCast_Implementation(uint16 CastId, FVector_NetQuantize Origin,
	FVector_NetQuantize Target, FVector_NetQuantizeNormal Normal, bool bHit)
{
	if (ValidateAim(Origin, Target))
	{
		ApplyServerState(CastId, true);
		CastState.Origin = Origin;
		CastState.Target = Target;
		CastState.HitNormal = Normal;
		CastState.bHit = bHit;
	}
}

void UPlayerLightMagicVFXComponent::ServerEndCast_Implementation(uint16 CastId)
{
	if (CastState.CastId == CastId)
	{
		ApplyServerState(CastId, false);
	}
}

void UPlayerLightMagicVFXComponent::ServerUpdateAim_Implementation(uint16 CastId, FVector_NetQuantize Origin,
	FVector_NetQuantize Target, FVector_NetQuantizeNormal Normal, bool bHit)
{
	if (CastState.bCasting && CastState.CastId == CastId && ValidateAim(Origin, Target))
	{
		CastState.Origin = Origin;
		CastState.Target = Target;
		CastState.HitNormal = Normal;
		CastState.bHit = bHit;
		GetOwner()->ForceNetUpdate();
	}
}

void UPlayerLightMagicVFXComponent::SetSprite(UStaticMeshComponent* Sprite, const FVector& Position,
	float Size, bool bVisible) const
{
	if (!Sprite)
	{
		return;
	}
	Sprite->SetVisibility(bVisible);
	if (!bVisible)
	{
		return;
	}
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	const FVector Camera = Viewer && Viewer->PlayerCameraManager ? Viewer->PlayerCameraManager->GetCameraLocation()
		: Position - GetOwner()->GetActorForwardVector() * 100.f;
	const FQuat Facing = FRotationMatrix::MakeFromZ(Camera - Position).ToQuat();
	Sprite->SetWorldTransform(FTransform(Facing, Position, FVector(Size / PlaneSize)));
}

void UPlayerLightMagicVFXComponent::UpdateParticles(const FVector& Origin, float Time, float Progress)
{
	if (!ChargeParticles)
	{
		return;
	}
	const bool bFiring = Progress >= 1.f;
	const FVector Forward = Cast<APawn>(GetOwner())->GetBaseAimRotation().Vector();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal(SMALL_NUMBER, FVector::RightVector);
	const FVector Up = FVector::CrossProduct(Forward, Side).GetSafeNormal();
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	const FVector Camera = Viewer && Viewer->PlayerCameraManager ? Viewer->PlayerCameraManager->GetCameraLocation()
		: Origin - Forward * 100.f;
	const FQuat Facing = FRotationMatrix::MakeFromZ(Camera - Origin).ToQuat();
	const int32 Count = ChargeParticles->GetInstanceCount();
	TArray<FVector, TInlineAllocator<96>> Positions;
	TArray<float, TInlineAllocator<96>> Brightness;
	Positions.Reserve(Count);
	Brightness.Reserve(Count);
	ChargeParticles->SetVisibility(true);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Seed = FMath::Frac(Index * .618033989f);
		const float Delay = .42f * Seed;
		const float Travel = FMath::Clamp((Progress - Delay) / (1.f - Delay), 0.f, 1.f);
		const float Radius = bFiring ? 5.f + 3.f * FMath::Sin(Time * 3.f + Index)
			: ChargeRadius * (.55f + .45f * Seed) * FMath::Pow(1.f - Travel, 1.3f);
		const float Angle = Index * 2.39996323f + Time * (bFiring ? 1.5f : 7.f);
		const FVector Offset = (Side * FMath::Cos(Angle) + Up * FMath::Sin(Angle) +
			Forward * FMath::Sin(Index * 1.7f + Time * 4.f) * .55f) * Radius;
		const float Fade = bFiring ? (Index < 8 ? .28f : 0.f) : FMath::Sin(PI * Travel) * .85f;
		const float Size = (bFiring ? .8f : 1.0f + Seed * .7f) / PlaneSize;
		ChargeParticles->UpdateInstanceTransform(Index, FTransform(Facing, Origin + Offset, FVector(Size)), true, false, true);
		ChargeParticles->SetCustomDataValue(Index, 0, Fade, false);
		Positions.Add(Origin + Offset);
		Brightness.Add(Fade);
	}
	ChargeParticles->MarkRenderStateDirty();
	const int32 LitCount = bFiring ? FMath::Min(8, Count) : Count;
	for (int32 Index = 0; Index < ParticleLights.Num(); ++Index)
	{
		const int32 Sample = FMath::Clamp(static_cast<int32>((Index + .5f) * LitCount / ParticleLights.Num()), 0, Count - 1);
		UPointLightComponent* Light = ParticleLights[Index];
		Light->SetWorldLocation(Positions[Sample]);
		Light->SetIntensity(ParticleLightIntensity * Brightness[Sample]);
		Light->SetVisibility(Brightness[Sample] > .01f && ParticleLightIntensity > 0.f);
	}
}

void UPlayerLightMagicVFXComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !IsCasting())
	{
		SetGameplayOutput(false);
		HideEffects();
		return;
	}
	FVector Origin, Target, Normal;
	bool bHit = false;
	if (IsLocalCaster())
	{
		UpdateAim(Origin, Target, Normal, bHit);
		if (ClockTime() >= NextAimSendTime)
		{
			NextAimSendTime = ClockTime() + AimSendInterval;
			if (GetOwner()->HasAuthority())
			{
				CastState.Origin = Origin;
				CastState.Target = Target;
				CastState.HitNormal = Normal;
				CastState.bHit = bHit;
				GetOwner()->ForceNetUpdate();
			}
			else
			{
				ServerUpdateAim(LocalCastId, Origin, Target, Normal, bHit);
			}
		}
	}
	else
	{
		Origin = CastState.Origin;
		Target = CastState.Target;
		Normal = CastState.HitNormal;
		bHit = CastState.bHit;
		if (OriginComponent)
		{
			OriginComponent->SetWorldLocationAndRotation(Origin, (Target - Origin).Rotation());
		}
	}
	BeamStart = Origin;
	BeamTarget = Target;
	const float Progress = GetChargeProgress();
	const bool bFiring = Progress >= 1.f;
	const bool bArrived = IsBeamActive();
	BeamEnd = FMath::Lerp(Origin, Target, GetBeamTravelProgress());
	SetGameplayOutput(bArrived);
	const FVector Points[] = {Origin, BeamEnd};
	SetBeamPath(bFiring ? MakeArrayView(Points) : TConstArrayView<FVector>());
	UpdateParticles(Origin, Elapsed(), Progress);
	const float Pulse = bFiring ? 1.f + .08f * FMath::Sin(Elapsed() * 13.f) : .35f + .65f * Progress;
	SetSprite(TipGlow, Origin, 8.f * Pulse, true);
	SetSprite(ImpactGlow, Target + Normal * 1.2f, 10.f, bArrived && bHit);
	SetSprite(TravelGlow, BeamEnd, 12.f, bFiring && !bArrived);
	if (TravelLight)
	{
		TravelLight->SetWorldLocation(BeamEnd);
		TravelLight->SetIntensity(3.f);
		TravelLight->SetVisibility(bFiring && !bArrived);
	}
	if (ChargeLight)
	{
		ChargeLight->SetWorldLocation(Origin);
		ChargeLight->SetIntensity(OutletIntensity * Pulse);
		ChargeLight->SetVisibility(true);
	}
	if (ImpactLight)
	{
		ImpactLight->SetWorldLocation(Target + Normal * 5.f);
		ImpactLight->SetIntensity(1.5f);
		ImpactLight->SetVisibility(bArrived && bHit);
	}
}

void UPlayerLightMagicVFXComponent::HideEffects()
{
	SetBeamPath({});
	for (USceneComponent* Visual : {static_cast<USceneComponent*>(ChargeParticles.Get()),
		static_cast<USceneComponent*>(TipGlow.Get()), static_cast<USceneComponent*>(ImpactGlow.Get()),
		static_cast<USceneComponent*>(TravelGlow.Get()), static_cast<USceneComponent*>(TravelLight.Get()),
		static_cast<USceneComponent*>(ChargeLight.Get()), static_cast<USceneComponent*>(ImpactLight.Get())})
	{
		if (IsValid(Visual))
		{
			Visual->SetVisibility(false);
		}
	}
	for (UPointLightComponent* Light : ParticleLights)
	{
		Light->SetVisibility(false);
	}
}

void UPlayerLightMagicVFXComponent::DestroyEffects()
{
	for (UActorComponent* Visual : {static_cast<UActorComponent*>(ChargeParticles.Get()),
		static_cast<UActorComponent*>(TipGlow.Get()), static_cast<UActorComponent*>(ImpactGlow.Get()),
		static_cast<UActorComponent*>(TravelGlow.Get()), static_cast<UActorComponent*>(TravelLight.Get()),
		static_cast<UActorComponent*>(ChargeLight.Get()), static_cast<UActorComponent*>(ImpactLight.Get())})
	{
		if (IsValid(Visual))
		{
			Visual->DestroyComponent();
		}
	}
	for (UPointLightComponent* Light : ParticleLights)
	{
		Light->DestroyComponent();
	}
	ParticleLights.Reset();
	ChargeParticles = nullptr;
	TipGlow = nullptr;
	ImpactGlow = nullptr;
	ChargeLight = nullptr;
	ImpactLight = nullptr;
	TravelGlow = nullptr;
	TravelLight = nullptr;
}

void UPlayerLightMagicVFXComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndCast();
	DestroyEffects();
	Super::EndPlay(EndPlayReason);
}

void UPlayerLightMagicVFXComponent::Deactivate()
{
	EndCast();
	Super::Deactivate();
}

void UPlayerLightMagicVFXComponent::OnUnregister()
{
	EndCast();
	Super::OnUnregister();
}

void UPlayerLightMagicVFXComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPlayerLightMagicVFXComponent, CastState);
}
