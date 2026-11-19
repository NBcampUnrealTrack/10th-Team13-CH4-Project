
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ItemNotificationWidgetBase.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;
class APlayerController;

UCLASS()
class MSA_API UItemNotificationWidgetBase : public UUserWidget
{
    GENERATED_BODY()

public:
    // 획득한 아이템 정보 표시
    UFUNCTION(BlueprintCallable, Category = "Item Notification")
    void ShowItemNotification(FName ItemID);

    static void NotifyPlayer(APlayerController* Player, const FText& Message);

protected:
    // WBP_ItemNotification의 이미지와 텍스트 연결
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> IMG_AcquiredItem;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> TXT_ItemName;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UTextBlock> TXT_ItemDescription;

    // 아이콘은 블루프린트에서 지정
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Notification|Icons")
    TObjectPtr<UTexture2D> MoonLensIcon;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Notification|Icons")
    TObjectPtr<UTexture2D> StarLensIcon;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Notification|Icons")
    TObjectPtr<UTexture2D> SunLensIcon;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item Notification|Icons")
    TObjectPtr<UTexture2D> MirrorIcon;

private:
    FTimerHandle NotificationTimerHandle;
    TArray<FText> PendingMessages;

    void EnqueueMessage(const FText& Message);
    void ShowNextMessage();
};
