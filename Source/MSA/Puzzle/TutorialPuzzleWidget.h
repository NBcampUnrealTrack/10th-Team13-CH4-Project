#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TutorialPuzzleWidget.generated.h"

class ALightEmitter;

UCLASS()
class MSA_API UTutorialPuzzleWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open(ALightEmitter* Emitter);
	void ShowResult(bool bCorrect);

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	void Close();
	void Submit(FName Symbol);
	UFUNCTION() void SelectSwan();
	UFUNCTION() void SelectWhale();
	UFUNCTION() void SelectFox();
	UFUNCTION() void SelectCrown();
	UFUNCTION() void SelectBow();
	UFUNCTION() void SelectSailboat();

	TWeakObjectPtr<ALightEmitter> TargetEmitter;
};
