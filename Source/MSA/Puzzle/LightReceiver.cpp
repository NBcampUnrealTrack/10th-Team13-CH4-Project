#include "LightReceiver.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "LightEmitter.h"

#include "Components/DecalComponent.h"
#include "Components/SceneComponent.h"
#include "UObject/ConstructorHelpers.h"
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

  static const ConstructorHelpers::FObjectFinder<UTexture2D> Swan(
      TEXT("/Game/Textures/Puzzle/Shared/Puzzles/MainPuzzle1And4/TutorialProjection/T_M1_Projection_Swan"));
  static const ConstructorHelpers::FObjectFinder<UTexture2D> Whale(
      TEXT("/Game/Textures/Puzzle/Shared/Puzzles/MainPuzzle1And4/TutorialProjection/T_M1_Projection_Whale"));
  static const ConstructorHelpers::FObjectFinder<UTexture2D> Fox(
      TEXT("/Game/Textures/Puzzle/Shared/Puzzles/MainPuzzle1And4/TutorialProjection/T_M1_Projection_Fox"));
  static const ConstructorHelpers::FObjectFinder<UTexture2D> Crown(
      TEXT("/Game/Textures/Puzzle/Shared/Puzzles/MainPuzzle1And4/TutorialProjection/T_M1_Projection_Crown"));
  ProjectionTextures = {
      { TEXT("Swan"), Swan.Object }, { TEXT("Whale"), Whale.Object },
      { TEXT("Fox"), Fox.Object }, { TEXT("Crown"), Crown.Object }
  };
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
    UTexture2D* Texture = ProjectionTextures.FindRef(Pattern);
    if (!Texture)
    {
        return;
    }

    static const FName ProjectionPattern(TEXT("ProjectionPattern"));
    if (UDecalComponent* Decal = MirrorHintActor->FindComponentByClass<UDecalComponent>())
    {
        if (!ProjectedDecal)
        {
            ProjectedDecal = Decal->CreateDynamicMaterialInstance();
        }
        if (ProjectedDecal)
        {
            ProjectedDecal->SetTextureParameterValue(ProjectionPattern, Texture);
        }
        return;
    }

    // Older tutorial maps display the hint on a mesh instead of a decal.
    TArray<UStaticMeshComponent*> Meshes;
    MirrorHintActor->GetComponents(Meshes);
    for (UStaticMeshComponent* Mesh : Meshes)
    {
        for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
        {
            UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(Slot);
            if (!Material)
            {
                continue;
            }

            TArray<FMaterialParameterInfo> Parameters;
            TArray<FGuid> ParameterIds;
            Material->GetAllTextureParameterInfo(Parameters, ParameterIds);
            if (Parameters.IsEmpty())
            {
                UMaterialInterface* HintMaterial = LoadObject<UMaterialInterface>(nullptr,
                    TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Masked.Widget3DPassThrough_Masked"));
                Material = Mesh->CreateDynamicMaterialInstance(Slot, HintMaterial);
                if (Material)
                {
                    Material->SetTextureParameterValue(TEXT("SlateUI"), Texture);
                }
            }
            for (const FMaterialParameterInfo& Parameter : Parameters)
            {
                Material->SetTextureParameterValue(Parameter.Name, Texture);
            }
        }
    }
}
