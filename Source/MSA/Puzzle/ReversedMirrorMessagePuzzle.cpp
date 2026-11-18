#include "ReversedMirrorMessagePuzzle.h"

#include "../Player/ArukielCharacter.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BoxComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	AStaticMeshActor* FindNearestProp(UWorld* World, FName MeshName, const FVector& Origin, double Range)
	{
		AStaticMeshActor* Closest = nullptr;
		double ClosestDistance = FMath::Square(Range);
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			const UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
			if (!Mesh || Mesh->GetFName() != MeshName)
			{
				continue;
			}

			const double Distance = FVector::DistSquared(Origin, It->GetActorLocation());
			if (Distance < ClosestDistance)
			{
				ClosestDistance = Distance;
				Closest = *It;
			}
		}
		return Closest;
	}
}

UReversedMirrorClueView::UReversedMirrorClueView(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> Document(
		TEXT("/Game/UI/UITexture/Remake/T_Capture_DocumentBook.T_Capture_DocumentBook"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Symbol(
		TEXT("/Game/UI/UITexture/Remake/T_Capture_SymbolBook.T_Capture_SymbolBook"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> DocumentHint(
		TEXT("/Game/UI/UITexture/Remake/rhint1.rhint1"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> SymbolHint(
		TEXT("/Game/UI/UITexture/Remake/rhint2.rhint2"));
	DocumentCapture = Document.Object;
	SymbolCapture = Symbol.Object;
	DocumentInscription = DocumentHint.Object;
	SymbolInscription = SymbolHint.Object;
}

TSharedRef<SWidget> UReversedMirrorClueView::RebuildWidget()
{
	if (Content)
	{
		return Content->TakeWidget();
	}
	if (BookOwner.IsValid() && WidgetTree && !WidgetTree->RootWidget)
	{
		UScaleBox* Scale = WidgetTree->ConstructWidget<UScaleBox>();
		Scale->SetStretch(EStretch::ScaleToFit);
		WidgetTree->RootWidget = Scale;
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetWidthOverride(1920.0f);
		Size->SetHeightOverride(1080.0f);
		Scale->AddChild(Size);
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		Size->AddChild(Canvas);

		UImage* Background = WidgetTree->ConstructWidget<UImage>();
		Background->SetBrushFromTexture(bShowReversal ? DocumentCapture.Get() : SymbolCapture.Get());
		UCanvasPanelSlot* BackgroundSlot = Canvas->AddChildToCanvas(Background);
		BackgroundSlot->SetAnchors(FAnchors(0, 0, 1, 1));
		BackgroundSlot->SetOffsets(FMargin(0));

		// Draw only the existing printed clue over the original, unadjusted screenshot.
		const FVector2f Min = bShowReversal ? FVector2f(0.33f, 0.30f) : FVector2f(0.32f, 0.29f);
		const FVector2f Max = bShowReversal ? FVector2f(0.68f, 0.64f) : FVector2f(0.67f, 0.61f);
		UImage* Printing = WidgetTree->ConstructWidget<UImage>();
		FSlateBrush Brush;
		Brush.SetResourceObject(bShowReversal ? DocumentInscription.Get() : SymbolInscription.Get());
		Brush.SetUVRegion(FBox2f(Min, Max));
		Printing->SetBrush(Brush);
		UCanvasPanelSlot* PrintSlot = Canvas->AddChildToCanvas(Printing);
		PrintSlot->SetAnchors(FAnchors(Min.X, Min.Y, Max.X, Max.Y));
		PrintSlot->SetOffsets(FMargin(0));
	}
	return Super::RebuildWidget();
}

bool UReversedMirrorClueView::OpenCapturedBook(AArukielCharacter* Character, bool bReversal)
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC || !Character || (bReversal ? !DocumentCapture || !DocumentInscription : !SymbolCapture || !SymbolInscription))
	{
		return false;
	}
	BookOwner = Character;
	bShowReversal = bReversal;
	SetIsFocusable(true);
	if (!AddToPlayerScreen(50))
	{
		return false;
	}
	FInputModeUIOnly Input;
	Input.SetWidgetToFocus(TakeWidget());
	PC->SetInputMode(Input);
	PC->SetShowMouseCursor(false);
	return true;
}

void UReversedMirrorClueView::Close()
{
	RemoveFromParent();
	BookOwner.Reset();
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
}

FReply UReversedMirrorClueView::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() != EKeys::E && Event.GetKey() != EKeys::Escape)
	{
		return Super::NativeOnPreviewKeyDown(Geometry, Event);
	}

	if (!Event.IsRepeat())
	{
		if (AArukielCharacter* Character = BookOwner.Get())
		{
			Character->RequestStopInspect();
		}
		else
		{
			Close();
		}
	}
	return FReply::Handled();
}

AReversedMirrorMessagePuzzle::AReversedMirrorMessagePuzzle()
{
	CorrectAnswer = TEXT("BOOK");
	static ConstructorHelpers::FObjectFinder<UTexture2D> PuzzleHint(
		TEXT("/Game/UI/UITexture/Hint/WBP_Puzzle5.WBP_Puzzle5"));
	ClueTexture = PuzzleHint.Object;
}

void AReversedMirrorMessagePuzzle::BeginPlay()
{
	Super::BeginPlay();

	Cabinet = FindNearestProp(GetWorld(), TEXT("SM_TLF_S2CabinetBasePivot"), GetActorLocation(), 400.0);

	const auto AlignBox = [](UBoxComponent* Box, const AStaticMeshActor* Prop, double Margin)
	{
		if (!Prop)
		{
			Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			return;
		}

		const FBoxSphereBounds& Bounds = Prop->GetStaticMeshComponent()->Bounds;
		Box->SetWorldLocationAndRotation(Bounds.Origin, FRotator::ZeroRotator);
		Box->SetWorldScale3D(FVector::OneVector);
		Box->SetBoxExtent(Bounds.BoxExtent + FVector(Margin));
	};

	// Levels with tagged hint books use the character's inspection interaction.
	if (RealityInteractionBox->IsQueryCollisionEnabled())
	{
		Lectern = FindNearestProp(GetWorld(), TEXT("SM_MP03_Lectern"), GetActorLocation(), TNumericLimits<float>::Max());
		if (Lectern.IsValid())
		{
			Book = FindNearestProp(GetWorld(), TEXT("SM_MP03_OpenBook_Blank"), Lectern->GetActorLocation(), 150.0);
		}
		AlignBox(RealityInteractionBox, Lectern.Get(), 12.0);
	}
	AlignBox(MirrorInteractionBox, Cabinet.Get(), 8.0);

	if (Cabinet.IsValid())
	{
		Drawer = FindNearestProp(GetWorld(), TEXT("SM_TLF_S2Drawer"), Cabinet->GetActorLocation(), 150.0);
	}

	if (Drawer.IsValid())
	{
		const UStaticMeshComponent* CabinetMesh = Cabinet->GetStaticMeshComponent();
		const UStaticMeshComponent* DrawerMesh = Drawer->GetStaticMeshComponent();
		const FVector CenterDelta = DrawerMesh->Bounds.Origin - CabinetMesh->Bounds.Origin;
		const FVector Forward = Cabinet->GetActorForwardVector();
		const FVector Right = Cabinet->GetActorRightVector();
		const double ForwardDistance = FVector::DotProduct(Forward, CenterDelta);
		const double RightDistance = FVector::DotProduct(Right, CenterDelta);
		const FVector OpenDirection = FMath::Abs(ForwardDistance) >= FMath::Abs(RightDistance)
			? Forward * (ForwardDistance >= 0.0 ? 1.0 : -1.0)
			: Right * (RightDistance >= 0.0 ? 1.0 : -1.0);
		const double Travel = FVector::DotProduct(DrawerMesh->Bounds.BoxExtent, OpenDirection.GetAbs());
		DrawerOpenLocation = Drawer->GetActorLocation() + OpenDirection * Travel;
		Drawer->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	}
	else
	{
		MirrorInteractionBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (IsSolved())
	{
		ApplySolvedState();
	}
}

AReversedMessagePuzzle* AReversedMirrorMessagePuzzle::FindInteractionTarget(UWorld* World, const FHitResult& Hit)
{
	AReversedMessagePuzzle* HitPuzzle = Cast<AReversedMessagePuzzle>(Hit.GetActor());
	if (Cast<AReversedMirrorMessagePuzzle>(HitPuzzle) || !Hit.bBlockingHit)
	{
		return HitPuzzle;
	}

	for (TActorIterator<AReversedMirrorMessagePuzzle> It(World); It; ++It)
	{
		if (It->MatchesInteraction(Hit, true) || It->MatchesInteraction(Hit, false))
		{
			return *It;
		}
	}
	return HitPuzzle;
}

bool AReversedMirrorMessagePuzzle::MatchesInteraction(const FHitResult& Hit, bool bShowClue) const
{
	const AStaticMeshActor* Prop = bShowClue ? Lectern.Get() : Cabinet.Get();
	const UBoxComponent* Box = bShowClue ? RealityInteractionBox.Get() : MirrorInteractionBox.Get();
	return Prop && (bShowClue || Drawer.IsValid()) &&
		(Hit.GetComponent() == Box || Hit.GetActor() == Prop ||
		 (Hit.GetActor() == (bShowClue ? Book.Get() : Drawer.Get())) ||
		 (Cast<AReversedMessagePuzzle>(Hit.GetActor()) && Box->Bounds.GetBox().IsInsideOrOn(Hit.ImpactPoint)));
}

bool AReversedMirrorMessagePuzzle::OpenClue(APlayerController* PlayerController) const
{
	const TSubclassOf<UUserWidget> WidgetClass = LoadClass<UUserWidget>(
		nullptr, TEXT("/Game/UI/WBP_BookshelfClue.WBP_BookshelfClue_C"));
	UUserWidget* Widget = WidgetClass && PlayerController ? CreateWidget<UUserWidget>(PlayerController, WidgetClass) : nullptr;
	if (!Widget)
	{
		return false;
	}

	UReversedMirrorClueView* View = CreateWidget<UReversedMirrorClueView>(PlayerController);
	if (!View)
	{
		return false;
	}

	View->SetContent(Widget);
	View->SetIsFocusable(true);
	if (!View->AddToPlayerScreen(50))
	{
		return false;
	}

	UTextBlock* Clue = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("TextClue")));
	UCanvasPanel* Canvas = Clue ? Cast<UCanvasPanel>(Clue->GetParent()) : nullptr;
	UTexture2D* HintTexture = ClueTexture
		? ClueTexture.Get() : GetDefault<AReversedMirrorMessagePuzzle>()->ClueTexture.Get();
	if (Canvas && HintTexture)
	{
		Clue->SetVisibility(ESlateVisibility::Collapsed);
		UImage* Image = NewObject<UImage>(Widget);
		Image->SetBrushFromTexture(HintTexture, true);
		UScaleBox* ImageFrame = NewObject<UScaleBox>(Widget);
		ImageFrame->SetStretch(EStretch::ScaleToFit);
		ImageFrame->AddChild(Image);
		UCanvasPanelSlot* ImageSlot = Canvas->AddChildToCanvas(ImageFrame);
		ImageSlot->SetAnchors(FAnchors(0.08f, 0.1f, 0.92f, 0.9f));
		ImageSlot->SetOffsets(FMargin(0.0f));
		ImageSlot->SetZOrder(1);
	}
	else if (Clue)
	{
		Clue->SetText(FText::FromString(CorrectAnswer));
		Clue->SetRenderTransformPivot(FVector2D(0.5, 0.5));
		Clue->SetRenderScale(FVector2D(-1.0, 1.0));
	}

	FInputModeUIOnly Input;
	Input.SetWidgetToFocus(View->TakeWidget());
	PlayerController->SetInputMode(Input);
	PlayerController->SetShowMouseCursor(true);
	return true;
}

// 복제된 정답 상태로 각 화면의 서랍 위치를 맞춤.
void AReversedMirrorMessagePuzzle::ApplySolvedState()
{
	if (Drawer.IsValid())
	{
		Drawer->SetActorLocation(DrawerOpenLocation);
	}
}
