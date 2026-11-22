#include "TornDiaryPage.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"

ATornDiaryPage::ATornDiaryPage()
{
	ReadTarget = CreateDefaultSubobject<UBoxComponent>(TEXT("ReadTarget"));
	SetRootComponent(ReadTarget);
	ReadTarget->InitBoxExtent(FVector(12.0, 10.0, 2.0));
	ReadTarget->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ReadTarget->SetCollisionResponseToAllChannels(ECR_Ignore);
	ReadTarget->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	ReadTarget->SetGenerateOverlapEvents(false);
	ReadTarget->SetCanEverAffectNavigation(false);

	Paper = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Paper"));
	Paper->SetupAttachment(ReadTarget);
	Paper->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Paper->SetCanEverAffectNavigation(false);
}
