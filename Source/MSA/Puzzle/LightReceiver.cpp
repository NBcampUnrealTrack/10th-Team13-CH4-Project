#include "LightReceiver.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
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
    RefreshTutorialPattern();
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

    // 기존 빛 활성화 연출 유지
    RefreshTutorialPattern();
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
    RefreshTutorialPattern();
    RefreshMirrorHint();
    OnActivationChanged(bIsActive);
}

void ALightReceiver::RefreshTutorialPattern()
{
    if (!IsValid(TutorialEmitter) || !IsValid(MirrorHintActor))
    {
        return;
    }

    const FName Pattern = TutorialEmitter->GetTutorialPattern();
    FString Asset;
    if (Pattern == TEXT("Swan")) Asset = TEXT("01_Swan");
    else if (Pattern == TEXT("Whale")) Asset = TEXT("02_Whale");
    else if (Pattern == TEXT("Fox")) Asset = TEXT("03_Fox");
    else if (Pattern == TEXT("Crown")) Asset = TEXT("04_Crown");
    else return;

    UTexture2D* Texture = LoadObject<UTexture2D>(nullptr,
        *FString::Printf(TEXT("/Game/NewFolder1/%s.%s"), *Asset, *Asset));
    if (!Texture)
    {
        return;
    }

    TArray<UStaticMeshComponent*> Meshes;
    MirrorHintActor->GetComponents(Meshes);
    for (UStaticMeshComponent* Mesh : Meshes)
    {
        for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
        {
            UMaterialInstanceDynamic* Material = Mesh->CreateAndSetMaterialInstanceDynamic(Slot);
            if (!Material) continue;
            TArray<FMaterialParameterInfo> Parameters;
            TArray<FGuid> Ids;
            Material->GetAllTextureParameterInfo(Parameters, Ids);
            if (Parameters.IsEmpty())
            {
                UMaterialInterface* HintMaterial = LoadObject<UMaterialInterface>(nullptr,
                    TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Masked.Widget3DPassThrough_Masked"));
                if (HintMaterial)
                {
                    Material = UMaterialInstanceDynamic::Create(HintMaterial, Mesh);
                    Material->SetTextureParameterValue(TEXT("SlateUI"), Texture);
                    Mesh->SetMaterial(Slot, Material);
                }
            }
            for (const FMaterialParameterInfo& Parameter : Parameters)
            {
                Material->SetTextureParameterValue(Parameter.Name, Texture);
            }
        }
    }
}
