#include "PostClearDuelWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "MSA/MSAPlayerState.h"
#include "MSA/Player/ArukielCharacter.h"
#include "PostClearDuelComponent.h"

#define LOCTEXT_NAMESPACE "PostClearDuel"

namespace
{
	const FLinearColor Gold(.96f, .72f, .32f);
	const FLinearColor Blue(.24f, .61f, .95f);
	const FLinearColor Pink(.95f, .39f, .59f);

	UTextBlock* AddLabel(UWidgetTree& Tree, UVerticalBox& Box, int32 Size, const FLinearColor& Color)
	{
		UTextBlock* Label = Tree.ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Label->GetFont();
		Font.Size = Size;
		Label->SetFont(Font);
		Label->SetJustification(ETextJustify::Center);
		Label->SetColorAndOpacity(FSlateColor(Color));
		Label->SetShadowColorAndOpacity(FLinearColor::Black);
		Label->SetShadowOffset(FVector2D(1.f, 2.f));
		Box.AddChildToVerticalBox(Label)->SetPadding(FMargin(0.f, 2.f));
		return Label;
	}

	UProgressBar* AddHealthBar(UWidgetTree& Tree, UVerticalBox& Box)
	{
		UProgressBar* Bar = Tree.ConstructWidget<UProgressBar>();
		Bar->SetPercent(1.f);
		Bar->SetFillColorAndOpacity(Blue);
		Box.AddChildToVerticalBox(Bar)->SetPadding(FMargin(0.f, 3.f));
		return Bar;
	}

	void UpdateHealth(const UPostClearDuelComponent& Duel, UProgressBar& Bar, UTextBlock& Label,
		const FText& Format, int32& LastHealth)
	{
		const int32 Health = FMath::CeilToInt(Duel.GetHealth());
		if (Health != LastHealth)
		{
			LastHealth = Health;
			Bar.SetPercent(Duel.GetHealth() / Duel.GetMaxHealth());
			Label.SetText(FText::Format(Format, FText::AsNumber(Health),
				FText::AsNumber(FMath::RoundToInt(Duel.GetMaxHealth()))));
		}
	}
}

TSharedRef<SWidget> UPostClearDuelWidget::RebuildWidget()
{
	UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;
	UVerticalBox* Panel = WidgetTree->ConstructWidget<UVerticalBox>();
	UCanvasPanelSlot* PanelSlot = Canvas->AddChildToCanvas(Panel);
	PanelSlot->SetAnchors(FAnchors(.5f, 0.f));
	PanelSlot->SetAlignment(FVector2D(.5f, 0.f));
	PanelSlot->SetPosition(FVector2D(0.f, 27.f));
	PanelSlot->SetSize(FVector2D(540.f, 120.f));
	AddLabel(*WidgetTree, *Panel, 24, Gold)->SetText(LOCTEXT("Title", "보너스 라운드 · 마법사 결투"));

	UHorizontalBox* HealthRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Panel->AddChildToVerticalBox(HealthRow)->SetPadding(FMargin(0.f, 5.f));
	UVerticalBox* OwnColumn = WidgetTree->ConstructWidget<UVerticalBox>();
	UVerticalBox* RivalColumn = WidgetTree->ConstructWidget<UVerticalBox>();
	for (UVerticalBox* Column : {OwnColumn, RivalColumn})
	{
		UHorizontalBoxSlot* HealthSlot = HealthRow->AddChildToHorizontalBox(Column);
		HealthSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		HealthSlot->SetPadding(FMargin(8.f, 0.f));
	}
	OwnHealthLabel = AddLabel(*WidgetTree, *OwnColumn, 17, FLinearColor::White);
	RivalHealthLabel = AddLabel(*WidgetTree, *RivalColumn, 17, FLinearColor::White);
	OwnHealthLabel->SetText(LOCTEXT("OwnPending", "내 체력"));
	RivalHealthLabel->SetText(LOCTEXT("RivalPending", "상대 체력"));
	OwnHealthBar = AddHealthBar(*WidgetTree, *OwnColumn);
	RivalHealthBar = AddHealthBar(*WidgetTree, *RivalColumn);
	Status = AddLabel(*WidgetTree, *Panel, 18, FLinearColor::White);
	Status->SetText(LOCTEXT("Preparing", "결투 준비 중"));
	LastPhase.Reset();
	LastOwnHealth = LastRivalHealth = LastCountdown = INDEX_NONE;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	return Super::RebuildWidget();
}

void UPostClearDuelWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const AArukielCharacter* Player = Cast<AArukielCharacter>(GetOwningPlayerPawn());
	const UPostClearDuelComponent* Duel = Player ? Player->PostClearDuel.Get() : nullptr;
	if (!Duel || !Duel->IsDuelMode() || !Status)
	{
		return;
	}

	const AMSAPlayerState* PlayerState = Player->GetPlayerState<AMSAPlayerState>();
	const bool bMirror = PlayerState && PlayerState->GetPlayerWorld() == EPlayerWorld::Mirror;
	if (!LastPhase.IsSet())
	{
		OwnHealthBar->SetFillColorAndOpacity(bMirror ? Blue : Pink);
		RivalHealthBar->SetFillColorAndOpacity(bMirror ? Pink : Blue);
	}
	UpdateHealth(*Duel, *OwnHealthBar, *OwnHealthLabel, LOCTEXT("Own", "내 체력  {0} / {1}"), LastOwnHealth);
	const AArukielCharacter* Rival = Duel->GetRival();
	if (Rival && Rival->PostClearDuel)
	{
		UpdateHealth(*Rival->PostClearDuel, *RivalHealthBar, *RivalHealthLabel,
			LOCTEXT("Rival", "상대 체력  {0} / {1}"), LastRivalHealth);
	}

	const EPostClearDuelPhase Phase = Duel->GetPhase();
	if (Phase == EPostClearDuelPhase::Countdown)
	{
		const AGameStateBase* GameState = GetWorld()->GetGameState();
		const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
		const int32 Seconds = FMath::Max(1, FMath::CeilToInt(Duel->GetCountdownEndServerTime() - Now));
		if (Seconds != LastCountdown)
		{
			LastCountdown = Seconds;
			Status->SetText(FText::Format(LOCTEXT("Countdown", "결투 시작까지 {0}초"), FText::AsNumber(Seconds)));
		}
	}
	else if (!LastPhase.IsSet() || LastPhase.GetValue() != Phase)
	{
		switch (Phase)
		{
		case EPostClearDuelPhase::Active:
			Status->SetText(LOCTEXT("Controls", "F 길게 누르기   빛마법     ·     왼쪽 클릭   후려치기"));
			break;
		case EPostClearDuelPhase::Victory:
			Status->SetText(LOCTEXT("Victory", "결투 승리"));
			break;
		case EPostClearDuelPhase::Defeat:
			Status->SetText(LOCTEXT("Defeat", "결투 패배"));
			break;
		case EPostClearDuelPhase::Cancelled:
			Status->SetText(LOCTEXT("Cancelled", "상대가 나가 결투가 종료됐어"));
			break;
		default:
			break;
		}
	}
	LastPhase = Phase;
}

#undef LOCTEXT_NAMESPACE
