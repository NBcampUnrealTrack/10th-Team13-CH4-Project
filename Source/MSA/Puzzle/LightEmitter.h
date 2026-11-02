// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LightEmitter.generated.h"

class UArrowComponent;
class USceneComponent;

UCLASS()
class MSA_API ALightEmitter : public AActor
{
	GENERATED_BODY()
	
public:	
	ALightEmitter();

	virtual void Tick(float DeltaTime) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light")
	TObjectPtr<UArrowComponent> BeamOrigin;

	//빛의 최대 도달 거리 (단위는 cm)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	float MaxDistance = 10000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	bool bDrawDebug = true;

private:
	//발사방향 충돌 검사 끝위치 계산
	void UpdateBeam();
};
