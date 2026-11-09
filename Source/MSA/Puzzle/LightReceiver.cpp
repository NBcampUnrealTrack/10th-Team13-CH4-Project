#include "LightReceiver.h"

#include "Components/SceneComponent.h"
#include "Net/UnrealNetwork.h"
#include "Components/StaticMeshComponent.h"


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

void ALightReceiver::SetLightSource(AActor* Source, bool bReceiving)
{
  if (!HasAuthority() || !Source)
  {
    return;
  }

  const TWeakObjectPtr<AActor> SourceRef(Source);

  if (bReceiving)
  {
    //광원
    LightSources.Add(SourceRef);
  }

  else
  {
    LightSources.Remove(SourceRef);
  }

  //이미 삭제된 광원이 있다면 목록에서 정리
  for (auto It = LightSources.CreateIterator(); It; ++It)
  {
    if (!It->IsValid())
    {
      It.RemoveCurrent();
    }
  }

  //유효한 광원이 하나라도 있으면 활성 상태
  const bool bNewActive = LightSources.Num() > 0;

  //같은 상태라면 연출 이벤트를 다시 실행 X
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

    OnActivationChanged(bIsActive);
}
