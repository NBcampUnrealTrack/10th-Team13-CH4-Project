
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UInventoryWidgetBase.generated.h"

class UImage;
class UTexture2D;
class UInventoryComponent;

UCLASS()
class MSA_API UInventoryWidgetBase : public UUserWidget
{
    GENERATED_BODY()

public:
    // 인벤토리 UI 갱신
    UFUNCTION(BlueprintCallable, Category = "Inventory")
    void RefreshInventory();

    // 지정한 인벤토리 슬롯의 아이템 ID 반환
    UFUNCTION(BlueprintPure, Category = "Inventory")
    FName GetItemIDAtSlot(int32 SlotIndex) const;

    // 인벤토리 슬롯을 클릭했을 때 호출
    UFUNCTION(BlueprintCallable, Category = "Inventory|Lens")
    void SelectLensByIndex(int32 SlotIndex);

    // 현재 선택한 렌즈 ID
    UPROPERTY(BlueprintReadOnly, Category = "Inventory|Lens")
    FName SelectedLensID = NAME_None;

    UPROPERTY(BlueprintReadOnly, Category = "Inventory|Lens")
    int32 SelectedLensSlotIndex = INDEX_NONE;

    UFUNCTION(BlueprintImplementableEvent, Category = "Inventory|Lens")
    void OnLensSelectionChanged();

    UFUNCTION(BlueprintCallable, Category = "Inventory|Lens")
    void ClearLensSelection();

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    // 기존 WBP_Inventory의 이미지 위젯 연결
    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> IMG_ItemSlot_01;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> IMG_ItemSlot_02;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> IMG_ItemSlot_03;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> IMG_ItemSlot_04;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> IMG_ItemSlot_05;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> IMG_ItemSlot_06;

    // 아이콘은 블루프린트에서 지정
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Inventory|Icons")
    TObjectPtr<UTexture2D> MoonLensIcon;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Inventory|Icons")
    TObjectPtr<UTexture2D> StarLensIcon;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Inventory|Icons")
    TObjectPtr<UTexture2D> SunLensIcon;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Inventory|Icons")
    TObjectPtr<UTexture2D> MirrorIcon;

private:
    UPROPERTY(Transient)
    TObjectPtr<UInventoryComponent> InventoryComponent;

    UTexture2D* GetItemIcon(FName ItemID) const;

    UFUNCTION()
    void HandleInventoryChanged();
};
