#include "LightReceiver.h"
#include "LightEmitter.h"

#include "Components/SceneComponent.h"
#include "Net/UnrealNetwork.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "MSA/Player/ArukielCharacter.h"
#include "GameFramework/PlayerState.h"
#include "MSA/MSAPlayerState.h"


ALightReceiver::ALightReceiver()
{
    bReplicates = true;
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

  ReceiverMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ReceiverMesh"));
  ReceiverMesh->SetupAttachment(SceneRoot);

  ReceiverMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
  ReceiverMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
  ReceiverMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void ALightReceiver::BeginPlay()
{
    Super::BeginPlay();
    RefreshMirrorHint();
}

void ALightReceiver::RefreshMirrorHint()
{
    if (IsValid(MirrorHintActor) && MirrorHintActor != this)
    {
        MirrorHintActor->SetActorHiddenInGame(!bIsActive);
    }
}

void ALightReceiver::SetLightSource(AActor* Source, bool bReceiving)
{
    if (!HasAuthority() || !Source || (TutorialEmitter && Source != TutorialEmitter.Get()))
    {
        return;
    }

    const TWeakObjectPtr<AActor> SourceRef(Source);

    if (bReceiving)
    {
        LightSources.Add(SourceRef);
    }
    else
    {
        LightSources.Remove(SourceRef);
    }

    // 삭제된 광원 정리
    for (auto It = LightSources.CreateIterator(); It; ++It)
    {
        if (!It->IsValid())
        {
            It.RemoveCurrent();
        }
    }

    // 유효한 광원이 하나라도 있으면 활성화
    const bool bNewActive = LightSources.Num() > 0;

    if (bIsActive == bNewActive)
    {
        return;
    }

    bIsActive = bNewActive;

    UE_LOG(
        LogTemp,
        Log,
        TEXT("%s: Receiver %s"),
        *GetName(),
        bIsActive ? TEXT("Activated") : TEXT("Deactivated")
    );

    // 기존 빛 활성화 연출 유지
    RefreshMirrorHint();
    OnActivationChanged(bIsActive);
}

void ALightReceiver::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty>& OutLifetimeProps
) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(ALightReceiver, bIsActive);
}

void ALightReceiver::OnRep_IsActive()
{
    UE_LOG(
        LogTemp,
        Log,
        TEXT("%s: replicated receiver state = %s"),
        *GetName(),
        bIsActive ? TEXT("Active") : TEXT("Inactive")
    );

    RefreshMirrorHint();
    OnActivationChanged(bIsActive);
}
