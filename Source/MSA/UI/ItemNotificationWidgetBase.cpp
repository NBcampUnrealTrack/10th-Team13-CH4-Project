#include "MSA/UI/ItemNotificationWidgetBase.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

namespace
{
    UItemNotificationWidgetBase* FindPresenter(APlayerController* Player)
    {
        if (!Player || !Player->IsLocalController())
        {
            return nullptr;
        }

        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(
            Player, Widgets, UItemNotificationWidgetBase::StaticClass(), true);

        UItemNotificationWidgetBase* Found = nullptr;
        for (UUserWidget* Widget : Widgets)
        {
            if (Widget->GetOwningPlayer() == Player)
            {
                Found = CastChecked<UItemNotificationWidgetBase>(Widget);
                if (Found->IsVisible())
                {
                    break;
                }
            }
        }
        return Found;
    }
}

void UItemNotificationWidgetBase::NotifyLocalPlayers(UWorld* World, const FText& Message)
{
    if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer || Message.IsEmpty())
    {
        return;
    }

    for (auto It = World->GetPlayerControllerIterator(); It; ++It)
    {
        APlayerController* Player = It->Get();
        if (!Player || !Player->GetLocalPlayer())
        {
            continue;
        }

        UItemNotificationWidgetBase* Presenter = FindPresenter(Player);
        if (!Presenter)
        {
            const TSubclassOf<UItemNotificationWidgetBase> WidgetClass = LoadClass<UItemNotificationWidgetBase>(
                nullptr, TEXT("/Game/UI/WBP_ItemNotification.WBP_ItemNotification_C"));
            if (!WidgetClass)
            {
                continue;
            }

            Presenter = CreateWidget<UItemNotificationWidgetBase>(Player, WidgetClass);
            if (!Presenter || !Presenter->AddToPlayerScreen(25))
            {
                continue;
            }
        }
        Presenter->EnqueueMessage(Message);
    }
}

void UItemNotificationWidgetBase::ShowItemNotification(FName ItemID)
{
    static const TMap<FName, FText> Messages = {
        { TEXT("MoonLens"), NSLOCTEXT("ItemNotification", "MoonLens", "달 렌즈 획득") },
        { TEXT("StarLens"), NSLOCTEXT("ItemNotification", "StarLens", "별 렌즈 획득") },
        { TEXT("SunLens"), NSLOCTEXT("ItemNotification", "SunLens", "태양 렌즈 획득") },
        { TEXT("Mirror"), NSLOCTEXT("ItemNotification", "Mirror", "거울 획득") }
    };
    const FText* Message = Messages.Find(ItemID);
    if (!Message)
    {
        return;
    }

    UItemNotificationWidgetBase* Presenter = FindPresenter(GetOwningPlayer());
    (Presenter ? Presenter : this)->EnqueueMessage(*Message);
}

void UItemNotificationWidgetBase::EnqueueMessage(const FText& Message)
{
    if (UWorld* World = GetWorld(); World && TXT_ItemName)
    {
        PendingMessages.Add(Message);
        if (!World->GetTimerManager().IsTimerActive(NotificationTimerHandle))
        {
            ShowNextMessage();
        }
    }
}

void UItemNotificationWidgetBase::ShowNextMessage()
{
    if (PendingMessages.IsEmpty())
    {
        SetVisibility(ESlateVisibility::Collapsed);
        return;
    }

    TXT_ItemName->SetText(PendingMessages[0]);
    PendingMessages.RemoveAt(0);
    SetVisibility(ESlateVisibility::HitTestInvisible);
    GetWorld()->GetTimerManager().SetTimer(
        NotificationTimerHandle, this, &UItemNotificationWidgetBase::ShowNextMessage, 2.4f, false);
}
