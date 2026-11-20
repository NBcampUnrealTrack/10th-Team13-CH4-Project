#include "ArukielGraphicsOptionsWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Console.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"

#define LOCTEXT_NAMESPACE "ArukielGraphicsOptions"

namespace
{
	constexpr int32 HighQuality = 2;
	constexpr int32 CustomPresetIndex = 5;

	const FText QualityLabels[] =
	{
		LOCTEXT("Low", "낮음"), LOCTEXT("Medium", "중간"), LOCTEXT("High", "높음"),
		LOCTEXT("Epic", "에픽"), LOCTEXT("Cinematic", "시네마틱")
	};

	const FText FogLabels[] =
	{
		LOCTEXT("FogOff", "끄기"), LOCTEXT("FogMedium", "중간"), LOCTEXT("FogMaximum", "최대")
	};

	struct FQualityRow
	{
		EArukielScalabilityGroup Group;
		FText Label;
	};

	const FQualityRow QualityRows[] =
	{
		{EArukielScalabilityGroup::ViewDistance, LOCTEXT("ViewDistance", "시야 거리")},
		{EArukielScalabilityGroup::AntiAliasing, LOCTEXT("AAQuality", "안티앨리어싱 품질")},
		{EArukielScalabilityGroup::Shadow, LOCTEXT("Shadow", "그림자")},
		{EArukielScalabilityGroup::GlobalIllumination, LOCTEXT("GlobalIllumination", "전역 조명")},
		{EArukielScalabilityGroup::Reflection, LOCTEXT("Reflection", "반사")},
		{EArukielScalabilityGroup::PostProcess, LOCTEXT("PostProcess", "후처리")},
		{EArukielScalabilityGroup::Texture, LOCTEXT("Texture", "텍스처")},
		{EArukielScalabilityGroup::Effects, LOCTEXT("Effects", "이펙트")},
		{EArukielScalabilityGroup::Foliage, LOCTEXT("Foliage", "폴리지")},
		{EArukielScalabilityGroup::Shading, LOCTEXT("Shading", "셰이딩")},
		{EArukielScalabilityGroup::Landscape, LOCTEXT("Landscape", "랜드스케이프")}
	};

#if !UE_BUILD_SHIPPING
	FAutoConsoleCommandWithWorld GraphicsOptionsCommand(
		TEXT("Arukiel.GraphicsOptions"), TEXT("Open the graphics options for a local player."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer)
			{
				return;
			}

			for (FConstPlayerControllerIterator Player = World->GetPlayerControllerIterator(); Player; ++Player)
			{
				APlayerController* Controller = Player->Get();
				if (!Controller || !Controller->IsLocalController() || !Controller->GetLocalPlayer())
				{
					continue;
				}
				if (UGameViewportClient* Viewport = World->GetGameViewport(); Viewport && Viewport->ViewportConsole)
				{
					Viewport->ViewportConsole->FakeGotoState(NAME_None);
				}
				UArukielGraphicsOptionsWidget::OpenGraphicsOptions(Controller);
				break;
			}
		}));
#endif
}

UArukielGraphicsOptionsWidget* UArukielGraphicsOptionsWidget::OpenGraphicsOptions(APlayerController* OwningPlayer,
	UUserWidget* ReturnFocusWidget)
{
	if (!IsValid(OwningPlayer) || !OwningPlayer->IsLocalController() || !OwningPlayer->GetLocalPlayer())
	{
		return nullptr;
	}

	TArray<UUserWidget*> OpenWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(OwningPlayer, OpenWidgets, StaticClass());
	for (UUserWidget* Widget : OpenWidgets)
	{
		if (Widget->IsInViewport() && Widget->GetOwningPlayer() == OwningPlayer)
		{
			return CastChecked<UArukielGraphicsOptionsWidget>(Widget);
		}
	}

	UArukielGraphicsOptionsWidget* Options = CreateWidget<UArukielGraphicsOptionsWidget>(OwningPlayer, StaticClass());
	if (!Options)
	{
		return nullptr;
	}

	Options->ReturnFocus = ReturnFocusWidget;
	Options->bPreviousMouseCursor = OwningPlayer->ShouldShowMouseCursor();
	Options->SetIsFocusable(true);
	Options->AddToViewport(100);
	if (!Options->IsInViewport())
	{
		return nullptr;
	}

	Options->bOwnsInput = true;
	FInputModeUIOnly Input;
	Input.SetWidgetToFocus(Options->TakeWidget());
	OwningPlayer->SetInputMode(Input);
	OwningPlayer->SetShowMouseCursor(true);
	return Options;
}

void UArukielGraphicsOptionsWidget::CloseGraphicsOptions()
{
	if (!IsInViewport())
	{
		return;
	}
	RestoreInput();
	RemoveFromParent();
	OnClosed.Broadcast();
}

void UArukielGraphicsOptionsWidget::RestoreInput()
{
	if (!bOwnsInput)
	{
		return;
	}

	bOwnsInput = false;
	if (APlayerController* Player = GetOwningPlayer())
	{
		if (UUserWidget* ReturnWidget = ReturnFocus.Get(); ReturnWidget && ReturnWidget->IsInViewport())
		{
			FInputModeUIOnly Input;
			Input.SetWidgetToFocus(ReturnWidget->TakeWidget());
			Player->SetInputMode(Input);
		}
		else if (bPreviousMouseCursor)
		{
			Player->SetInputMode(FInputModeGameAndUI());
		}
		else
		{
			Player->SetInputMode(FInputModeGameOnly());
		}
		Player->SetShowMouseCursor(bPreviousMouseCursor);
	}
}

TSharedRef<SWidget> UArukielGraphicsOptionsWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UArukielGraphicsOptionsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (ResolutionBox)
	{
		PopulateOptions();
	}
}

void UArukielGraphicsOptionsWidget::NativeDestruct()
{
	RestoreInput();
	Super::NativeDestruct();
}

FReply UArukielGraphicsOptionsWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape)
	{
		CloseGraphicsOptions();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

UTextBlock* UArukielGraphicsOptionsWidget::MakeText(const FText& Text, int32 Size, bool bBold)
{
	UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo Font = Block->GetFont();
	Font.Size = Size;
	if (bBold)
	{
		Font.TypefaceFontName = TEXT("Bold");
	}
	Block->SetFont(Font);
	Block->SetText(Text);
	return Block;
}

void UArukielGraphicsOptionsWidget::AddRow(UVerticalBox* Container, const FText& Label, UWidget* Control)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Container->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 0, 0, 8));
	UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(MakeText(Label, 17));
	LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LabelSlot->SetVerticalAlignment(VAlign_Center);

	USizeBox* ControlSize = WidgetTree->ConstructWidget<USizeBox>();
	ControlSize->SetWidthOverride(246.0f);
	ControlSize->SetMinDesiredHeight(30.0f);
	ControlSize->SetContent(Control);
	Row->AddChildToHorizontalBox(ControlSize)->SetVerticalAlignment(VAlign_Center);
}

void UArukielGraphicsOptionsWidget::BuildLayout()
{
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Root;

	UBackgroundBlur* Blur = WidgetTree->ConstructWidget<UBackgroundBlur>();
	Blur->SetBlurStrength(12.0f);
	UOverlaySlot* BlurSlot = Root->AddChildToOverlay(Blur);
	BlurSlot->SetHorizontalAlignment(HAlign_Fill);
	BlurSlot->SetVerticalAlignment(VAlign_Fill);
	UBorder* Tint = WidgetTree->ConstructWidget<UBorder>();
	Tint->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.38f));
	Blur->SetContent(Tint);

	UScaleBox* Scale = WidgetTree->ConstructWidget<UScaleBox>();
	Scale->SetStretch(EStretch::ScaleToFit);
	Scale->SetStretchDirection(EStretchDirection::DownOnly);
	UOverlaySlot* ScaleSlot = Root->AddChildToOverlay(Scale);
	ScaleSlot->SetHorizontalAlignment(HAlign_Fill);
	ScaleSlot->SetVerticalAlignment(VAlign_Fill);
	ScaleSlot->SetPadding(FMargin(20.0f));

	USizeBox* PanelSize = WidgetTree->ConstructWidget<USizeBox>();
	PanelSize->SetWidthOverride(560.0f);
	Scale->SetContent(PanelSize);

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetPadding(FMargin(24.0f));
	Panel->SetBrushColor(FLinearColor(0.016f, 0.022f, 0.034f, 0.96f));
	PanelSize->SetContent(Panel);
	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->SetContent(Content);
	Content->AddChildToVerticalBox(MakeText(LOCTEXT("Title", "그래픽 설정"), 27, true))
		->SetPadding(FMargin(0, 0, 0, 20));

	ResolutionBox = WidgetTree->ConstructWidget<UComboBoxString>();
	PresetBox = WidgetTree->ConstructWidget<UComboBoxString>();
	AntiAliasingBox = WidgetTree->ConstructWidget<UComboBoxString>();
	FogBox = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), FName(TEXT("FogQuality")));
	for (const FText& Label : FogLabels)
	{
		FogBox->AddOption(Label.ToString());
	}
	RayTracingBox = WidgetTree->ConstructWidget<UCheckBox>();
	ResolutionBox->SetMaxListHeight(230.0f);
	PresetBox->OnSelectionChanged.AddDynamic(this, &UArukielGraphicsOptionsWidget::OnPresetChanged);
	RayTracingBox->OnCheckStateChanged.AddDynamic(this, &UArukielGraphicsOptionsWidget::OnRayTracingChanged);
	AddRow(Content, LOCTEXT("Resolution", "해상도"), ResolutionBox);
	AddRow(Content, LOCTEXT("Preset", "그래픽 프리셋"), PresetBox);
	AddRow(Content, LOCTEXT("AAMode", "안티앨리어싱 모드"), AntiAliasingBox);
	AddRow(Content, LOCTEXT("FogQuality", "포그"), FogBox);
	AddRow(Content, LOCTEXT("HardwareRayTracing", "하드웨어 레이트레이싱"), RayTracingBox);

	RayTracingHelp = MakeText(FText::GetEmpty(), 13);
	RayTracingHelp->SetAutoWrapText(true);
	RayTracingHelp->SetColorAndOpacity(FSlateColor(FLinearColor(0.71f, 0.77f, 0.86f)));
	Content->AddChildToVerticalBox(RayTracingHelp)->SetPadding(FMargin(0, 0, 0, 8));
	Content->AddChildToVerticalBox(MakeText(LOCTEXT("DetailedQuality", "세부 품질"), 18, true))
		->SetPadding(FMargin(0, 8, 0, 8));

	USizeBox* ScrollSize = WidgetTree->ConstructWidget<USizeBox>();
	ScrollSize->SetHeightOverride(212.0f);
	Content->AddChildToVerticalBox(ScrollSize);
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	ScrollSize->SetContent(Scroll);
	UVerticalBox* QualityList = WidgetTree->ConstructWidget<UVerticalBox>();
	Scroll->AddChild(QualityList);
	for (const FQualityRow& Row : QualityRows)
	{
		UComboBoxString* Box = WidgetTree->ConstructWidget<UComboBoxString>();
		for (const FText& Label : QualityLabels)
		{
			Box->AddOption(Label.ToString());
		}
		Box->OnSelectionChanged.AddDynamic(this, &UArukielGraphicsOptionsWidget::OnQualityChanged);
		QualityBoxes.Add(Box);
		AddRow(QualityList, Row.Label, Box);
	}

	StatusText = MakeText(FText::GetEmpty(), 14);
	StatusText->SetAutoWrapText(true);
	StatusText->SetVisibility(ESlateVisibility::Collapsed);
	Content->AddChildToVerticalBox(StatusText)->SetPadding(FMargin(0, 10, 0, 0));

	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>();
	UVerticalBoxSlot* ButtonsSlot = Content->AddChildToVerticalBox(Buttons);
	ButtonsSlot->SetHorizontalAlignment(HAlign_Right);
	ButtonsSlot->SetPadding(FMargin(0, 16, 0, 0));
	UButton* CloseButton = WidgetTree->ConstructWidget<UButton>();
	CloseButton->SetContent(MakeText(LOCTEXT("Close", "닫기"), 17));
	CloseButton->OnClicked.AddDynamic(this, &UArukielGraphicsOptionsWidget::CloseGraphicsOptions);
	Buttons->AddChildToHorizontalBox(CloseButton)->SetPadding(FMargin(0, 0, 10, 0));
	UButton* ApplyButton = WidgetTree->ConstructWidget<UButton>();
	ApplyButton->SetContent(MakeText(LOCTEXT("Apply", "적용"), 17, true));
	ApplyButton->OnClicked.AddDynamic(this, &UArukielGraphicsOptionsWidget::Apply);
	Buttons->AddChildToHorizontalBox(ApplyButton);
}

void UArukielGraphicsOptionsWidget::PopulateOptions()
{
	TGuardValue<bool> Refreshing(bRefreshing, true);
	PendingSettings = UArukielGraphicsSettings::GetCurrentSettings();

	ResolutionOptions.Reset();
	UArukielGraphicsSettings::GetSupportedResolutions(ResolutionOptions);
	ResolutionOptions.AddUnique(PendingSettings.Resolution);
	ResolutionBox->ClearOptions();
	for (FIntPoint Resolution : ResolutionOptions)
	{
		ResolutionBox->AddOption(FString::Printf(TEXT("%d × %d"), Resolution.X, Resolution.Y));
	}
	ResolutionBox->SetSelectedIndex(ResolutionOptions.IndexOfByKey(PendingSettings.Resolution));

	PresetBox->ClearOptions();
	for (const FText& Label : QualityLabels)
	{
		PresetBox->AddOption(Label.ToString());
	}
	PresetBox->AddOption(LOCTEXT("Custom", "사용자 설정").ToString());

	AntiAliasingBox->ClearOptions();
	AntiAliasingOptions.Reset();
	const auto AddAA = [this](EArukielAntiAliasingMode Mode, const FText& Label)
	{
		AntiAliasingOptions.Add(Mode);
		AntiAliasingBox->AddOption(Label.ToString());
	};
	AddAA(EArukielAntiAliasingMode::Off, LOCTEXT("AAOff", "끄기"));
	AddAA(EArukielAntiAliasingMode::FXAA, FText::FromString(TEXT("FXAA")));
	AddAA(EArukielAntiAliasingMode::TAA, FText::FromString(TEXT("TAA")));
	AddAA(EArukielAntiAliasingMode::TSR, FText::FromString(TEXT("TSR")));
	if (UArukielGraphicsSettings::IsDLSSSupported())
	{
		AddAA(EArukielAntiAliasingMode::DLSSQuality, FText::FromString(TEXT("NVIDIA DLSS Quality")));
		AddAA(EArukielAntiAliasingMode::DLAA, FText::FromString(TEXT("NVIDIA DLAA")));
	}
	const int32 CurrentAA = AntiAliasingOptions.IndexOfByKey(PendingSettings.AntiAliasing);
	AntiAliasingBox->SetSelectedIndex(CurrentAA == INDEX_NONE
		? AntiAliasingOptions.IndexOfByKey(EArukielAntiAliasingMode::TAA) : CurrentAA);

	FogBox->SetSelectedIndex(static_cast<int32>(PendingSettings.FogQuality));
	RayTracingBox->SetIsChecked(PendingSettings.bHardwareRayTracing);
	RayTracingBox->SetIsEnabled(UArukielGraphicsSettings::IsHardwareRayTracingSupported()
		|| PendingSettings.bHardwareRayTracing);
	RefreshSelection();
}

void UArukielGraphicsOptionsWidget::RefreshSelection()
{
	TGuardValue<bool> Refreshing(bRefreshing, true);
	PresetBox->SetSelectedIndex(PendingSettings.Preset == INDEX_NONE ? CustomPresetIndex : PendingSettings.Preset);
	for (int32 Index = 0; Index < QualityBoxes.Num(); ++Index)
	{
		QualityBoxes[Index]->SetSelectedIndex(PendingSettings.GetQuality(QualityRows[Index].Group));
	}
	RayTracingHelp->SetText(RayTracingBox->GetIsEnabled()
		? LOCTEXT("RayTracingMinimum", "그래픽 설정이 높음 이상일 때 사용 가능")
		: LOCTEXT("RayTracingUnavailable", "현재 그래픽 장치에서 하드웨어 레이트레이싱을 사용할 수 없어."));
}

void UArukielGraphicsOptionsWidget::OnPresetChanged(FString, ESelectInfo::Type)
{
	if (bRefreshing)
	{
		return;
	}
	const int32 Selection = PresetBox->GetSelectedIndex();
	if (Selection == CustomPresetIndex)
	{
		PendingSettings.Preset = INDEX_NONE;
	}
	else if (Selection >= 0 && Selection < UE_ARRAY_COUNT(QualityLabels))
	{
		PendingSettings.SetPreset(PendingSettings.bHardwareRayTracing ? FMath::Max(HighQuality, Selection) : Selection);
	}
	SetStatus(FText::GetEmpty());
	RefreshSelection();
}

void UArukielGraphicsOptionsWidget::OnQualityChanged(FString, ESelectInfo::Type)
{
	if (bRefreshing)
	{
		return;
	}
	for (int32 Index = 0; Index < QualityBoxes.Num(); ++Index)
	{
		const int32 Choice = QualityBoxes[Index]->GetSelectedIndex();
		const EArukielScalabilityGroup Group = QualityRows[Index].Group;
		if (Choice != INDEX_NONE && Choice != PendingSettings.GetQuality(Group))
		{
			PendingSettings.SetQuality(Group, PendingSettings.bHardwareRayTracing ? FMath::Max(HighQuality, Choice) : Choice);
			PendingSettings.Preset = INDEX_NONE;
		}
	}
	SetStatus(FText::GetEmpty());
	RefreshSelection();
}

void UArukielGraphicsOptionsWidget::OnRayTracingChanged(bool bEnabled)
{
	if (bRefreshing)
	{
		return;
	}
	PendingSettings.bHardwareRayTracing = bEnabled;
	if (bEnabled && PendingSettings.Preset != INDEX_NONE && PendingSettings.Preset < HighQuality)
	{
		PendingSettings.SetPreset(HighQuality);
	}
	else if (bEnabled)
	{
		for (const FQualityRow& Row : QualityRows)
		{
			if (PendingSettings.GetQuality(Row.Group) < HighQuality)
			{
				PendingSettings.SetQuality(Row.Group, HighQuality);
			}
		}
	}
	SetStatus(FText::GetEmpty());
	RefreshSelection();
}

void UArukielGraphicsOptionsWidget::Apply()
{
	const int32 ResolutionIndex = ResolutionBox->GetSelectedIndex();
	const int32 AntiAliasingIndex = AntiAliasingBox->GetSelectedIndex();
	const int32 FogIndex = FogBox->GetSelectedIndex();
	if (!ResolutionOptions.IsValidIndex(ResolutionIndex) || !AntiAliasingOptions.IsValidIndex(AntiAliasingIndex)
		|| FogIndex < 0 || FogIndex >= UE_ARRAY_COUNT(FogLabels))
	{
		SetStatus(LOCTEXT("SelectionMissing", "해상도, 안티앨리어싱, 포그 설정을 선택해 줘."), true);
		return;
	}
	PendingSettings.Resolution = ResolutionOptions[ResolutionIndex];
	PendingSettings.AntiAliasing = AntiAliasingOptions[AntiAliasingIndex];
	PendingSettings.FogQuality = static_cast<EArukielFogQuality>(FogIndex);
	FText Result;
	const bool bApplied = UArukielGraphicsSettings::ApplySettings(PendingSettings, Result);
	if (bApplied)
	{
		PopulateOptions();
	}
	SetStatus(Result.IsEmpty() && bApplied ? LOCTEXT("Applied", "그래픽 설정을 적용했어.") : Result, !bApplied);
}

void UArukielGraphicsOptionsWidget::SetStatus(const FText& Message, bool bError)
{
	StatusText->SetText(Message);
	StatusText->SetColorAndOpacity(FSlateColor(bError
		? FLinearColor(1.0f, 0.43f, 0.39f) : FLinearColor(0.77f, 0.86f, 0.96f)));
	StatusText->SetVisibility(Message.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
}

#undef LOCTEXT_NAMESPACE
