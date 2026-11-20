
#include "MSA/UI/ChatComponent.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

UChatComponent::UChatComponent(){

    PrimaryComponentTick.bCanEverTick = false;

    SetIsReplicatedByDefault(true);
}

void UChatComponent::BeginPlay(){

    Super::BeginPlay();
}

void UChatComponent::SendChatMessage(const FString& Message){

    const FString CleanMessage = Message.TrimStartAndEnd();

    if (CleanMessage.IsEmpty()){

        return;
    }

    // 클라이언트가 소유한 컴포넌트에서 호출해야 함
    ServerSendChatMessage(CleanMessage);
}

void UChatComponent::ServerSendChatMessage_Implementation(const FString& Message){

    ProcessChatMessage(Message);
}

void UChatComponent::ProcessChatMessage(const FString& Message){

    if (!GetOwner() || !GetOwner()->HasAuthority()){
        return;
    }

    // 서버에서도 메시지 길이 제한
    FString CleanMessage = Message.TrimStartAndEnd();
    CleanMessage = CleanMessage.Left(200);

    if (CleanMessage.IsEmpty()){

        return;
    }

    FString SenderName = TEXT("Player");

    if (const APawn* OwnerPawn = Cast<APawn>(GetOwner())){

        if (const APlayerState* PS = OwnerPawn->GetPlayerState()){

            SenderName = PS->GetPlayerName();
        }
    }

    else if (const APlayerController* PC = Cast<APlayerController>(GetOwner())){

        if (const APlayerState* PS = PC->PlayerState){

            SenderName = PS->GetPlayerName();
        }
    }

    BroadcastChatMessage(SenderName, CleanMessage);
}

void UChatComponent::BroadcastChatMessage(const FString& SenderName, const FString& Message){

    UWorld* World = GetWorld();

    if (!World){

        return;
    }

    // 서버에서 각 플레이어의 컴포넌트를 찾아 전송
    for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It){

        APlayerController* PC = It->Get();

        if (!PC){

            continue;
        }

        // 컴포넌트가 PlayerController에 있으면 우선 사용
        UChatComponent* TargetChat = PC->FindComponentByClass<UChatComponent>();

        // 캐릭터에 부착된 경우에도 지원
        if (!TargetChat && PC->GetPawn()){

            TargetChat = PC->GetPawn()->FindComponentByClass<UChatComponent>();
        }

        if (TargetChat){

            TargetChat->ClientReceiveChatMessage(SenderName, Message);
        }
    }
}

void UChatComponent::ClientReceiveChatMessage_Implementation(const FString& SenderName, const FString& Message){

    // 각 플레이어의 UI에서 이 이벤트를 받아 출력
    OnChatMessageReceived.Broadcast(SenderName, Message);
}
