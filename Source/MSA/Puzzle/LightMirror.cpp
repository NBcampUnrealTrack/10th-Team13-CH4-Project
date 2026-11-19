#include "LightMirror.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"

ALightMirror::ALightMirror()
{
	PrimaryActorTick.bCanEverTick = true;
  bReplicates = true;

  SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
  SetRootComponent(SceneRoot);

  //거치대의 좌우 회전축
  YawPivot = CreateDefaultSubobject<USceneComponent>(TEXT("YawPivot"));
  YawPivot->SetupAttachment(SceneRoot);
  YawPivot->SetMobility(EComponentMobility::Movable);

  StandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StandMesh"));
  StandMesh->SetupAttachment(YawPivot);
  StandPawnCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("StandPawnCollision"));
  StandPawnCollision->SetupAttachment(StandMesh);
  StandPawnCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
  StandPawnCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
  StandPawnCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
  StandPawnCollision->SetGenerateOverlapEvents(false);
  StandMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
  StandMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
  StandMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

  //거울판의 위치와 방향을 바꾸는 회전축
  MirrorPivot = CreateDefaultSubobject<USceneComponent>(TEXT("MirrorPivot"));
  MirrorPivot->SetupAttachment(YawPivot);
  MirrorPivot->SetMobility(EComponentMobility::Movable);

  MirrorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MirrorMesh"));
  MirrorMesh->SetupAttachment(MirrorPivot);
  SceneRoot->SetMobility(EComponentMobility::Movable);
  MirrorMesh->SetMobility(EComponentMobility::Movable);

  //광선 충돌검사에 사용
  MirrorMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
  MirrorMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
  MirrorMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

}

bool ALightMirror::CalculateReflection(const FVector& IncomingDirection, const FVector& SurfaceNormal, FVector& OutDirection) const
{
  OutDirection = FVector::ZeroVector;

  //분리된 거울은 빛을 반사 X
  if (!bMirrorAttached)
  {
    return false;
  }

  const FVector MirrorFront = MirrorPivot->GetForwardVector();
  const FVector Incoming = IncomingDirection.GetSafeNormal();
  const FVector Normal = SurfaceNormal.GetSafeNormal();

  //잘못된 방향은 계산하지 않음
  if (Incoming.IsNearlyZero() || Normal.IsNearlyZero())
  {
    return false;
  }

  //내적이 0이상이면 뒷면 또는 옆으로 들어온것으로 처리, 앞면으로 들어오면 반대로 이동
  if (FVector::DotProduct(Incoming, MirrorFront) >= KINDA_SMALL_NUMBER)
  {
    return false;
  }

  //얇은 판의 옆면에 맞았을 때 반사되는 것을 방지
  if (FVector::DotProduct(Normal, MirrorFront) < 0.95f)
  {
    return false;
  }

  // 반사 공식: R = D - 2(D·N)N, D는 입사 방향, N은 표면 법선
  OutDirection = (
    Incoming
    - 2.0f * FVector::DotProduct(Incoming, MirrorFront) * MirrorFront
    ).GetSafeNormal();

  return true;
}

FVector ALightMirror::GetOpticalCenter() const
{
  return MirrorMesh->Bounds.Origin;
}

void ALightMirror::RecordReflection(const FVector& Origin, const FVector& Direction)
{
  if (LastReflectionFrame != GFrameCounter)
  {
    ReflectedRayOrigin = Origin;
    ReflectedRayDirection = Direction;
    LastReflectionFrame = GFrameCounter;
  }
}

void ALightMirror::GetPrecisionViewRay(FVector& OutOrigin, FVector& OutDirection) const
{
  if (LastReflectionFrame <= GFrameCounter && GFrameCounter - LastReflectionFrame <= 1)
  {
    OutOrigin = ReflectedRayOrigin;
    OutDirection = ReflectedRayDirection;
    return;
  }

  OutOrigin = GetOpticalCenter();
  OutDirection = MirrorPivot->GetForwardVector();
}

void ALightMirror::Tick(float DeltaTime)
{
  Super::Tick(DeltaTime);
  if (!HasAuthority() || !bMirrorAttached || !IsControlled())
  {
    return;
  }

  const FVector2D NextAngles(
    FMath::Clamp(RotationAngles.X + TurnInput * RotationSpeed * DeltaTime, -MaxLeftAngle, MaxRightAngle),
    FMath::Clamp(RotationAngles.Y + UpInput * RotationSpeed * DeltaTime, -MaxDownAngle, MaxUpAngle));
  if (NextAngles == RotationAngles)
  {
    return;
  }

  RotationAngles = NextAngles;
  OnRep_Rotation();
}

void ALightMirror::OnRep_Rotation()
{
  const FQuat LocalYaw = FRotator(0.0f, RotationAngles.X, 0.0f).Quaternion();
  const FQuat LocalPitch = FRotator(RotationAngles.Y, 0.0f, 0.0f).Quaternion();

  YawPivot->SetRelativeRotation(InitialYawRotation * LocalYaw);
  MirrorPivot->SetRelativeRotation(InitialPitchRotation * LocalPitch);
}

bool ALightMirror::BeginControl(APawn* Player)
{
  if (!HasAuthority() || !IsValid(Player) || !bMirrorAttached || IsControlled())
  {
    return false;
  }

  ControllingPawn = Player;
  TurnInput = 0.0f;
  UpInput = 0.0f;
  return true;
}

void ALightMirror::EndControl(const APawn* Player)
{
  if (ControllingPawn.Get() == Player)
  {
    ControllingPawn.Reset();
    TurnInput = 0.0f;
    UpInput = 0.0f;
  }
}

void ALightMirror::SetRotationInput(const APawn* Player, const FVector2D& Input)
{
  if (ControllingPawn.Get() == Player && FMath::IsFinite(Input.X) && FMath::IsFinite(Input.Y))
  {
    TurnInput = FMath::Clamp(Input.X, -1.0, 1.0);
    UpInput = FMath::Clamp(Input.Y, -1.0, 1.0);
  }
}

bool ALightMirror::IsMirrorSurface(const UPrimitiveComponent* Component) const
{
  return bMirrorAttached && Component == MirrorMesh.Get();
}

bool ALightMirror::IsStand(const UPrimitiveComponent* Component) const
{
  return Component == StandMesh.Get();
}

void ALightMirror::SetMirrorAttached(bool bAttached)
{
    if (!HasAuthority() || bMirrorAttached == bAttached)
    {
        return;
    }

    bMirrorAttached = bAttached;
    OnRep_MirrorAttached();
    ForceNetUpdate();

    if (bAttached)
    {
        MulticastMirrorAttachedSound();
    }
}

void ALightMirror::OnRep_MirrorAttached()
{
  MirrorMesh->SetVisibility(bMirrorAttached);
  MirrorMesh->SetCollisionEnabled(
    bMirrorAttached ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void ALightMirror::PostInitializeComponents()
{
  Super::PostInitializeComponents();

  if (const UStaticMesh* Mesh = StandMesh->GetStaticMesh())
  {
    const FBox Bounds = Mesh->GetBoundingBox();
    StandPawnCollision->SetRelativeLocation(Bounds.GetCenter());
    StandPawnCollision->SetBoxExtent(Bounds.GetExtent().ComponentMax(FVector(2.0)));
  }
  StandMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
  MirrorMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
  InitialYawRotation = YawPivot->GetRelativeRotation().Quaternion();
  InitialPitchRotation = MirrorPivot->GetRelativeRotation().Quaternion();

  if (HasAuthority())
  {
    bMirrorAttached = bStartWithMirror;
  }

  OnRep_MirrorAttached();
  OnRep_Rotation();
}

void ALightMirror::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
  Super::GetLifetimeReplicatedProps(OutLifetimeProps);
  DOREPLIFETIME(ALightMirror, bMirrorAttached);
  DOREPLIFETIME(ALightMirror, RotationAngles);
}

void ALightMirror::MulticastMirrorAttachedSound_Implementation()
{
    if (GetNetMode() != NM_DedicatedServer)
    {
        OnMirrorAttachedSound();
    }
}