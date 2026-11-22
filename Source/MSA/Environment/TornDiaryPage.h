#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TornDiaryPage.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

UCLASS()
class MSA_API ATornDiaryPage : public AActor
{
	GENERATED_BODY()

public:
	ATornDiaryPage();

	static constexpr uint8 PageCount = 5;
	static constexpr uint8 AllPages = (1 << PageCount) - 1;
	uint8 GetPageIndex() const { return PageIndex; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> ReadTarget;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Paper;

	UPROPERTY(EditInstanceOnly, Category = "Diary", meta = (ClampMin = "0", ClampMax = "4"))
	uint8 PageIndex = 0;
};
