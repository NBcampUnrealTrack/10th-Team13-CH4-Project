
#include "MSA/UI/ItemNotificationWidgetBase.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "TimerManager.h"

void UItemNotificationWidgetBase::ShowItemNotification(FName ItemID)
{
    if (!IMG_AcquiredItem || !TXT_ItemName || !TXT_ItemDescription)
    {
        return;
    }

    UTexture2D* ItemIcon = nullptr;
    FText ItemName;
    FText ItemDescription;

    if (ItemID == FName(TEXT("MoonLens")))
    {
        ItemIcon = MoonLensIcon;
        ItemName = FText::FromString(TEXT("달 렌즈"));
        ItemDescription = FText::FromString(
            TEXT("신비로운 달빛이 담긴 렌즈를 획득했습니다.")
        );
    }
    else if (ItemID == FName(TEXT("StarLens")))
    {
        ItemIcon = StarLensIcon;
        ItemName = FText::FromString(TEXT("별 렌즈"));
        ItemDescription = FText::FromString(
            TEXT("반짝이는 별빛이 담긴 렌즈를 획득했습니다.")
        );
    }
    else if (ItemID == FName(TEXT("SunLens")))
    {
        ItemIcon = SunLensIcon;
        ItemName = FText::FromString(TEXT("태양 렌즈"));
        ItemDescription = FText::FromString(
            TEXT("따뜻한 태양빛이 담긴 렌즈를 획득했습니다.")
        );
    }
    else if (ItemID == FName(TEXT("Mirror")))
    {
        ItemIcon = MirrorIcon;
        ItemName = FText::FromString(TEXT("거울"));
        ItemDescription = FText::FromString(
            TEXT("신비로운 마법 거울을 획득했습니다.")
        );
    }
    else
    {
        return;
    }

    // 아이템 이미지와 텍스트 변경
    if (ItemIcon)
    {
        IMG_AcquiredItem->SetBrushFromTexture(ItemIcon, false);
        IMG_AcquiredItem->SetVisibility(ESlateVisibility::Visible);
    }
    else
    {
        IMG_AcquiredItem->SetVisibility(ESlateVisibility::Hidden);
    }

    TXT_ItemName->SetText(ItemName);
    TXT_ItemDescription->SetText(ItemDescription);

    // 화면에 표시
    SetVisibility(ESlateVisibility::Visible);

    // 이전 타이머가 있다면 초기화
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(NotificationTimerHandle);

        // 3초 후 자동으로 숨기기
        World->GetTimerManager().SetTimer(
            NotificationTimerHandle,
            this,
            &UItemNotificationWidgetBase::HideNotification,
            3.0f,
            false
        );
    }
}

void UItemNotificationWidgetBase::HideNotification()
{
    SetVisibility(ESlateVisibility::Collapsed);
}
