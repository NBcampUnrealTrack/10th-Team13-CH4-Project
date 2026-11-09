
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/EditableTextBox.h"
#include "ChatWidget.generated.h"

class UScrollBox;
class UEditableTextBox;
class UWidget;
class UTextBlock;
class UChatComponent;
class UHorizontalBox;

UCLASS()
class MSA_API UChatWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // 채팅 입력창 열기
    UFUNCTION(BlueprintCallable, Category = "Chat")
    void OpenChatInput();

    // 채팅 입력창 닫기
    UFUNCTION(BlueprintCallable, Category = "Chat")
    void CloseChatInput();

    // 채팅 메시지 출력
    UFUNCTION(BlueprintCallable, Category = "Chat")
    void AddChatMessage(const FString& SenderName, const FString& Message);

    // 채팅 컴포넌트 연결
    UFUNCTION(BlueprintCallable, Category = "Chat")
    void SetChatComponent(UChatComponent* InChatComponent);

    UFUNCTION(BlueprintCallable, Category = "Chat")
    bool IsChatInputOpen() const;

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    // WBP_Chat의 ScrollBox
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UScrollBox> ChatScrollBox;

    // WBP_Chat의 입력창
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UEditableTextBox> ChatInputTextBox;

    // 입력창 전체를 감싸는 Overlay
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWidget> ChatInputOverlay;

    // 채팅 입력 완료 이벤트
    UFUNCTION()
    void OnChatTextCommitted(
        const FText& Text,
        ETextCommit::Type CommitMethod);

    // 연결된 채팅 컴포넌트
    UPROPERTY()
    TObjectPtr<UChatComponent> ChatComponent;

    // 채팅 기록 패널 배경
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UWidget> IMG_ChatPanel;

    FTimerHandle ChatHideTimerHandle;

    void HideChatPanel();

    virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

    virtual void NativeOnFocusLost(const FFocusEvent& InFocusEvent) override;
};
