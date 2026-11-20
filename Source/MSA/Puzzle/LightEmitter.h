#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LightEmitter.generated.h"

class UArrowComponent;
class USceneComponent;
class UStaticMeshComponent;
class ALightReceiver;
class APickupItem;
class APuzzleRewardDrawer;
class AReflectionPuzzleGate;
class AFinalPuzzleController;

UCLASS()
class MSA_API ALightEmitter : public AActor
{
	GENERATED_BODY()
	
public:	
	ALightEmitter();

	virtual void Tick(float DeltaTime) override;

	//장착할 빈 슬롯 또는 떼어낼 렌즈가 있는지 확인
	bool CanInteractWithLens(const FHitResult& Hit) const;
	void InteractWithLens(const FHitResult& Hit);
	void SetSharedLensPuzzle(AFinalPuzzleController* Puzzle);

	UFUNCTION(BlueprintPure, Category = "Light|Lens")
	bool IsLensAttached(int32 SlotIndex) const;

	UFUNCTION(BlueprintPure, Category = "Light|Lens")
	int32 GetAttachedLensCount() const;

	//플레이어가 상호작용을 시작할 때
	void BeginControl();

	//튜토리얼 성공 이벤트에서 서버의 회전 잠금을 해제
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Light|Tutorial")
	void UnlockTutorialAim();
	bool SubmitTutorialSymbol(FName Symbol);

	bool CanControlAim() const { return !bUseTutorialCharge || bTutorialAimUnlocked || bFinalPuzzleManaged; } // final mode ignores M1 aim lock
	void ChargeFromLightMagic();
	void SetTutorialPattern(FName Pattern);
	FName GetTutorialPattern() const { return TutorialAnswer; }

	//플레이어가 상호작용을 끝낼 때
	void EndControl();

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps
	) const override;

	//플레이어의 좌우 입력 전달 (-1: 왼쪽, 0: 정지, 1: 오른쪽)
	void SetTurnInput(float Value);

	// 최종 퍼즐 영사기
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Light|Final Puzzle")
	bool bFinalPuzzleManaged = false;
	// 거울 플레이어 조작 영사기
	bool bFinalMirrorSide = false;
	UFUNCTION(BlueprintPure, Category="Light|Final Puzzle")
	bool IsFinalBeamEnabled() const { return bFinalBeamEnabled; }
	void SetFinalBeamEnabled(bool bEnabled);
	// M4 이후 최종 퍼즐 영사기로 전환
	void EnterFinalPuzzleMode(bool bMirrorSide);
	void LinkFinalAim(ALightEmitter* OtherEmitter, bool bReverseYaw);
	UArrowComponent* GetBeamOrigin() const { return BeamOrigin.Get(); }
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Light|Final Puzzle")
	TObjectPtr<class USphereComponent> FinalLightInput;
protected:
	UPROPERTY(Replicated)
	bool bFinalBeamEnabled = false;
public:
protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light")
	TObjectPtr<UArrowComponent> BeamOrigin;

	//빛의 최대 도달 거리 (단위는 cm)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	float MaxDistance = 10000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	bool bDrawDebug = true;

	//발사 방향 회전 축
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Light|Aim")
	TObjectPtr<USceneComponent> AimPivot;

	// Visual origin in AimPivot space. Zero uses the collision ray origin.
	UPROPERTY(EditInstanceOnly, Category = "Light|Visuals")
	FVector ProjectorVisualOutletOffset = FVector::ZeroVector;

	//좌우 회전 속도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Aim",
		meta = (ClampMin = "0.0"))
	float RotationSpeed = 45.0f;

	//초기 방향을 기준으로 왼쪽으로 최대회전 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Aim",
		meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxLeftAngle = 60.0f;

	//초기 방향을 기준으로 오른쪽으로 최대회전 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Aim",
		meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxRightAngle = 60.0f;

	// 관문 없이 렌즈 사용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Lens")
	bool bEnableStandaloneLensInteraction = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Lens",
		meta = (ClampMin = "1", ClampMax = "3"))
	int32 LensInteractionSlotCount = 3;

	//발사기가 제거될때 목표에 빛 이탈 알림
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	//발사방향 충돌 검사 끝위치 계산
	void UpdateBeam();

	//튜토리얼에 지정된 영사기만 빛 마법으로 On/Off
	UPROPERTY(EditInstanceOnly, Category = "Light|Tutorial")
	bool bUseTutorialCharge = false;

	UPROPERTY(Replicated)
	bool bTutorialBeamActive = false;

	//문양과 실제 서랍을 레벨의 현실 영사기에 지정
	UPROPERTY(EditInstanceOnly, Category = "Light|Tutorial", ReplicatedUsing = OnRep_TutorialPattern)
	FName TutorialAnswer = TEXT("Fox");
	UFUNCTION()
	void OnRep_TutorialPattern();

	UPROPERTY(EditInstanceOnly, Category = "Light|Tutorial")
	TObjectPtr<AActor> TutorialProjectionVisual;

	UPROPERTY(EditInstanceOnly, Category = "Light|Tutorial")
	TObjectPtr<AActor> TutorialDrawer;

	UPROPERTY(EditInstanceOnly, Category = "Light|Tutorial")
	TObjectPtr<APuzzleRewardDrawer> TutorialRewardDrawer;

	UPROPERTY(EditInstanceOnly, Category = "Light|Tutorial")
	FVector TutorialDrawerOpenOffset = FVector(0.0, 30.0, 0.0);

	//서랍이 열릴 때 서버가 생성할 보상과 닫힌 상태에서의 배치 기준
	UPROPERTY(EditInstanceOnly, Category = "Light|Tutorial")
	TSubclassOf<APickupItem> TutorialRewardClass;

	UPROPERTY(EditInstanceOnly, Category = "Light|Tutorial")
	TObjectPtr<AActor> TutorialRewardMarker;

	UPROPERTY(ReplicatedUsing = OnRep_TutorialAimUnlocked)
	bool bTutorialAimUnlocked = false;

	UFUNCTION()
	void OnRep_TutorialAimUnlocked();

	bool bTutorialDrawerOpened = false;

	FTimerHandle TutorialBeamTimer;
	double LastTutorialHitTime = 0.0;
	void ExpireTutorialBeam();
	void StopTutorialBeam();
	TArray<TWeakObjectPtr<AActor>> ProjectorOptics;

	// 두 세계의 영사기가 있는 레벨에서 상대 영사기를 찾습니다.
	ALightEmitter* FindPairedEmitter() const;
	TWeakObjectPtr<ALightEmitter> PairedEmitter;
	// Opposite yaw is the default for the reality and mirror emitters. Final mode can override it.
	bool bReversePairedYaw = true;
	TWeakObjectPtr<AFinalPuzzleController> SharedLensPuzzle;

	//BP에 배치된 렌즈 메시 세 개를 슬롯으로 사용
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> LensSlots;

	UPROPERTY(ReplicatedUsing = OnRep_AttachedLensMask)
	uint8 AttachedLensMask = 0;

	UFUNCTION()
	void OnRep_AttachedLensMask();

	bool AreAllLensesAttached() const;
	int32 FindHitLensSlot(const FHitResult& Hit) const;

	//현재 발사기를 조작중인지 확인
	bool bIsControlled = false;

	//플레이어에게 전달 받은 좌우 입력값
	float TurnInput = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentYaw)
	float CurrentYaw = 0.f;

	UFUNCTION()
	void OnRep_CurrentYaw();

	//입력값과 경과 시간으로 회전
	void UpdateAim(float DeltaTime);

	TWeakObjectPtr<ALightReceiver> PreviousReceiver;

	void UpdateReceiver(ALightReceiver* CurrentReceiver);

	//판정하는 영사기에만 레벨의 퍼즐 액터를 지정합니다.
	UPROPERTY(EditInstanceOnly, Category = "Light|Reflection")
	TObjectPtr<AReflectionPuzzleGate> ReflectionPuzzleGate;

	//거울 연결 
protected:
	//최대 반사 횟수 
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Reflection", meta = (ClampMin = "0", ClampMax = "32"))
	int32 MaxReflections = 8;

	//반사 직후 같은 표면 다시 충돌하기 X
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light|Reflection", meta = (ClampMin = "0.01"))
	float ReflectionOffset = 0.5f;
};
