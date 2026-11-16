#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MSAClearWidget.generated.h"

// 최종퍼즐 클리어 기본 화면(가운데 문구). 엔딩 크레딧은 이 클래스를 상속한 위젯 BP로 교체
UCLASS()
class MSA_API UMSAClearWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ending")
	FText ClearText = FText::FromString(TEXT("CLEAR"));

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
};
