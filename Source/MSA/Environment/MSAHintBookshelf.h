#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MSAHintBookshelf.generated.h"

class UBoxComponent;

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;
class AConstellationChessBoard;

// 격자 힌트 책장: 몸체 + 책 32권(4단 x 8권). 책 번호 = 단 * 8 + 칸(0~31).
// 기본은 모든 책 BookMaterial, HighlightedBooks만 HighlightMaterial. 서버에서 설정하면 복제됨.
UCLASS()
class MSA_API AMSAHintBookshelf : public AActor
{
	GENERATED_BODY()

public:
	static constexpr int32 NumBooks = 32;

	AMSAHintBookshelf();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostLoad() override;
	virtual void Tick(float DeltaSeconds) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	// 메시·재질 다시 적용(에디터 확인용)
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "HintBookshelf")
	void RefreshBooks();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 강조할 책 번호 설정(서버에서 호출)
	UFUNCTION(BlueprintCallable, Category = "HintBookshelf")
	void SetHighlightedBooks(const TArray<int32>& BookIndices);

	UFUNCTION(BlueprintCallable, Category = "HintBookshelf")
	void ClearHighlights();

	UPROPERTY(EditAnywhere, Category = "HintBookshelf")
	TObjectPtr<UStaticMesh> BodyMesh;

	UPROPERTY(EditAnywhere, Category = "HintBookshelf")
	TObjectPtr<UStaticMesh> InteriorMesh;

	// 32개, 책 번호 순서
	UPROPERTY(EditAnywhere, Category = "HintBookshelf")
	TArray<TObjectPtr<UStaticMesh>> BookMeshes;

	// 책별 상대 위치(cm), BookMeshes와 같은 순서
	UPROPERTY(EditAnywhere, Category = "HintBookshelf")
	TArray<FVector> BookOffsets;

	UPROPERTY(EditAnywhere, Category = "HintBookshelf")
	TObjectPtr<UMaterialInterface> BookMaterial;

	UPROPERTY(EditAnywhere, Category = "HintBookshelf")
	TObjectPtr<UMaterialInterface> HighlightMaterial;

	// 거울세계 배치면 true(조명 채널 1)
	UPROPERTY(EditAnywhere, Category = "HintBookshelf")
	bool bMirrorWorld = false;

	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_HighlightedBooks, Category = "HintBookshelf")
	TArray<int32> HighlightedBooks;

	// 책 한 권의 위·아래를 각각 한 칸으로 표시
	UPROPERTY(EditAnywhere, Category = "HintBookshelf|Answer")
	bool bShowHalfBookAnswer = false;

	UPROPERTY(EditInstanceOnly, Category = "HintBookshelf|Answer")
	TObjectPtr<AConstellationChessBoard> LinkedBoard;

	UPROPERTY(EditAnywhere, Category = "HintBookshelf|Answer")
	TObjectPtr<UMaterialInterface> HalfBookMaterial;

	UPROPERTY(EditAnywhere, Category = "HintBookshelf|Answer")
	FName PreviewPatternId = TEXT("Fox");

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnRep_HighlightedBooks();

	void ApplyAll();
	FName ResolvePattern() const;
	void ApplyAnswer();
	FName LastPatternId;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> HalfBookInstances;

	UPROPERTY(VisibleAnywhere, Category = "HintBookshelf|Answer")
	TObjectPtr<UInstancedStaticMeshComponent> HintConnections;

	UPROPERTY(VisibleAnywhere, Category = "HintBookshelf")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Collision")
	TObjectPtr<UBoxComponent> PawnCollision;

	UPROPERTY(VisibleAnywhere, Category = "HintBookshelf")
	TObjectPtr<UStaticMeshComponent> Interior;

	UPROPERTY(VisibleAnywhere, Category = "HintBookshelf")
	TArray<TObjectPtr<UStaticMeshComponent>> Books;
};
