#include "ArukielCharacter.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Math/RotationMatrix.h"

AArukielCharacter::AArukielCharacter()
{
	PrimaryActorTick.bCanEverTick = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(CameraOffset);
	FirstPersonCamera->bUsePawnControlRotation = true;
}

void AArukielCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	FirstPersonCamera->SetRelativeLocation(CameraOffset);
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

void AArukielCharacter::BeginPlay()
{
	Super::BeginPlay();
	FirstPersonCamera->SetRelativeLocation(CameraOffset);
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

void AArukielCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (!IsLocallyControlled())
	{
		return;
	}

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	APlayerController* LocalController = Cast<APlayerController>(GetController());
	ULocalPlayer* LocalPlayer = LocalController ? LocalController->GetLocalPlayer() : nullptr;
	if (!EnhancedInput || !LocalPlayer || !PlayerMappingContext || !MoveAction || !LookAction)
	{
		UE_LOG(LogTemp, Warning, TEXT("ArukielCharacter: local Enhanced Input or player input assets are missing."));
		return;
	}

	EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AArukielCharacter::Move);
	EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &AArukielCharacter::Look);

	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		InputSubsystem->AddMappingContext(PlayerMappingContext, 0);
	}

	if (APlayerCameraManager* CameraManager = LocalController->PlayerCameraManager)
	{
		CameraManager->ViewPitchMin = FMath::Min(ViewPitchMin, ViewPitchMax);
		CameraManager->ViewPitchMax = FMath::Max(ViewPitchMin, ViewPitchMax);
	}
}

void AArukielCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsLocallyControlled() && PlayerMappingContext)
	{
		if (const APlayerController* LocalController = Cast<APlayerController>(GetController()))
		{
			if (ULocalPlayer* LocalPlayer = LocalController->GetLocalPlayer())
			{
				if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
				{
					InputSubsystem->RemoveMappingContext(PlayerMappingContext);
				}
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AArukielCharacter::Move(const FInputActionValue& Value)
{
	if (!IsLocallyControlled() || !Controller)
	{
		return;
	}

	const FVector2D Input = Value.Get<FVector2D>();
	const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	AddMovementInput(Forward, Input.Y);
	AddMovementInput(Right, Input.X);
}

void AArukielCharacter::Look(const FInputActionValue& Value)
{
	if (!IsLocallyControlled() || !Controller)
	{
		return;
	}

	const FVector2D Input = Value.Get<FVector2D>();
	AddControllerYawInput(Input.X);
	AddControllerPitchInput(Input.Y);
}
