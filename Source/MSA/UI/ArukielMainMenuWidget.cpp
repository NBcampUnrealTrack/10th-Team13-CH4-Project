#include "ArukielMainMenuWidget.h"

#include "ArukielGraphicsOptionsWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"

#define LOCTEXT_NAMESPACE "ArukielMainMenu"

TSharedRef<SWidget> UArukielMainMenuWidget::RebuildWidget()
{
	if (!IsDesignTime() && !GraphicsOptionsButton && WidgetTree && WidgetTree->RootWidget)
	{
		SetIsFocusable(true);
		AddGraphicsOptionsButton();
	}
	return Super::RebuildWidget();
}

void UArukielMainMenuWidget::AddGraphicsOptionsButton()
{
	UCanvasPanel* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Canvas)
	{
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MainMenuRoot"));
		UCanvasPanelSlot* MenuSlot = Canvas->AddChildToCanvas(WidgetTree->RootWidget);
		MenuSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		MenuSlot->SetOffsets(FMargin(0.0f));
		WidgetTree->RootWidget = Canvas;
	}

	GraphicsOptionsButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Btn_GraphicsOptions"));
	GraphicsOptionsButton->SetToolTipText(LOCTEXT("GraphicsOptions", "그래픽 설정"));
	GraphicsOptionsButton->OnClicked.AddDynamic(this, &UArukielMainMenuWidget::OpenGraphicsOptions);

	const FLinearColor GraphicsButtonGold = FLinearColor::FromSRGBColor(FColor(208, 166, 99));
	FButtonStyle Style = GraphicsOptionsButton->GetStyle();
	Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor::FromSRGBColor(FColor(30, 24, 51, 239)), 14.0f, GraphicsButtonGold * 0.65f, 1.0f));
	Style.SetHovered(FSlateRoundedBoxBrush(FLinearColor::FromSRGBColor(FColor(57, 39, 78)), 14.0f, GraphicsButtonGold, 1.0f));
	Style.SetPressed(FSlateRoundedBoxBrush(FLinearColor::FromSRGBColor(FColor(36, 26, 54)), 14.0f, GraphicsButtonGold, 1.0f));
	Style.SetNormalPadding(FMargin(0.0f));
	Style.SetPressedPadding(FMargin(0.0f));
	GraphicsOptionsButton->SetStyle(Style);

	if (GraphicsOptionsIcon)
	{
		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Img_GraphicsOptions"));
		Icon->SetBrushFromTexture(GraphicsOptionsIcon);
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
		UButtonSlot* IconSlot = CastChecked<UButtonSlot>(GraphicsOptionsButton->SetContent(Icon));
		IconSlot->SetPadding(FMargin(12.0f));
		IconSlot->SetHorizontalAlignment(HAlign_Fill);
		IconSlot->SetVerticalAlignment(VAlign_Fill);
	}
	else
	{
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(LOCTEXT("GraphicsOptionsFallbackLabel", "설정"));
		Label->SetVisibility(ESlateVisibility::HitTestInvisible);
		GraphicsOptionsButton->SetContent(Label);
	}

	UCanvasPanelSlot* GearSlot = Canvas->AddChildToCanvas(GraphicsOptionsButton);
	GearSlot->SetAnchors(FAnchors(1.0f, 0.0f));
	GearSlot->SetAlignment(FVector2D(1.0, 0.0));
	GearSlot->SetPosition(FVector2D(-42.0, 42.0));
	GearSlot->SetSize(FVector2D(60.0, 60.0));
	GearSlot->SetZOrder(100);
}

void UArukielMainMenuWidget::OpenGraphicsOptions()
{
	if (UArukielGraphicsOptionsWidget* Options =
		UArukielGraphicsOptionsWidget::OpenGraphicsOptions(GetOwningPlayer(), this))
	{
		Options->OnClosed.AddUniqueDynamic(this, &UArukielMainMenuWidget::RestoreGraphicsButtonFocus);
	}
}

void UArukielMainMenuWidget::RestoreGraphicsButtonFocus()
{
	if (IsInViewport() && GraphicsOptionsButton)
	{
		GraphicsOptionsButton->SetUserFocus(GetOwningPlayer());
	}
}

#undef LOCTEXT_NAMESPACE
