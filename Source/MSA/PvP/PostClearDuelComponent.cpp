#include "PostClearDuelComponent.h"

#include "../Player/ArukielCharacter.h"
#include "../Player/PlayerLightMagicVFXComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Math/RotationMatrix.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogPostClearDuel, Log, All);

namespace
{
	constexpr float BeamRange = 1000.f;
	constexpr float BeamTickInterval = .10f;
	constexpr float BeamCharge = .55f;
	constexpr float BeamTravelSpeed = 3200.f;
	constexpr float BeamDamagePerSecond = 22.f;
	constexpr float MeleeRange = 225.f;
	constexpr float MeleeVerticalRange = 100.f;
	constexpr float MeleeAimDot = .57f;
	constexpr float MeleeWindup = .54f;
	constexpr float MeleeCooldown = .95f;
	constexpr float MeleeDamage = 34.f;
	constexpr float MeleeRecovery = .73f;
	constexpr float SwingAudioDelay = .30f;
	const FName RightHand(TEXT("RightHand"));
	const FName PinkBody(TEXT("SK_pink_chibi_texture_cleaned"));
	const FName BodyMeleeSlot(TEXT("DefaultSlot"));
	const FName PuzzleChargeAudioName(TEXT("MagicChargeAudio"));
	const FName PuzzleBeamAudioName(TEXT("MagicbeamAudio"));
	const FName CombatAudioTag(TEXT("DuelCombatAudio"));

	double ServerClock(const UWorld& World)
	{
		const AGameStateBase* GameState = World.GetGameState();
		return GameState ? GameState->GetServerWorldTimeSeconds() : World.GetTimeSeconds();
	}

	UAudioComponent* PlayCombatCue(AArukielCharacter& Owner, USoundBase* Cue, USceneComponent* Parent,
		const FVector& Location, bool bSpatial, float Volume, float StartTime)
	{
		if (!Cue || Owner.GetNetMode() == NM_DedicatedServer || StartTime >= Cue->GetDuration())
		{
			return nullptr;
		}

		UAudioComponent* Audio = NewObject<UAudioComponent>(&Owner);
		Audio->ComponentTags.Add(CombatAudioTag);
		Audio->bAutoActivate = false;
		Audio->bAutoDestroy = true;
		Audio->bAllowSpatialization = bSpatial;
		if (bSpatial)
		{
			FSoundAttenuationSettings Attenuation;
			Attenuation.bAttenuate = true;
			Attenuation.bSpatialize = true;
			Attenuation.AttenuationShapeExtents = FVector(150.f, 0.f, 0.f);
			Attenuation.FalloffDistance = 1150.f;
			Audio->AdjustAttenuation(Attenuation);
		}
		if (Parent)
		{
			Audio->SetupAttachment(Parent);
		}
		else
		{
			Audio->SetWorldLocation(Location);
		}
		Audio->SetSound(Cue);
		Audio->SetVolumeMultiplier(Volume);
		Audio->RegisterComponent();
		Audio->Play(StartTime);
		if (!Audio->IsPlaying())
		{
			Audio->DestroyComponent();
			return nullptr;
		}
		return Audio;
	}

	void FadeCombatCue(TWeakObjectPtr<UAudioComponent>& Cue)
	{
		if (UAudioComponent* Playing = Cue.Get())
		{
			Playing->FadeOut(.08f, 0.f);
		}
		Cue.Reset();
	}

	FVector AimOrigin(const AArukielCharacter& Pawn)
	{
		const UCameraComponent* Camera = Pawn.FindComponentByClass<UCameraComponent>();
		return Camera ? Camera->GetComponentLocation() : Pawn.GetPawnViewLocation();
	}

	bool IsLivePhase(EPostClearDuelPhase Phase)
	{
		return Phase == EPostClearDuelPhase::Countdown || Phase == EPostClearDuelPhase::Active;
	}
}

UPostClearDuelComponent::UPostClearDuelComponent()
{
	SetIsReplicatedByDefault(true);
	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> Blue(
		TEXT("/Game/Player/FPSArms/Blue/AS_Blue_FPS_SmashMagic.AS_Blue_FPS_SmashMagic"));
	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> Pink(
		TEXT("/Game/Player/FPSArms/Pink/AS_Pink_FPS_SmashMagic.AS_Pink_FPS_SmashMagic"));
	BlueMelee = Blue.Get();
	PinkMelee = Pink.Get();
	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> Body(
		TEXT("/Game/Player/Duel/AS_Duel_FullBody_Smash.AS_Duel_FullBody_Smash"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> BlueWand(
		TEXT("/Game/Player/Duel/SM_Blue_DuelWand.SM_Blue_DuelWand"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> PinkWand(
		TEXT("/Game/Player/Duel/SM_Pink_DuelWand.SM_Pink_DuelWand"));
	BodyMelee = Body.Get();
	BlueBodyWand = BlueWand.Get();
	PinkBodyWand = PinkWand.Get();
	static ConstructorHelpers::FObjectFinderOptional<USoundBase> Swing(
		TEXT("/Game/Player/Duel/Audio/SW_Duel_PhysicalSwing.SW_Duel_PhysicalSwing"));
	static ConstructorHelpers::FObjectFinderOptional<USoundBase> Impact(
		TEXT("/Game/Player/Duel/Audio/SW_Duel_PhysicalHit.SW_Duel_PhysicalHit"));
	static ConstructorHelpers::FObjectFinderOptional<USoundBase> Charge(
		TEXT("/Game/Player/Duel/Audio/SW_Duel_LightCharge.SW_Duel_LightCharge"));
	static ConstructorHelpers::FObjectFinderOptional<USoundBase> Release(
		TEXT("/Game/Player/Duel/Audio/SW_Duel_LightRelease.SW_Duel_LightRelease"));
	static ConstructorHelpers::FObjectFinderOptional<USoundBase> Sustain(
		TEXT("/Game/Player/Duel/Audio/SW_Duel_LightSustain.SW_Duel_LightSustain"));
	SwingCue = Swing.Get();
	ImpactCue = Impact.Get();
	ChargeCue = Charge.Get();
	ReleaseCue = Release.Get();
	SustainCue = Sustain.Get();
}

void UPostClearDuelComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UPostClearDuelComponent, State);
}

AArukielCharacter* UPostClearDuelComponent::Wizard() const
{
	return Cast<AArukielCharacter>(GetOwner());
}

AArukielCharacter* UPostClearDuelComponent::GetRival() const
{
	return IsValid(State.Rival) ? State.Rival.Get() : nullptr;
}

UPostClearDuelComponent* UPostClearDuelComponent::RivalDuel() const
{
	const AArukielCharacter* Rival = GetRival();
	return Rival ? Rival->FindComponentByClass<UPostClearDuelComponent>() : nullptr;
}

bool UPostClearDuelComponent::PrepareDuel(AArukielCharacter* Rival, float CountdownEndServerTime)
{
	AArukielCharacter* Pawn = Wizard();
	if (!Pawn || !Pawn->HasAuthority() || IsDuelMode() || !IsValid(Rival) || Rival == Pawn ||
		Rival->GetWorld() != GetWorld() || !Rival->FindComponentByClass<UPostClearDuelComponent>())
	{
		return false;
	}
	State.Rival = Rival;
	State.CountdownEndServerTime = CountdownEndServerTime;
	State.Health = MaxHealth;
	State.Phase = EPostClearDuelPhase::Countdown;
	OnRep_DuelState();
	Pawn->ForceNetUpdate();
	return true;
}

void UPostClearDuelComponent::StartDuel()
{
	AArukielCharacter* Pawn = Wizard();
	const UPostClearDuelComponent* Rival = RivalDuel();
	if (!Pawn || !Pawn->HasAuthority() || State.Phase != EPostClearDuelPhase::Countdown ||
		!Rival || Rival->GetRival() != Pawn || !IsLivePhase(Rival->GetPhase()))
	{
		return;
	}
	State.Phase = EPostClearDuelPhase::Active;
	OnRep_DuelState();
	Pawn->ForceNetUpdate();
	UE_LOG(LogPostClearDuel, Log, TEXT("DUEL_ACTIVE %s HP=%.0f"), *GetNameSafe(Pawn), State.Health);
}

void UPostClearDuelComponent::CancelDuel()
{
	if (GetOwner() && GetOwner()->HasAuthority() && IsLivePhase(State.Phase))
	{
		FinishDuel(EPostClearDuelPhase::Cancelled);
	}
}

void UPostClearDuelComponent::FinishDuel(EPostClearDuelPhase Result)
{
	ClearServerAttacks();
	State.Phase = Result;
	OnRep_DuelState();
	GetOwner()->ForceNetUpdate();
	UE_LOG(LogPostClearDuel, Log, TEXT("DUEL_RESULT %s Phase=%d HP=%.1f"), *GetNameSafe(GetOwner()),
		static_cast<int32>(Result), State.Health);
}

void UPostClearDuelComponent::OnRep_DuelState()
{
	UpdateCapsuleVisibilityResponse();
	UpdateThirdPersonWand();
	UpdatePuzzleAudio();
	if (!IsDuelActive())
	{
		StopLocalBeam();
		RestoreMeleeAnimation();
		StopBodyMelee();
		StopBeamAudio();
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(SwingAudioTimer);
		}
	}
}

void UPostClearDuelComponent::UpdateCapsuleVisibilityResponse()
{
	AArukielCharacter* Pawn = Wizard();
	UCapsuleComponent* Capsule = Pawn ? Pawn->GetCapsuleComponent() : nullptr;
	if (!Capsule)
	{
		return;
	}
	if (IsLivePhase(State.Phase) && !bVisibilityOverridden)
	{
		PreviousVisibilityResponse = Capsule->GetCollisionResponseToChannel(ECC_Visibility);
		Capsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		bVisibilityOverridden = true;
	}
	else if (!IsLivePhase(State.Phase) && bVisibilityOverridden)
	{
		Capsule->SetCollisionResponseToChannel(ECC_Visibility, PreviousVisibilityResponse);
		bVisibilityOverridden = false;
	}
}

bool UPostClearDuelComponent::CanAttack() const
{
	const AArukielCharacter* Pawn = Wizard();
	const AArukielCharacter* Rival = GetRival();
	const UPostClearDuelComponent* Opponent = RivalDuel();
	return IsDuelActive() && Pawn && Pawn->GetController() && Rival && Rival->GetController() &&
		Opponent && Opponent->IsDuelActive() && Opponent->GetRival() == Pawn;
}

void UPostClearDuelComponent::SetBeamHeld(bool bHeld)
{
	AArukielCharacter* Pawn = Wizard();
	if (!Pawn || !Pawn->IsLocallyControlled())
	{
		return;
	}
	if (!bHeld)
	{
		if (bLocalBeamHeld)
		{
			ServerSetBeamHeld(false);
			StopLocalBeam();
		}
		return;
	}
	if (!IsDuelActive() || bLocalBeamHeld || SwingingArms.IsValid())
	{
		return;
	}
	bLocalBeamHeld = true;
	Pawn->OnLightMagicAnimationStarted();
	if (UPlayerLightMagicVFXComponent* Magic = Pawn->FindComponentByClass<UPlayerLightMagicVFXComponent>())
	{
		Magic->BeginCast();
	}
	ServerSetBeamHeld(true);
}

void UPostClearDuelComponent::StopLocalBeam()
{
	AArukielCharacter* Pawn = Wizard();
	if (!Pawn || !bLocalBeamHeld)
	{
		return;
	}
	bLocalBeamHeld = false;
	StopBeamAudio();
	if (UPlayerLightMagicVFXComponent* Magic = Pawn->FindComponentByClass<UPlayerLightMagicVFXComponent>())
	{
		Magic->EndCast();
	}
	if (Pawn->IsLocallyControlled())
	{
		Pawn->OnLightMagicAnimationStopped();
	}
}

void UPostClearDuelComponent::ServerSetBeamHeld_Implementation(bool bHeld)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	if (!bHeld)
	{
		EndServerBeam();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (!CanAttack() || Now < NextBeamAt)
	{
		ClientStopBeam();
		return;
	}
	if (!bServerBeamHeld)
	{
		bServerBeamHeld = true;
		BeamStartedAt = Now;
		GetWorld()->GetTimerManager().SetTimer(BeamTimer, this, &UPostClearDuelComponent::TickBeamDamage,
			BeamTickInterval, true, BeamCharge);
		MulticastSetBeamAudio(true, ServerClock(*GetWorld()));
	}
}

void UPostClearDuelComponent::ClientStopBeam_Implementation()
{
	StopLocalBeam();
}

void UPostClearDuelComponent::TickBeamDamage()
{
	if (!bServerBeamHeld || !CanAttack())
	{
		ClearServerAttacks();
		ClientStopBeam();
		return;
	}
	AArukielCharacter& Pawn = *Wizard();
	const FVector Start = AimOrigin(Pawn);
	const FVector End = Start + Pawn.GetBaseAimRotation().Vector() * BeamRange;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PostClearDuelBeam), false, &Pawn);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query) || Hit.GetActor() != GetRival())
	{
		return;
	}
	// Damage starts when the charged light has had time to reach the contact point.
	if (GetWorld()->GetTimeSeconds() - BeamStartedAt >= BeamCharge + Hit.Distance / BeamTravelSpeed)
	{
		RivalDuel()->ReceiveDuelDamage(Pawn, BeamDamagePerSecond * BeamTickInterval);
	}
}

void UPostClearDuelComponent::TryMelee()
{
	const AArukielCharacter* Pawn = Wizard();
	if (IsDuelActive() && Pawn && Pawn->IsLocallyControlled() && !bLocalBeamHeld && !SwingingArms.IsValid())
	{
		ServerTryMelee();
	}
}

void UPostClearDuelComponent::ServerTryMelee_Implementation()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (!CanAttack() || bServerBeamHeld || Now < NextMeleeAt)
	{
		return;
	}
	NextMeleeAt = Now + MeleeCooldown;
	NextBeamAt = Now + MeleeRecovery;
	ClientPlayMelee();
	MulticastPlayBodyMelee(ServerClock(*GetWorld()));
	GetWorld()->GetTimerManager().SetTimer(MeleeTimer, this, &UPostClearDuelComponent::ResolveMelee, MeleeWindup, false);
}

void UPostClearDuelComponent::ResolveMelee()
{
	if (!CanAttack())
	{
		return;
	}
	AArukielCharacter& Pawn = *Wizard();
	const FVector Delta = GetRival()->GetActorLocation() - Pawn.GetActorLocation();
	const FVector Facing = Pawn.GetBaseAimRotation().Vector().GetSafeNormal2D();
	if (Delta.SizeSquared2D() > FMath::Square(MeleeRange) || FMath::Abs(Delta.Z) > MeleeVerticalRange ||
		FVector::DotProduct(Delta.GetSafeNormal2D(), Facing) < MeleeAimDot)
	{
		return;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PostClearDuelMelee), false, &Pawn);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, AimOrigin(Pawn), GetRival()->GetActorLocation(), ECC_Visibility, Query) &&
		Hit.GetActor() == GetRival())
	{
		MulticastPlayMeleeImpact(Hit.ImpactPoint);
		UE_LOG(LogPostClearDuel, Log, TEXT("DUEL_MELEE_HIT %s -> %s"), *Pawn.GetName(), *GetNameSafe(GetRival()));
		RivalDuel()->ReceiveDuelDamage(Pawn, MeleeDamage);
	}
}

void UPostClearDuelComponent::ReceiveDuelDamage(AArukielCharacter& Attacker, float Amount)
{
	if (!GetOwner()->HasAuthority() || !IsDuelActive() || GetRival() != &Attacker)
	{
		return;
	}
	State.Health = FMath::Max(0.f, State.Health - Amount);
	GetOwner()->ForceNetUpdate();
	if (State.Health <= 0.f)
	{
		UPostClearDuelComponent* Winner = RivalDuel();
		FinishDuel(EPostClearDuelPhase::Defeat);
		if (Winner && Winner->IsDuelActive())
		{
			Winner->FinishDuel(EPostClearDuelPhase::Victory);
		}
	}
}

void UPostClearDuelComponent::ClientPlayMelee_Implementation()
{
	if (IsDuelActive())
	{
		PlayMeleeAnimation();
	}
}

void UPostClearDuelComponent::MulticastPlayBodyMelee_Implementation(double StartServerTime)
{
	AArukielCharacter* Pawn = Wizard();
	if (!Pawn || GetNetMode() == NM_DedicatedServer || !IsDuelActive())
	{
		return;
	}

	const float Elapsed = static_cast<float>(FMath::Max(0., ServerClock(*GetWorld()) - StartServerTime));
	if (Elapsed < SwingAudioDelay)
	{
		GetWorld()->GetTimerManager().SetTimer(SwingAudioTimer,
			FTimerDelegate::CreateUObject(this, &UPostClearDuelComponent::PlaySwingAudio, 0.f), SwingAudioDelay - Elapsed, false);
	}
	else
	{
		PlaySwingAudio(Elapsed - SwingAudioDelay);
	}
	if (Pawn->IsLocallyControlled() || !BodyMelee)
	{
		return;
	}

	UAnimInstance* BodyAnim = Pawn->GetMesh()->GetAnimInstance();
	if (BodyAnim && Elapsed < BodyMelee->GetPlayLength())
	{
		BodyMeleeMontage = BodyAnim->PlaySlotAnimationAsDynamicMontage(
			BodyMelee, BodyMeleeSlot, .06f, .09f, 1.f, 1, -1.f, Elapsed);
	}
}

void UPostClearDuelComponent::UpdatePuzzleAudio()
{
	if (!IsDuelMode())
	{
		for (const auto& Entry : PuzzleAudioSounds)
		{
			if (IsValid(Entry.Key))
			{
				Entry.Key->SetSound(Entry.Value);
			}
		}
		PuzzleAudioSounds.Reset();
		return;
	}
	if (!PuzzleAudioSounds.IsEmpty() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// The character BP also plays charge/beam audio from the shared cast animation events.
	for (UAudioComponent* Audio : TInlineComponentArray<UAudioComponent*>(GetOwner()))
	{
		if ((Audio->GetFName() == PuzzleChargeAudioName || Audio->GetFName() == PuzzleBeamAudioName) && Audio->Sound)
		{
			PuzzleAudioSounds.Add(Audio, Audio->Sound);
			Audio->Stop();
			Audio->SetSound(nullptr);
		}
	}
}

UAudioComponent* UPostClearDuelComponent::PlayCasterCue(USoundBase* Cue, float OwnerVolume, float RivalVolume, float StartTime)
{
	AArukielCharacter* Pawn = Wizard();
	if (!Pawn)
	{
		return nullptr;
	}

	const bool bLocal = Pawn->IsLocallyControlled();
	USceneComponent* Emitter = IsValid(ThirdPersonWand) ? ThirdPersonWand.Get() : Pawn->GetRootComponent();
	return PlayCombatCue(*Pawn, Cue, Emitter, Pawn->GetActorLocation(), !bLocal,
		bLocal ? OwnerVolume : RivalVolume, StartTime);
}

void UPostClearDuelComponent::PlaySwingAudio(float StartTime)
{
	PlayCasterCue(SwingCue, .56f, .72f, StartTime);
}

void UPostClearDuelComponent::MulticastPlayMeleeImpact_Implementation(FVector_NetQuantize Contact)
{
	if (AArukielCharacter* Pawn = Wizard())
	{
		PlayCombatCue(*Pawn, ImpactCue, nullptr, Contact, true, .72f, 0.f);
	}
}

void UPostClearDuelComponent::MulticastSetBeamAudio_Implementation(bool bCasting, double StartServerTime)
{
	StopBeamAudio();
	const AArukielCharacter* Pawn = Wizard();
	if (!bCasting || !IsDuelActive() || !Pawn || GetNetMode() == NM_DedicatedServer ||
		(Pawn->IsLocallyControlled() && !bLocalBeamHeld))
	{
		return;
	}

	const float Elapsed = static_cast<float>(FMath::Max(0., ServerClock(*GetWorld()) - StartServerTime));
	if (Elapsed < BeamCharge)
	{
		ChargeAudio = PlayCasterCue(ChargeCue, .48f, .60f, Elapsed);
		GetWorld()->GetTimerManager().SetTimer(BeamAudioTimer,
			FTimerDelegate::CreateUObject(this, &UPostClearDuelComponent::StartBeamAudio, 0.f), BeamCharge - Elapsed, false);
	}
	else
	{
		StartBeamAudio(Elapsed - BeamCharge);
	}
}

void UPostClearDuelComponent::StartBeamAudio(float StartTime)
{
	FadeCombatCue(ChargeAudio);
	PlayCasterCue(ReleaseCue, .55f, .70f, StartTime);
	SustainAudio = PlayCasterCue(SustainCue, .37f, .46f, 0.f);
}

void UPostClearDuelComponent::StopBeamAudio()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BeamAudioTimer);
	}
	FadeCombatCue(ChargeAudio);
	FadeCombatCue(SustainAudio);
}

void UPostClearDuelComponent::StopBodyMelee()
{
	if (UAnimMontage* Montage = BodyMeleeMontage.Get())
	{
		AArukielCharacter* Pawn = Wizard();
		if (UAnimInstance* BodyAnim = Pawn ? Pawn->GetMesh()->GetAnimInstance() : nullptr)
		{
			BodyAnim->Montage_Stop(.08f, Montage);
		}
	}
	BodyMeleeMontage.Reset();
}

void UPostClearDuelComponent::UpdateThirdPersonWand()
{
	AArukielCharacter* Pawn = Wizard();
	const bool bShowWand = IsDuelMode() && Pawn && !Pawn->IsLocallyControlled() && GetNetMode() != NM_DedicatedServer;
	if (ThirdPersonWand)
	{
		ThirdPersonWand->SetVisibility(bShowWand);
		return;
	}
	if (!bShowWand)
	{
		return;
	}

	USkeletalMeshComponent* Body = Pawn->GetMesh();
	const USkeletalMesh* BodyAsset = Body->GetSkeletalMeshAsset();
	UStaticMesh* WandAsset = BodyAsset && BodyAsset->GetFName() == PinkBody ? PinkBodyWand.Get() : BlueBodyWand.Get();
	if (!WandAsset || Body->GetBoneIndex(RightHand) == INDEX_NONE)
	{
		return;
	}

	ThirdPersonWand = NewObject<UStaticMeshComponent>(Pawn, TEXT("DuelThirdPersonWand"));
	Pawn->AddInstanceComponent(ThirdPersonWand);
	ThirdPersonWand->SetMobility(EComponentMobility::Movable);
	ThirdPersonWand->SetStaticMesh(WandAsset);
	ThirdPersonWand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ThirdPersonWand->SetGenerateOverlapEvents(false);
	ThirdPersonWand->SetOwnerNoSee(true);
	ThirdPersonWand->SetCastShadow(false);
	ThirdPersonWand->SetupAttachment(Body, RightHand);
	// The right hand's imported bone axes place the grip 5.25 cm past the wrist.
	ThirdPersonWand->SetRelativeLocation(FVector(0., -5.25, 0.));
	ThirdPersonWand->SetRelativeRotation(FRotationMatrix::MakeFromXZ(
		FVector(.9992, -.0057, .0403), FVector::UpVector).Rotator());
	ThirdPersonWand->RegisterComponent();
}

void UPostClearDuelComponent::PlayMeleeAnimation()
{
	RestoreMeleeAnimation();
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(GetOwner());
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset();
		if (!Asset || !Mesh->GetName().StartsWith(TEXT("FPSArms")))
		{
			continue;
		}
		UAnimSequence* Sequence = nullptr;
		for (UAnimSequence* Candidate : {BlueMelee.Get(), PinkMelee.Get()})
		{
			if (Candidate && Candidate->GetSkeleton() == Asset->GetSkeleton())
			{
				Sequence = Candidate;
				break;
			}
		}
		if (!Sequence)
		{
			continue;
		}
		PreviousArmsMode = Mesh->GetAnimationMode();
		if (UAnimSingleNodeInstance* Instance = Mesh->GetSingleNodeInstance())
		{
			PreviousArmsAnimation = Instance->GetCurrentAsset();
			PreviousArmsTime = Instance->GetCurrentTime();
			PreviousArmsRate = Instance->GetPlayRate();
			bPreviousArmsPlaying = Instance->IsPlaying();
			bPreviousArmsLooping = Instance->IsLooping();
			bPreviousArmsReverse = Instance->IsReverse();
		}
		SwingingArms = Mesh;
		Mesh->PlayAnimation(Sequence, false);
		if (UAnimSingleNodeInstance* Swing = Mesh->GetSingleNodeInstance())
		{
			Swing->SetReverse(false);
			Swing->SetPlayRate(1.f);
		}
		GetWorld()->GetTimerManager().SetTimer(RestoreArmsTimer, this,
			&UPostClearDuelComponent::RestoreMeleeAnimation, Sequence->GetPlayLength(), false);
		UE_LOG(LogPostClearDuel, Log, TEXT("DUEL_MELEE_ANIMATION %s %s"), *GetNameSafe(GetOwner()), *Sequence->GetName());
		return;
	}
	UE_LOG(LogPostClearDuel, Warning, TEXT("Duel swing animation does not match FPS arms for %s"), *GetNameSafe(GetOwner()));
}

void UPostClearDuelComponent::RestoreMeleeAnimation()
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(RestoreArmsTimer);
	}
	if (USkeletalMeshComponent* Mesh = SwingingArms.Get())
	{
		Mesh->SetAnimationMode(static_cast<EAnimationMode::Type>(PreviousArmsMode));
		if (PreviousArmsAnimation && PreviousArmsMode == EAnimationMode::AnimationSingleNode)
		{
			Mesh->PlayAnimation(PreviousArmsAnimation, bPreviousArmsLooping);
			if (UAnimSingleNodeInstance* Instance = Mesh->GetSingleNodeInstance())
			{
				Instance->SetReverse(bPreviousArmsReverse);
				Instance->SetPlayRate(PreviousArmsRate);
				Instance->SetPosition(PreviousArmsTime, false);
				Instance->SetPlaying(bPreviousArmsPlaying);
			}
		}
	}
	SwingingArms.Reset();
	PreviousArmsAnimation = nullptr;
}

void UPostClearDuelComponent::ClearServerAttacks()
{
	EndServerBeam();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MeleeTimer);
	}
}

void UPostClearDuelComponent::EndServerBeam()
{
	const bool bWasHeld = bServerBeamHeld;
	bServerBeamHeld = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BeamTimer);
		if (bWasHeld && GetOwner()->HasAuthority() && !World->bIsTearingDown)
		{
			MulticastSetBeamAudio(false, 0.);
		}
	}
}

void UPostClearDuelComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetOwner() && GetOwner()->HasAuthority() && GetWorld() && !GetWorld()->bIsTearingDown && IsLivePhase(State.Phase))
	{
		if (UPostClearDuelComponent* Opponent = RivalDuel())
		{
			Opponent->CancelDuel();
		}
	}
	ClearServerAttacks();
	State.Phase = EPostClearDuelPhase::Inactive;
	OnRep_DuelState();
	Super::EndPlay(EndPlayReason);
}
