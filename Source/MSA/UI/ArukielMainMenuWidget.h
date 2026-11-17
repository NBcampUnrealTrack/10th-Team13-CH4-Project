#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ArukielMainMenuWidget.generated.h"

class UButton;
class UTexture2D;

UCLASS(Abstract, Blueprintable)
class MSA_API UArukielMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	UPROPERTY(EditDefaultsOnly, Category = "Graphics Options")
	TObjectPtr<UTexture2D> GraphicsOptionsIcon;

private:
	void AddGraphicsOptionsButton();

	UFUNCTION()
	void OpenGraphicsOptions();

	UFUNCTION()
	void RestoreGraphicsButtonFocus();

	UPROPERTY(Transient)
	TObjectPtr<UButton> GraphicsOptionsButton;
};
