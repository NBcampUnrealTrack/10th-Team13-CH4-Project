// Fill out your copyright notice in the Description page of Project Settings.


#include "LightMirror.h"

// Sets default values
ALightMirror::ALightMirror()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

}

// Called when the game starts or when spawned
void ALightMirror::BeginPlay()
{
	Super::BeginPlay();
	
}

// Called every frame
void ALightMirror::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

