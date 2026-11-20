
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InventoryComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInventoryChanged);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class MSA_API UInventoryComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UInventoryComponent();

    // 인벤토리 최대 슬롯 수
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Inventory")
    int32 MaxSlots = 6;

    // 인벤토리에 저장된 아이템 ID 목록
    UPROPERTY(ReplicatedUsing = OnRep_Items, BlueprintReadOnly, Category = "Inventory")
    TArray<FName> Items;

    // 아이템 추가
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    bool AddItem(FName ItemID);

    // 아이템 제거
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    bool RemoveItem(FName ItemID);

    // 아이템 보유 여부 확인
    UFUNCTION(BlueprintPure, Category = "Inventory")
    bool HasItem(FName ItemID) const;

    // 현재 아이템 개수
    UFUNCTION(BlueprintPure, Category = "Inventory")
    int32 GetItemCount() const;

    // 인벤토리 변경 시 발생하는 이벤트
    UPROPERTY(BlueprintAssignable, Category = "Inventory")
    FOnInventoryChanged OnInventoryChanged;

    // 현재 선택한 렌즈 ID (로컬 선택 정보)
    UPROPERTY(BlueprintReadOnly, Category = "Inventory|Lens")
    FName SelectedLensID = NAME_None;

    // 선택한 렌즈 저장
    UFUNCTION(BlueprintCallable, Category = "Inventory|Lens")
    void SetSelectedLens(FName LensID);

    // 선택한 렌즈 가져오기
    UFUNCTION(BlueprintPure, Category = "Inventory|Lens")
    FName GetSelectedLens() const { return SelectedLensID; }

protected:

    virtual void GetLifetimeReplicatedProps(
        TArray<FLifetimeProperty>& OutLifetimeProps
    ) const override;

    // 서버에서 변경된 아이템 목록이 클라이언트에 복제되면 호출
    UFUNCTION()
    void OnRep_Items();

    void BroadcastLocalInventoryChanged();
};
