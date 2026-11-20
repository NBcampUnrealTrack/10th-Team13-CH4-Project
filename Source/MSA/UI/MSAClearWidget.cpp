#include "MSAClearWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> UMSAClearWidget::RebuildWidget()
{
	// 디자이너 트리가 없는 C++ 기본형일 때만 문구를 직접 만듦(상속 BP는 자기 트리 사용)
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
		WidgetTree->RootWidget = Root;
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ClearText"));
		Text->SetText(ClearText);
		Text->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 96));
		Text->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.85f, 0.45f)));
		Text->SetShadowOffset(FVector2D(3.0f, 3.0f));
		Text->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.8f));
		UCanvasPanelSlot* TextSlot = Root->AddChildToCanvas(Text);
		TextSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		TextSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		TextSlot->SetAutoSize(true);
	}
	return Super::RebuildWidget();
}
