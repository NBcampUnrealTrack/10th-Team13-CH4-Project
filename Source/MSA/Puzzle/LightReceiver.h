#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LightReceiver.generated.h"

class USceneComponent;
class UStaticMeshComponent;

UCLASS()
class MSA_API ALightReceiver : public AActor
{
	GENERATED_BODY()
	
public:
	ALightReceiver();

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps
	) const override;

	//발사기가 비추기 시작 및 벗어날때 호출
	void SetLightSource(AActor* Source, bool bReceiving);

protected:
  UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Receiver")
  TObjectPtr<USceneComponent> SceneRoot;

  //빛의 충돌 검사 메시
  UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Receiver")
  TObjectPtr<UStaticMeshComponent> ReceiverMesh;

  UPROPERTY(ReplicatedUsing = OnRep_IsActive, VisibleAnywhere,
	  BlueprintReadOnly, Category = "Receiver")
  bool bIsActive = false;

  UFUNCTION()
  void OnRep_IsActive();

  //연출 이벤트
  UFUNCTION(BlueprintImplementableEvent, Category = "Receiver",
    meta = (DisplayName = "On Activation Changed"))
  void OnActivationChanged(bool bNewActive);

public:
  TSet<TWeakObjectPtr<AActor>> LightSources;

};
