#pragma once

#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "DiaryStoryWidget.generated.h"

UCLASS()
class MSA_API UDiaryStoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UDiaryStoryWidget(const FObjectInitializer& ObjectInitializer);

	void ShowPage(uint8 PageIndex, uint8 ReadCount);
	void ShowChoice();
	FSimpleDelegate OnClose;
	FSimpleDelegate OnRescue;
	FSimpleDelegate OnLeave;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	enum class EView : uint8 { Page, Choice };
	EView View = EView::Page;
	FText Heading;
	FText Body;
	FText Progress;

	UPROPERTY()
	FSlateBrush DiaryPaperBrush;
};
