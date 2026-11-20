#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LightMirror.generated.h"

class APawn;
class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;

//컴포넌트 구분을 위해 사용
class UPrimitiveComponent;

UCLASS()
class MSA_API ALightMirror : public AActor
{
	GENERATED_BODY()
	
public:	
	ALightMirror();

	//입사 방향과 충돌 표면 법선으로 반사 방향 계산 거울 뒷면에서 들어오면 false 반환
	bool CalculateReflection(
		const FVector& IncomingDirection,
		const FVector& SurfaceNormal,
		FVector& OutDirection) const;

	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	bool BeginControl(APawn* Player);
	void EndControl(const APawn* Player);
	void SetRotationInput(const APawn* Player, const FVector2D& Input);
	bool IsControlled() const { return ControllingPawn.IsValid(); }
	//실제로 맞은 부분이 거울인지, 받침대인지 확인
	bool IsMirrorSurface(const UPrimitiveComponent* Component) const;
	bool IsStand(const UPrimitiveComponent* Component) const;

	//현재 거울판이 장착 되어있는지 확인
	bool IsMirrorAttached() const { return bMirrorAttached; }
	void SetMirrorAttached(bool bAttached);
	FVector GetOpticalCenter() const;
	void RecordReflection(const FVector& Origin, const FVector& Direction);
	void GetPrecisionViewRay(FVector& OutOrigin, FVector& OutDirection) const;

protected:
	//거울 액터의 위치와 회전 기준
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<USceneComponent> SceneRoot;

	//실제 충돌 표면
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<UStaticMeshComponent> MirrorMesh;

	//맵에 배치된 초기 회전 저장
	virtual void PostInitializeComponents() override;

	//초당 회전 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror|Control", meta = (ClampMin = "0.0"))
	float RotationSpeed = 45.0f;

	//왼쪽으로 회전할 수 있는 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror|Control", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxLeftAngle = 180.0f;

	//오른쪽으로 회전할 수 있는 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror|Control", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MaxRightAngle = 180.0f;

	//위로 회전 할수 있는 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror|Control", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float MaxUpAngle = 90.0f;

	//아래로 회전 할수 있는 각도
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror|Control", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float MaxDownAngle = 90.0f;

	//끄면 거울판 없이 빈 거치대로 시작(플레이어가 거울 아이템을 끼워야 함)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mirror")
	bool bStartWithMirror = true;

	//YawPivot을 따라 좌우로 회전
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<UStaticMeshComponent> StandMesh;

	//거울판만 상하 회전축
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<USceneComponent> MirrorPivot;

	//아래쪽 회전축, (거치대와 거울판)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mirror")
	TObjectPtr<USceneComponent> YawPivot;

	UFUNCTION(BlueprintImplementableEvent, Category = "Light|Audio")
	void OnMirrorAttachedSound();
private:
	FVector ReflectedRayOrigin = FVector::ZeroVector;
	FVector ReflectedRayDirection = FVector::ZeroVector;
	uint64 LastReflectionFrame = MAX_uint64;

	UPROPERTY(VisibleAnywhere, Category = "Mirror|Collision")
	TObjectPtr<UBoxComponent> StandPawnCollision;

	//조작 여부
	TWeakObjectPtr<APawn> ControllingPawn;

	//좌우 입력 값
	float TurnInput = 0.0f;

	//상하 입력 값
	float UpInput = 0.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Rotation)
	FVector2D RotationAngles = FVector2D::ZeroVector;

	UFUNCTION()
	void OnRep_Rotation();

	//에디터에서 배치한 두 축의 초기 상대 회전을 각각 보존
	FQuat InitialYawRotation = FQuat::Identity;
	FQuat InitialPitchRotation = FQuat::Identity;

	//처음은 거울 장착 (임시)
	UPROPERTY(ReplicatedUsing = OnRep_MirrorAttached)
	bool bMirrorAttached = true;

	UFUNCTION()
	void OnRep_MirrorAttached();

	UFUNCTION(NetMulticast, Reliable)
	void MulticastMirrorAttachedSound();

};
