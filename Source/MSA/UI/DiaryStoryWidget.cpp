#include "DiaryStoryWidget.h"

#include "Engine/Texture2D.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TornDiary"

UDiaryStoryWidget::UDiaryStoryWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static const ConstructorHelpers::FObjectFinder<UTexture2D> Paper(
		TEXT("/Game/Textures/UI/Story/T_DiaryPage_Reading.T_DiaryPage_Reading"));
	if (Paper.Succeeded())
	{
		DiaryPaperBrush.SetResourceObject(Paper.Object);
		DiaryPaperBrush.DrawAs = ESlateBrushDrawType::Image;
	}
}

void UDiaryStoryWidget::ShowPage(uint8 PageIndex, uint8 ReadCount)
{
	static const FText Entries[] =
	{
		LOCTEXT("Page1", "선생님이 칭찬할 때 아루는 꼭 내 쪽을 본다. 같이 해냈다는 뜻이겠지.\n\n그럴 때 내 이름도 한 번만 말해 줬으면 좋겠다. 같이 했다는 건 우리 둘만 아는 것 같다."),
		LOCTEXT("Page2", "아루가 내 풀이를 보여 달라고 했다. 같은 풀이인데 선생님은 아루 공책에만 별을 그려 줬다.\n\n다음엔 안 보여 줘야지. 또 물어보면 아마 보여 주겠지만."),
		LOCTEXT("Page3", "연구 테이블에 앉으라니까 다들 아루 옆으로 갔다. 내가 맞춘 장치는 아무도 들여다보지 않았다.\n\n아루가 옆자리를 내줬다. 고맙다고 해야 하는데, 그 자리에는 앉기 싫었다."),
		LOCTEXT("Page4", "관측대 망원경을 맡을 사람을 뽑았다. 조작법을 알려 준 건 나인데, 선생님은 아루한테 열쇠를 건넸다.\n\n아루가 같이 보자고 했다. 보고 싶었는데 됐다고 했다."),
		LOCTEXT("Page5", "거울 장치가 흔들린 건 내가 나사를 덜 조였기 때문이다. 선생님한테는 아루가 마지막으로 만졌다고 말했다.\n\n선생님 표정이 굳자 잠깐 기분이 좋았다. 그게 아직도 마음에 걸린다.")
	};
	View = EView::Page;
	Heading = LOCTEXT("Diary", "찢어진 일기장");
	Body = Entries[PageIndex];
	Progress = FText::Format(LOCTEXT("PageProgress", "읽은 쪽지 {0}/5"), FText::AsNumber(ReadCount));
}

void UDiaryStoryWidget::ShowChoice()
{
	View = EView::Choice;
	Heading = LOCTEXT("ChoiceTitle", "마지막 선택");
	Body = LOCTEXT("ChoiceBody", "키엘은 일기에 거울 장치의 문제를 네 탓으로 돌렸다고 적어 뒀다.\n\n거울을 열면 키엘은 돌아올 수 있다. 어떻게 할까?");
}

TSharedRef<SWidget> UDiaryStoryWidget::RebuildWidget()
{
	const bool bPaper = View == EView::Page && DiaryPaperBrush.GetResourceObject();
	const bool bChoice = View == EView::Choice;
	const FLinearColor Ink(.16f,.084f,.058f);
	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	auto AddButton = [&Buttons](const FText& Label, FSimpleDelegate& Handler)
	{
		FSimpleDelegate* Action = &Handler;
		Buttons->AddSlot().AutoWidth().Padding(5.f,0.f)
		[
			SNew(SButton).ContentPadding(FMargin(19.f,9.f))
			.OnClicked_Lambda([Action] { Action->ExecuteIfBound(); return FReply::Handled(); })
			[ SNew(STextBlock).Text(Label).Font(FCoreStyle::GetDefaultFontStyle("Regular", 16)) ]
		];
	};
	if (bChoice)
	{
		AddButton(LOCTEXT("Rescue", "키엘을 구한다"), OnRescue);
		AddButton(LOCTEXT("LeaveKiel", "키엘을 구하지 않는다"), OnLeave);
	}
	else
	{
		AddButton(LOCTEXT("Close", "접기  [E]"), OnClose);
	}

	const TSharedRef<SVerticalBox> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
		[ SNew(STextBlock).Text(Progress).ColorAndOpacity(Ink).Font(FCoreStyle::GetDefaultFontStyle("Regular", 15)) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, bPaper ? 20.f : 26.f)
		[ SNew(STextBlock).Text(Heading).ColorAndOpacity(Ink).Font(FCoreStyle::GetDefaultFontStyle("Bold", bPaper ? 34 : 36)) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, bPaper ? 22.f : 28.f)
		[
			SNew(STextBlock)
			.Text(Body)
			.ColorAndOpacity(Ink)
			.AutoWrapText(!bPaper)
			.WrapTextAt(bPaper ? 650.f : 0.f)
			.LineHeightPercentage(bPaper ? 1.20f : 1.35f)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", bPaper ? 20 : 21))
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
		[ Buttons ];

	TSharedPtr<SWidget> Panel;
	if (bPaper)
	{
		Panel = SNew(SScaleBox)
			.Stretch(EStretch::ScaleToFit)
			.StretchDirection(EStretchDirection::DownOnly)
			[
				SNew(SBox).WidthOverride(836.f).HeightOverride(570.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SImage).Image(&DiaryPaperBrush).Visibility(EVisibility::HitTestInvisible)
					]
					+ SOverlay::Slot().VAlign(VAlign_Center).Padding(84.f, 56.f)
					[
						Content
					]
				]
			];
	}
	else
	{
		Panel = SNew(SBox).WidthOverride(620.f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FSlateColor(FLinearColor(.89f,.76f,.55f)))
				.Padding(FMargin(44.f,36.f))
				[
					Content
				]
			];
	}

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FSlateColor(FLinearColor(.012f,.008f,.02f,.83f)))
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(14.f)
		[
			Panel.ToSharedRef()
		];
}

FReply UDiaryStoryWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (View == EView::Page && Event.GetKey() == EKeys::E)
	{
		if (!Event.IsRepeat())
		{
			OnClose.ExecuteIfBound();
		}
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

#undef LOCTEXT_NAMESPACE
