#pragma once

#include "CoreMinimal.h"
#include "LightReceiver.h"
#include "FinalCrystalBoard.generated.h"

class UCameraComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USphereComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FFinalCrystalCellChanged, int32, NewCell);

USTRUCT(BlueprintType)
struct FFinalCrystalColorState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	bool bVisible = false;

	UPROPERTY(BlueprintReadOnly)
	FLinearColor Color = FLinearColor::Red;
};

UCLASS()
class MSA_API AFinalCrystalBoard : public ALightReceiver
{
	GENERATED_BODY()

public:
	AFinalCrystalBoard();
	virtual void OnConstruction(const FTransform& Transform) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Final Puzzle")
	int32 GetCurrentCell() const { return CurrentCell; }

	UFUNCTION(BlueprintPure, Category = "Final Puzzle|Grid")
	FIntPoint GetCurrentCoordinates() const;

	UFUNCTION(BlueprintPure, Category = "Final Puzzle|Grid")
	bool IsGridLayoutValid() const;

	UFUNCTION(BlueprintPure, Category = "Final Puzzle|Grid")
	bool CanMoveCrystal(FIntPoint CellDelta) const;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle|Grid")
	bool TryMoveCrystal(FIntPoint CellDelta);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Final Puzzle|Grid")
	bool SetCurrentCell(int32 NewCell);

	UPROPERTY(BlueprintAssignable, Category = "Final Puzzle|Grid")
	FFinalCrystalCellChanged OnCellChanged;

	static constexpr int32 GridSide = 4;
	static constexpr int32 CellCount = GridSide * GridSide;
	static bool IsValidCell(int32 Cell) { return Cell >= 0 && Cell < CellCount; }
	bool HasUpdatedLightSample() const;

	UFUNCTION(BlueprintPure, Category = "Final Puzzle")
	FFinalCrystalColorState GetColorState() const { return ColorState; }

	bool IsReceivingFrom(const AActor* Source) const;
	void SetObservedColor(bool bVisible, const FLinearColor& Color);

	UCameraComponent* GetTopViewCamera() const { return TopViewCamera; }
	const UStaticMeshComponent* GetCrystalMesh() const { return ReceiverMesh; }
	const UStaticMeshComponent* GetCrystalStandMesh() const { return CrystalStandMesh; }

protected:
	virtual void BeginPlay() override;

	// 체스판처럼 E로 보는 탑뷰 카메라
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Camera")
	TObjectPtr<UCameraComponent> TopViewCamera;

	// 격자 중앙 위 카메라 높이
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Camera", meta = (ClampMin = "50.0"))
	float TopViewHeight = 400.0f;

	UPROPERTY(EditInstanceOnly, Category = "Final Puzzle|Camera")
	float TopViewYaw = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Final Puzzle")
	TObjectPtr<UStaticMeshComponent> BoardMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Grid")
	TObjectPtr<USceneComponent> CrystalPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Grid")
	TObjectPtr<UStaticMeshComponent> CrystalStandMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Final Puzzle")
	TObjectPtr<USphereComponent> CrystalHitVolume;

	// X는 열, Y는 행
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Grid")
	FVector GridOrigin = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Grid",
		meta = (ClampMin = "0.1"))
	FVector2D CellSpacing = FVector2D(100.0f, 100.0f);

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, ReplicatedUsing = OnRep_CurrentCell, Category = "Final Puzzle",
		meta = (ClampMin = "0", ClampMax = "15"))
	int32 CurrentCell = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Color")
	TObjectPtr<UMaterialInterface> RevealMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Color")
	FName ColorParameter = TEXT("TintColor");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Color")
	FName EmissiveParameter = TEXT("EmissiveColor");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Final Puzzle|Color",
		meta = (ClampMin = "0.0"))
	float GlowStrength = 2.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, ReplicatedUsing = OnRep_ColorState,
		Category = "Final Puzzle|Color")
	FFinalCrystalColorState ColorState;

	UFUNCTION(BlueprintImplementableEvent, Category = "Final Puzzle|Color")
	void OnColorRevealChanged(bool bVisible, FLinearColor Color);

private:
	UFUNCTION()
	void OnRep_CurrentCell();

	void ApplyCellTransform();
	void UpdateTopViewCamera();
	uint64 LastCellChangeFrame = 0;

	UFUNCTION()
	void OnRep_ColorState();

	void ApplyColorState();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> OriginalMaterials;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ColorMaterials;

	bool bMaterialsReady = false;
};
