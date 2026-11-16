
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PickupItem.generated.h"

class UStaticMeshComponent;
class AArukielCharacter;

UCLASS()
class MSA_API APickupItem : public AActor
{
    GENERATED_BODY()

public:
    APickupItem();

    // 서버에서 호출하는 아이템 획득 함수
    bool TryPickup(AArukielCharacter* Character);

    FSimpleMulticastDelegate OnPickedUp;

protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
    TObjectPtr<UStaticMeshComponent> ItemMesh;

    // 블루프린트에서 아이템 종류 설정
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pickup")
    FName ItemID = NAME_None;
};
