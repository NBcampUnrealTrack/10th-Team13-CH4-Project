
#include "PickupItem.h"

#include "ArukielCharacter.h"
#include "MSA/Inventory/InventoryComponent.h"

#include "Components/StaticMeshComponent.h"

APickupItem::APickupItem()
{
    PrimaryActorTick.bCanEverTick = false;

    bReplicates = true;
    SetReplicateMovement(true);

    ItemMesh = CreateDefaultSubobject<UStaticMeshComponent>(
        TEXT("ItemMesh")
    );

    SetRootComponent(ItemMesh);

    ItemMesh->SetCollisionEnabled(
        ECollisionEnabled::QueryOnly
    );

    ItemMesh->SetCollisionResponseToAllChannels(
        ECR_Ignore
    );

    ItemMesh->SetCollisionResponseToChannel(
        ECC_Visibility,
        ECR_Block
    );
}

bool APickupItem::TryPickup(AArukielCharacter* Character)
{
    // 서버에서만 획득 처리
    if (!HasAuthority() || !IsValid(Character))
    {
        return false;
    }

    if (ItemID.IsNone())
    {
        return false;
    }

    UInventoryComponent* Inventory =
        Character->FindComponentByClass<UInventoryComponent>();

    if (!IsValid(Inventory))
    {
        return false;
    }

    // 아이템 추가 성공 시에만 월드 아이템 제거
    if (!Inventory->AddItem(ItemID))
    {
        return false;
    }

    // 바닥에서 Mirror 아이템을 최초 획득했을 때 알림
    if (ItemID == FName(TEXT("Mirror")))
    {
        Character->ClientNotifyMirrorRewardAcquired();
    }

    OnPickedUp.Broadcast();
    Destroy();

    return true;
}
