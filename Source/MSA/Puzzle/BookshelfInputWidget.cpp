#include "BookshelfInputWidget.h"

#include "../Player/ArukielCharacter.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/SlateTypes.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float Width = 1920.0f;
	constexpr float Height = 1080.0f;
	const TCHAR* ArrowGlyphs[] = {TEXT("\u2191"), TEXT("\u2193"), TEXT("\u2190"), TEXT("\u2192")};
	const FLinearColor Gold(1.0f, 0.76f, 0.37f);

	void Place(UCanvasPanel* Canvas, UWidget* Widget, FVector2D Position, FVector2D Size)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetPosition(Position);
		Slot->SetSize(Size);
	}
}

UBookshelfInputWidget::UBookshelfInputWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> Capture(
		TEXT("/Game/UI/UITexture/Remake/T_Capture_BookshelfButtons.T_Capture_BookshelfButtons"));
	Background = Capture.Object;
}

TSharedRef<SWidget> UBookshelfInputWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UScaleBox* Scale = WidgetTree->ConstructWidget<UScaleBox>();
		Scale->SetStretch(EStretch::ScaleToFill);
		WidgetTree->RootWidget = Scale;
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetWidthOverride(Width);
		Size->SetHeightOverride(Height);
		Scale->AddChild(Size);
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		Size->AddChild(Canvas);

		UImage* Image = WidgetTree->ConstructWidget<UImage>();
		Image->SetBrushFromTexture(Background, false);
		Image->SetVisibility(ESlateVisibility::HitTestInvisible);
		Place(Canvas, Image, FVector2D::ZeroVector, FVector2D(Width, Height));

		auto AddLabel = [this, Canvas](FVector2D Position, FVector2D Dimensions, int32 FontSize)
		{
			UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
			FSlateFontInfo Font = Label->GetFont();
			Font.Size = FontSize;
			Label->SetFont(Font);
			Label->SetColorAndOpacity(FSlateColor(Gold));
			Label->SetShadowOffset(FVector2D(2, 2));
			Label->SetShadowColorAndOpacity(FLinearColor::Black);
			Label->SetJustification(ETextJustify::Center);
			Label->SetVisibility(ESlateVisibility::HitTestInvisible);
			Place(Canvas, Label, Position, Dimensions);
			return Label;
		};
		SequenceText = AddLabel(FVector2D(340, 694), FVector2D(1080, 65), 40);
		ResultText = AddLabel(FVector2D(340, 790), FVector2D(1080, 60), 28);

		FButtonStyle ButtonStyle;
		ButtonStyle.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
		ButtonStyle.Hovered = FSlateRoundedBoxBrush(FLinearColor(0.9f, 0.58f, 0.22f, 0.22f), 15.0f);
		ButtonStyle.Pressed = FSlateRoundedBoxBrush(FLinearColor(0.9f, 0.58f, 0.22f, 0.44f), 15.0f);
		ButtonStyle.NormalPadding = FMargin(0);
		ButtonStyle.PressedPadding = FMargin(0);

		auto AddButton = [this, Canvas, &ButtonStyle](FVector2D Position, FVector2D Dimensions)
		{
			UButton* Button = WidgetTree->ConstructWidget<UButton>();
			Button->SetStyle(ButtonStyle);
			Place(Canvas, Button, Position, Dimensions);
			return Button;
		};
		AddButton(FVector2D(382, 453), FVector2D(220, 190))->OnClicked.AddDynamic(this, &ThisClass::EnterUp);
		AddButton(FVector2D(654, 453), FVector2D(220, 190))->OnClicked.AddDynamic(this, &ThisClass::EnterRight);
		AddButton(FVector2D(926, 453), FVector2D(220, 190))->OnClicked.AddDynamic(this, &ThisClass::EnterDown);
		AddButton(FVector2D(1198, 453), FVector2D(220, 190))->OnClicked.AddDynamic(this, &ThisClass::EnterLeft);

		UButton* CloseButton = AddButton(FVector2D(1794, 28), FVector2D(90, 80));
		CloseButton->OnClicked.AddDynamic(this, &ThisClass::CloseClicked);
		UTextBlock* CloseLabel = WidgetTree->ConstructWidget<UTextBlock>();
		CloseLabel->SetText(FText::FromString(TEXT("\u00D7")));
		FSlateFontInfo CloseFont = CloseLabel->GetFont();
		CloseFont.Size = 46;
		CloseLabel->SetFont(CloseFont);
		CloseLabel->SetColorAndOpacity(FSlateColor(Gold));
		CloseLabel->SetJustification(ETextJustify::Center);
		CloseButton->AddChild(CloseLabel);
	}
	return Super::RebuildWidget();
}

bool UBookshelfInputWidget::Open(AArrowBookshelfPuzzle* Puzzle)
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC || !IsValid(Puzzle) || !Background)
	{
		return false;
	}
	if (IsInViewport())
	{
		return true;
	}
	Target = Puzzle;
	Sequence.Reset();
	bAwaitingResult = false;
	SetIsFocusable(true);
	const TSharedRef<SWidget> FocusWidget = TakeWidget();
	if (!SequenceText || !ResultText || !AddToPlayerScreen(50))
	{
		return false;
	}
	UpdateSequence();
	ResultText->SetText(FText::GetEmpty());
	FInputModeUIOnly Input;
	Input.SetWidgetToFocus(FocusWidget);
	PC->SetInputMode(Input);
	PC->SetShowMouseCursor(true);
	return true;
}

FReply UBookshelfInputWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::E || Key == EKeys::Escape)
	{
		if (!Event.IsRepeat())
		{
			Close();
		}
		return FReply::Handled();
	}
	const FKey DirectionKeys[][2] = {
		{EKeys::Up, EKeys::W}, {EKeys::Down, EKeys::S},
		{EKeys::Left, EKeys::A}, {EKeys::Right, EKeys::D}
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(DirectionKeys); ++Index)
	{
		if (Key == DirectionKeys[Index][0] || Key == DirectionKeys[Index][1])
		{
			if (!Event.IsRepeat())
			{
				Enter(static_cast<EBookshelfArrow>(Index));
			}
			return FReply::Handled();
		}
	}
	if (Key == EKeys::BackSpace && !bAwaitingResult && !Sequence.IsEmpty())
	{
		Sequence.Pop();
		UpdateSequence();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void UBookshelfInputWidget::Enter(EBookshelfArrow Arrow)
{
	AArukielCharacter* Character = Cast<AArukielCharacter>(GetOwningPlayerPawn());
	if (bAwaitingResult || !Character || !Target.IsValid())
	{
		return;
	}
	ResultText->SetText(FText::GetEmpty());
	Sequence.Add(Arrow);
	UpdateSequence();
	if (Sequence.Num() == 4)
	{
		bAwaitingResult = true;
		Character->SubmitBookshelfInput(Target.Get(), Sequence);
	}
}

void UBookshelfInputWidget::UpdateSequence()
{
	FString Display;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		if (Index > 0) Display += TEXT("      ");
		Display += Sequence.IsValidIndex(Index) ? ArrowGlyphs[static_cast<uint8>(Sequence[Index])] : TEXT("\u00B7");
	}
	SequenceText->SetText(FText::FromString(Display));
}

bool UBookshelfInputWidget::ShowResult(AArrowBookshelfPuzzle* Puzzle, bool bCorrect)
{
	if (!IsInViewport() || Target.Get() != Puzzle)
	{
		return false;
	}
	if (bCorrect)
	{
		Close();
	}
	else
	{
		bAwaitingResult = false;
		Sequence.Reset();
		UpdateSequence();
		ResultText->SetText(NSLOCTEXT("BookshelfPuzzle", "Incorrect", "순서가 틀렸습니다. 다시 입력하세요."));
	}
	return true;
}

void UBookshelfInputWidget::Close()
{
	RemoveFromParent();
	Target.Reset();
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
}

void UBookshelfInputWidget::EnterUp() { Enter(EBookshelfArrow::Up); }
void UBookshelfInputWidget::EnterRight() { Enter(EBookshelfArrow::Right); }
void UBookshelfInputWidget::EnterDown() { Enter(EBookshelfArrow::Down); }
void UBookshelfInputWidget::EnterLeft() { Enter(EBookshelfArrow::Left); }
void UBookshelfInputWidget::CloseClicked() { Close(); }
