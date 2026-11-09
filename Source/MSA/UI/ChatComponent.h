
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ChatComponent.generated.h"

// 채팅 메시지를 UI에 전달하기 위한 이벤트
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FOnChatMessageReceived,
    const FString&, SenderName,
    const FString&, Message
);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class MSA_API UChatComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UChatComponent();

    // UI에서 호출할 채팅 전송 함수
    UFUNCTION(BlueprintCallable, Category = "Chat")
    void SendChatMessage(const FString& Message);

    // UI가 수신 메시지를 표시하도록 알리는 이벤트
    UPROPERTY(BlueprintAssignable, Category = "Chat")
    FOnChatMessageReceived OnChatMessageReceived;

protected:
    virtual void BeginPlay() override;

    // 클라이언트에서 서버로 메시지 전송
    UFUNCTION(Server, Reliable)
    void ServerSendChatMessage(const FString& Message);

    // 서버에서 메시지를 검사하고 전달
    void ProcessChatMessage(const FString& Message);

    // 서버에서 각 클라이언트에게 메시지 전달
    UFUNCTION(Client, Reliable)
    void ClientReceiveChatMessage(
        const FString& SenderName,
        const FString& Message
    );

    // 서버가 모든 플레이어의 채팅 컴포넌트를 찾아 전달
    void BroadcastChatMessage(
        const FString& SenderName,
        const FString& Message
    );
};
