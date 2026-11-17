#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SlateEnums.h"
#include "ArukielGraphicsSettings.h"
#include "ArukielGraphicsOptionsWidget.generated.h"

class APlayerController;
class UCheckBox;
class UComboBoxString;
class UTextBlock;
class UVerticalBox;
class UWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FArukielGraphicsOptionsClosed);

UCLASS()
class MSA_API UArukielGraphicsOptionsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Pass the calling menu as ReturnFocusWidget to return to UI input on close. */
	UFUNCTION(BlueprintCallable, Category = "Arukiel|Graphics")
	static UArukielGraphicsOptionsWidget* OpenGraphicsOptions(APlayerController* OwningPlayer,
		UUserWidget* ReturnFocusWidget = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Arukiel|Graphics")
	void CloseGraphicsOptions();

	UPROPERTY(BlueprintAssignable, Category = "Arukiel|Graphics")
	FArukielGraphicsOptionsClosed OnClosed;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	void BuildLayout();
	UTextBlock* MakeText(const FText& Text, int32 Size, bool bBold = false);
	void AddRow(UVerticalBox* Container, const FText& Label, UWidget* Control);
	void PopulateOptions();
	void RefreshSelection();
	void SetStatus(const FText& Message, bool bError = false);
	void RestoreInput();

	UFUNCTION()
	void OnPresetChanged(FString Option, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void OnQualityChanged(FString Option, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void OnRayTracingChanged(bool bEnabled);

	UFUNCTION()
	void Apply();

	UPROPERTY(Transient)
	TObjectPtr<UComboBoxString> ResolutionBox;

	UPROPERTY(Transient)
	TObjectPtr<UComboBoxString> PresetBox;

	UPROPERTY(Transient)
	TObjectPtr<UComboBoxString> AntiAliasingBox;

	UPROPERTY(Transient)
	TObjectPtr<UComboBoxString> FogBox;

	UPROPERTY(Transient)
	TObjectPtr<UCheckBox> RayTracingBox;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UComboBoxString>> QualityBoxes;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> RayTracingHelp;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StatusText;

	TWeakObjectPtr<UUserWidget> ReturnFocus;
	FArukielGraphicsSettings PendingSettings;
	TArray<FIntPoint> ResolutionOptions;
	TArray<EArukielAntiAliasingMode> AntiAliasingOptions;
	bool bRefreshing = false;
	bool bOwnsInput = false;
	bool bPreviousMouseCursor = false;
};
