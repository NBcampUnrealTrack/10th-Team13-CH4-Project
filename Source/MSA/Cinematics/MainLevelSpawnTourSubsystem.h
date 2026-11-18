#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "MainLevelSpawnTourSubsystem.generated.h"

class AArukielCharacter;
class ACameraActor;
class AHUD;
class APlayerController;
class APawn;
class UUserWidget;

/** Plays each local player's opening camera tour on MainLevel after possession. */
UCLASS()
class UMainLevelSpawnTourSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;

private:
    struct FIntroInputHold
    {
        TWeakObjectPtr<APlayerController> Controller;
        TWeakObjectPtr<APawn> Pawn;
        TMap<TWeakObjectPtr<UUserWidget>, ESlateVisibility> HiddenWidgets;
        bool bControllerInput = false;
        bool bPawnInput = false;
    };

    struct FTour
    {
        TWeakObjectPtr<APlayerController> Controller;
        TWeakObjectPtr<AArukielCharacter> Character;
        TWeakObjectPtr<ACameraActor> Camera;
        TWeakObjectPtr<AHUD> HiddenHUD;
        TMap<TWeakObjectPtr<UUserWidget>, ESlateVisibility> HiddenWidgets;
        float Elapsed = 0.0f;
        bool bMirror = false;
        bool bAutoManageCamera = false;
        bool bClientSimulatingViewTarget = false;
        bool bRestoreControllerInput = false;
        bool bRestoreCharacterInput = false;
    };

    void BeginTour(APlayerController& Controller, AArukielCharacter& Character, bool bMirror);
    void UpdateCamera(const FTour& Tour, float DeltaTime) const;
    void FinishTour(const FTour& Tour, bool bCompleted) const;
    void HoldIntroInput(APlayerController& Controller);
    void ReleaseIntroInput(APlayerController& Controller);
    bool IsRoleDecorReady(bool bMirror) const;

    TArray<FTour> ActiveTours;
    TArray<FIntroInputHold> IntroInputHolds;
    TSet<TWeakObjectPtr<APlayerController>> StartedControllers;
};
