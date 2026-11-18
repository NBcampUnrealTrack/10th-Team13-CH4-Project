
#include "MSA/UI/UInventoryWidgetBase.h"
#include "Components/Image.h"
#include "MSA/Inventory/InventoryComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/Texture2D.h"

void UInventoryWidgetBase::NativeConstruct()
{
    Super::NativeConstruct();

    // 위젯을 소유한 플레이어의 인벤토리 가져오기
    APawn* OwningPawn = GetOwningPlayerPawn();

    if (!OwningPawn)
    {
        return;
    }

    InventoryComponent =
        OwningPawn->FindComponentByClass<UInventoryComponent>();

    if (!InventoryComponent)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[InventoryUI] InventoryComponent not found"));
        return;
    }

    // 인벤토리가 변경되면 UI 자동 갱신
    InventoryComponent->OnInventoryChanged.AddUniqueDynamic(
        this,
        &UInventoryWidgetBase::HandleInventoryChanged
    );

    // 처음 위젯이 생성될 때도 갱신
    RefreshInventory();
}

void UInventoryWidgetBase::NativeDestruct()
{
    // 위젯이 제거될 때 이벤트 연결 해제
    if (InventoryComponent)
    {
        InventoryComponent->OnInventoryChanged.RemoveDynamic(
            this,
            &UInventoryWidgetBase::HandleInventoryChanged
        );
    }

    Super::NativeDestruct();
}

void UInventoryWidgetBase::HandleInventoryChanged()
{
    RefreshInventory();

    // 선택한 렌즈가 더 이상 인벤토리에 없으면 선택 해제
    if (SelectedLensID != NAME_None)
    {
        if (!InventoryComponent ||
            !InventoryComponent->Items.Contains(SelectedLensID))
        {
            SelectedLensID = NAME_None;
            SelectedLensSlotIndex = INDEX_NONE;
        }
        else
        {
            // 아이템 순서가 변경되었다면 슬롯 번호 갱신
            SelectedLensSlotIndex =
                InventoryComponent->Items.Find(SelectedLensID);
        }
    }

    if (InventoryComponent)
    {
        InventoryComponent->SetSelectedLens(SelectedLensID);
    }

    OnLensSelectionChanged();
}

UTexture2D* UInventoryWidgetBase::GetItemIcon(FName ItemID) const
{
    if (ItemID == FName(TEXT("MoonLens")))
    {
        return MoonLensIcon;
    }

    if (ItemID == FName(TEXT("StarLens")))
    {
        return StarLensIcon;
    }

    if (ItemID == FName(TEXT("SunLens")))
    {
        return SunLensIcon;
    }

    // 거울 3개는 동일한 아이콘 사용
    if (ItemID == FName(TEXT("Mirror")))
    {
        return MirrorIcon;
    }

    return nullptr;
}

void UInventoryWidgetBase::RefreshInventory()
{
    if (!InventoryComponent)
    {
        return;
    }

    // 블루프린트에 배치된 이미지 6개
    UImage* Slots[] =
    {
        IMG_ItemSlot_01,
        IMG_ItemSlot_02,
        IMG_ItemSlot_03,
        IMG_ItemSlot_04,
        IMG_ItemSlot_05,
        IMG_ItemSlot_06
    };

    const TArray<FName>& Items = InventoryComponent->Items;

    for (int32 Index = 0; Index < 6; ++Index)
    {
        UImage* ItemSlot = Slots[Index];

        if (!ItemSlot)
        {
            continue;
        }

        // 해당 슬롯에 아이템이 없으면 숨김
        if (!Items.IsValidIndex(Index))
        {
            ItemSlot->SetVisibility(ESlateVisibility::Hidden);
            continue;
        }

        // 아이템 ID에 맞는 아이콘 가져오기
        UTexture2D* Icon = GetItemIcon(Items[Index]);

        if (Icon)
        {
            ItemSlot->SetBrushFromTexture(Icon, false);
            ItemSlot->SetVisibility(ESlateVisibility::Visible);
        }
        else
        {
            // 등록되지 않은 아이템은 숨김
            ItemSlot->SetVisibility(ESlateVisibility::Hidden);
        }
    }
}

FName UInventoryWidgetBase::GetItemIDAtSlot(int32 SlotIndex) const
{
    if (!InventoryComponent ||
        !InventoryComponent->Items.IsValidIndex(SlotIndex))
    {
        return NAME_None;
    }

    return InventoryComponent->Items[SlotIndex];
}

void UInventoryWidgetBase::SelectLensByIndex(int32 SlotIndex)
{
    const FName ItemID = GetItemIDAtSlot(SlotIndex);

    // 렌즈가 아닌 아이템은 선택하지 않음
    if (ItemID != TEXT("StarLens") &&
        ItemID != TEXT("MoonLens") &&
        ItemID != TEXT("SunLens"))
    {
        return;
    }

    SelectedLensID = ItemID;
    SelectedLensSlotIndex = SlotIndex;

    // 선택한 렌즈를 인벤토리 컴포넌트에도 저장
    if (InventoryComponent)
    {
        InventoryComponent->SetSelectedLens(SelectedLensID);
    }

    OnLensSelectionChanged();

    UE_LOG(LogTemp, Log,
        TEXT("[InventoryUI] Selected Lens: %s"),
        *SelectedLensID.ToString());
}

void UInventoryWidgetBase::ClearLensSelection()
{
    SelectedLensID = NAME_None;
    SelectedLensSlotIndex = INDEX_NONE;

    if (InventoryComponent)
    {
        InventoryComponent->SetSelectedLens(NAME_None);
    }

    OnLensSelectionChanged();
}