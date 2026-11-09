
#include "MSA/UI/ChatWidget.h"

#include "Components/ScrollBox.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"
#include "MSA/UI/ChatComponent.h"
#include "GameFramework/PlayerController.h"
#include "Styling/SlateColor.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "TimerManager.h"
#include "Input/Reply.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"

void UChatWidget::NativeConstruct(){

    Super::NativeConstruct();

    if (ChatInputTextBox){

        ChatInputTextBox->OnTextCommitted.AddUniqueDynamic(this, &UChatWidget::OnChatTextCommitted);
    }

    CloseChatInput();
}

void UChatWidget::NativeDestruct(){

    if (ChatInputTextBox){

        ChatInputTextBox->OnTextCommitted.RemoveDynamic(this, &UChatWidget::OnChatTextCommitted);
    }

    if (UWorld* World = GetWorld()){

        World->GetTimerManager().ClearTimer(ChatHideTimerHandle);
    }

    Super::NativeDestruct();
}


void UChatWidget::OpenChatInput(){

    if (UWorld* World = GetWorld()){

        World->GetTimerManager().ClearTimer(ChatHideTimerHandle);
    }

    if (!ChatInputOverlay || !ChatInputTextBox){

        return;
    }

    // 채팅바 표시
    ChatInputOverlay->SetVisibility(ESlateVisibility::Visible);
    ChatInputTextBox->SetVisibility(ESlateVisibility::Visible);

    // 채팅 기록 패널 표시
    if (IMG_ChatPanel){

        IMG_ChatPanel->SetVisibility(ESlateVisibility::Visible);
    }

    if (ChatScrollBox){

        ChatScrollBox->SetVisibility(ESlateVisibility::Visible);
        ChatScrollBox->ScrollToEnd();
    }

    // 채팅 입력 중 게임 조작 차단
    if (APlayerController* PC = GetOwningPlayer()){

        FInputModeUIOnly InputMode;
        InputMode.SetWidgetToFocus(ChatInputTextBox->TakeWidget());
        InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);

        PC->SetInputMode(InputMode);
    }

    ChatInputTextBox->SetKeyboardFocus();
}

void UChatWidget::CloseChatInput(){

    // 채팅바는 항상 표시
    if (ChatInputOverlay){

        ChatInputOverlay->SetVisibility(ESlateVisibility::Visible);
    }

    // 입력창만 닫기
    if (ChatInputTextBox){

        ChatInputTextBox->SetText(FText::GetEmpty());
        ChatInputTextBox->SetVisibility(ESlateVisibility::Collapsed);
    }

    // 게임 조작 복귀
    if (APlayerController* PC = GetOwningPlayer()){

        PC->SetInputMode(FInputModeGameOnly());
    }

    // 5초 후 채팅 기록 패널 숨기기
    if (UWorld* World = GetWorld()){

        World->GetTimerManager().ClearTimer(ChatHideTimerHandle);

        World->GetTimerManager().SetTimer(
            ChatHideTimerHandle,
            this,
            &UChatWidget::HideChatPanel,
            5.0f,
            false
        );
    }
}



void UChatWidget::OnChatTextCommitted(const FText& Text, ETextCommit::Type CommitMethod){

    if (CommitMethod != ETextCommit::OnEnter){

        return;
    }

    const FString Message = Text.ToString().TrimStartAndEnd();

    if (!Message.IsEmpty()){

        if (ChatComponent){
            ChatComponent->SendChatMessage(Message);
        }
    }

    CloseChatInput();
}


void UChatWidget::AddChatMessage(const FString& SenderName, const FString& Message){

    if (!ChatScrollBox){

        return;
    }

    // 메시지 한 줄을 담을 컨테이너
    UHorizontalBox* ChatLine = NewObject<UHorizontalBox>(this);

    // 플레이어 이름
    UTextBlock* NameText = NewObject<UTextBlock>(this);

    // 채팅 내용
    UTextBlock* MessageText = NewObject<UTextBlock>(this);

    if (!ChatLine || !NameText || !MessageText){

        return;
    }

    // 플레이어 이름 설정
    NameText->SetText(FText::FromString(SenderName + TEXT(": ")));

    // 채팅 내용 설정
    MessageText->SetText(FText::FromString(Message));

    // 글자 크기
    FSlateFontInfo NameFont = NameText->GetFont();
    NameFont.Size = 14;
    NameText->SetFont(NameFont);

    FSlateFontInfo MessageFont = MessageText->GetFont();
    MessageFont.Size = 14;
    MessageText->SetFont(MessageFont);

    // 이름: 연보라색
    NameText->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.68f, 1.0f, 1.0f)));

    // 메시지: 아이보리색
    MessageText->SetColorAndOpacity(FSlateColor(FLinearColor(0.96f, 0.92f, 0.82f, 1.0f)));

    // 긴 메시지 줄바꿈
    MessageText->SetAutoWrapText(true);

    // 이름 추가
    UHorizontalBoxSlot* NameSlot = ChatLine->AddChildToHorizontalBox(NameText);

    NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));

    // 메시지 추가
    UHorizontalBoxSlot* MessageSlot = ChatLine->AddChildToHorizontalBox(MessageText);

    MessageSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

    // 채팅창에 한 줄 추가
    ChatScrollBox->AddChild(ChatLine);

    // 최근 50개 메시지만 유지
    constexpr int32 MaxChatMessages = 50;

    while (ChatScrollBox->GetChildrenCount() > MaxChatMessages){

        ChatScrollBox->RemoveChildAt(0);
    }

    // 최신 메시지로 스크롤
    ChatScrollBox->ScrollToEnd();

    // 새로운 메시지가 들어오면 채팅 패널 표시
    if (IMG_ChatPanel){

        IMG_ChatPanel->SetVisibility(ESlateVisibility::Visible);
    }

    ChatScrollBox->SetVisibility(ESlateVisibility::Visible);

    // 기존 자동 숨김 타이머 초기화
    if (UWorld* World = GetWorld()){

        World->GetTimerManager().ClearTimer(ChatHideTimerHandle);

        // 채팅 입력 중이 아닐 때만 5초 타이머 시작
        const bool bIsChatInputOpen = ChatInputTextBox && ChatInputTextBox->GetVisibility() == ESlateVisibility::Visible;

        if (!bIsChatInputOpen){

            World->GetTimerManager().SetTimer(
                ChatHideTimerHandle,
                this,
                &UChatWidget::HideChatPanel,
                5.0f,
                false
            );
        }
    }
}


void UChatWidget::SetChatComponent(UChatComponent* InChatComponent){

    ChatComponent = InChatComponent;
}

void UChatWidget::HideChatPanel(){

    // 채팅을 입력하고 있다면 패널을 숨기지 않음
    if (ChatInputTextBox && ChatInputTextBox->GetVisibility() == ESlateVisibility::Visible){

        return;
    }

    if (IMG_ChatPanel){

        IMG_ChatPanel->SetVisibility(ESlateVisibility::Collapsed);
    }

    if (ChatScrollBox){

        ChatScrollBox->SetVisibility(ESlateVisibility::Collapsed);
    }
}

bool UChatWidget::IsChatInputOpen() const{

    return ChatInputTextBox && ChatInputTextBox->GetVisibility() == ESlateVisibility::Visible;
}

FReply UChatWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent){

    if (IsChatInputOpen() && InKeyEvent.GetKey() == EKeys::Tab){

        CloseChatInput();
        return FReply::Handled();
    }

    return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

void UChatWidget::NativeOnFocusLost(const FFocusEvent& InFocusEvent){

    Super::NativeOnFocusLost(InFocusEvent);

    if (IsChatInputOpen()){

        CloseChatInput();
    }
}