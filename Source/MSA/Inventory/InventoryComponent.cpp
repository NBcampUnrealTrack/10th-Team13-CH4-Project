
#include "MSA/Inventory/InventoryComponent.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/Pawn.h"

UInventoryComponent::UInventoryComponent(){

    PrimaryComponentTick.bCanEverTick = false;

    // 컴포넌트 네트워크 복제 활성화
    SetIsReplicatedByDefault(true);
}

bool UInventoryComponent::AddItem(FName ItemID){

    // 서버에서만 아이템 변경 가능
    if (!GetOwner() || !GetOwner()->HasAuthority()){
        return false;
    }

    // 잘못된 아이템 ID 확인
    if (ItemID.IsNone()){
        return false;
    }

    // 인벤토리가 가득 찼는지 확인
    if (Items.Num() >= MaxSlots){
        return false;
    }

    Items.Add(ItemID);

    BroadcastLocalInventoryChanged();

    return true;
}

bool UInventoryComponent::RemoveItem(FName ItemID){

    // 서버에서만 아이템 변경 가능
    if (!GetOwner() || !GetOwner()->HasAuthority()){
        return false;
    }

    // 해당 아이템이 없으면 실패
    if (!Items.Contains(ItemID)){
        return false;
    }

    Items.RemoveSingle(ItemID);

    BroadcastLocalInventoryChanged();

    return true;
}

bool UInventoryComponent::HasItem(FName ItemID) const{
    return Items.Contains(ItemID);
}

int32 UInventoryComponent::GetItemCount() const{
    return Items.Num();
}

void UInventoryComponent::OnRep_Items()
{
    BroadcastLocalInventoryChanged();
}

void UInventoryComponent::BroadcastLocalInventoryChanged()
{
    const APawn* Pawn = Cast<APawn>(GetOwner());
    if (!Pawn || Pawn->IsLocallyControlled())
    {
        OnInventoryChanged.Broadcast();
    }
}

void UInventoryComponent::SetSelectedLens(FName LensID)
{
    if (LensID != TEXT("StarLens") &&
        LensID != TEXT("MoonLens") &&
        LensID != TEXT("SunLens"))
    {
        SelectedLensID = NAME_None;
        return;
    }

    if (!HasItem(LensID))
    {
        SelectedLensID = NAME_None;
        return;
    }

    SelectedLensID = LensID;
}

void UInventoryComponent::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty>& OutLifetimeProps
) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME_CONDITION(UInventoryComponent, Items, COND_OwnerOnly);
}
