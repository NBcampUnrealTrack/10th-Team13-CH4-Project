#include "TutorialPuzzleWidget.h"

#include "Components/Button.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "LightEmitter.h"
#include "../Player/ArukielCharacter.h"

void UTutorialPuzzleWidget::NativeConstruct()
{
	Super::NativeConstruct();

	//기존 위젯에 배치된 여섯 문양 버튼을 서버 제출 흐름에 연결
	const auto Bind = [this](FName Name, const TCHAR* Function)
	{
		if (UButton* Button = Cast<UButton>(GetWidgetFromName(Name)))
		{
			FScriptDelegate Delegate;
			Delegate.BindUFunction(this, FName(Function));
			Button->OnClicked.AddUnique(Delegate);
		}
	};
	Bind(TEXT("Btn_Swan"), TEXT("SelectSwan"));
	Bind(TEXT("Btn_Whale"), TEXT("SelectWhale"));
	Bind(TEXT("Btn_Fox"), TEXT("SelectFox"));
	Bind(TEXT("Btn_Crown"), TEXT("SelectCrown"));
	Bind(TEXT("Btn_Bow"), TEXT("SelectBow"));
	Bind(TEXT("Btn_Sailboat"), TEXT("SelectSailboat"));
}

void UTutorialPuzzleWidget::Open(ALightEmitter* Emitter)
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC || IsInViewport())
	{
		return;
	}

	TargetEmitter = Emitter;
	SetIsFocusable(true);
	if (AddToPlayerScreen(50))
	{
		// 튜토리얼 퍼즐 시작 알림
		if (AArukielCharacter* Character =
			Cast<AArukielCharacter>(GetOwningPlayerPawn()))
		{
			Character->OnTutorialPuzzleStarted();
		}

		FInputModeUIOnly Input;
		Input.SetWidgetToFocus(TakeWidget());
		PC->SetInputMode(Input);
		PC->SetShowMouseCursor(true);
	}
}

FReply UTutorialPuzzleWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::E)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void UTutorialPuzzleWidget::Close()
{
	// 튜토리얼 퍼즐 종료 알림
	if (AArukielCharacter* Character =
		Cast<AArukielCharacter>(GetOwningPlayerPawn()))
	{
		Character->OnTutorialPuzzleEnded();
	}

	RemoveFromParent();
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
}

void UTutorialPuzzleWidget::ShowResult(bool bCorrect)
{
	if (bCorrect)
	{
		Close();
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(INDEX_NONE, 2.0f,
			bCorrect ? FColor::Green : FColor::Red,
			bCorrect ? TEXT("Tutorial solved!") : TEXT("Wrong symbol. Try again."));
	}
}

void UTutorialPuzzleWidget::Submit(FName Symbol)
{
	if (AArukielCharacter* Character = Cast<AArukielCharacter>(GetOwningPlayerPawn()))
	{
		Character->ServerSubmitTutorialSymbol(TargetEmitter.Get(), Symbol);
	}
}

void UTutorialPuzzleWidget::SelectSwan() { Submit(TEXT("Swan")); }
void UTutorialPuzzleWidget::SelectWhale() { Submit(TEXT("Whale")); }
void UTutorialPuzzleWidget::SelectFox() { Submit(TEXT("Fox")); }
void UTutorialPuzzleWidget::SelectCrown() { Submit(TEXT("Crown")); }
void UTutorialPuzzleWidget::SelectBow() { Submit(TEXT("Bow")); }
void UTutorialPuzzleWidget::SelectSailboat() { Submit(TEXT("Sailboat")); }
