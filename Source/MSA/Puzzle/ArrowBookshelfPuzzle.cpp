#include "ArrowBookshelfPuzzle.h"
#include "PuzzleRewardDrawer.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Net/UnrealNetwork.h"

AArrowBookshelfPuzzle::AArrowBookshelfPuzzle()
{
    PrimaryActorTick.bCanEverTick = false;

    bReplicates = true;

    // 두 세계의 플레이어 모두 완료 상태를 받도록 설정
    bAlwaysRelevant = true;

    SceneRoot = CreateDefaultSubobject<USceneComponent>(
        TEXT("SceneRoot")
    );
    SetRootComponent(SceneRoot);

    RealityInteractionBox = CreateDefaultSubobject<UBoxComponent>(
        TEXT("RealityInteractionBox")
    );
    RealityInteractionBox->SetupAttachment(SceneRoot);

    MirrorInteractionBox = CreateDefaultSubobject<UBoxComponent>(
        TEXT("MirrorInteractionBox")
    );
    MirrorInteractionBox->SetupAttachment(SceneRoot);

    for (UBoxComponent* Box : {
        RealityInteractionBox.Get(),
        MirrorInteractionBox.Get()
        })
    {
        Box->InitBoxExtent(FVector(20.f, 60.f, 90.f));
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Ignore);
        Box->SetCollisionResponseToChannel(
            ECC_Visibility,
            ECR_Block
        );
        Box->SetGenerateOverlapEvents(false);
    }

    // 기존 큰 박스는 위치 기준점으로 사용
    RealityInteractionBox->SetCollisionEnabled(
        ECollisionEnabled::NoCollision
    );
    MirrorInteractionBox->SetCollisionEnabled(
        ECollisionEnabled::NoCollision
    );

    auto CreateInteractionBox = [this](
        const FString& Name,
        USceneComponent* Parent,
        const FVector& Location,
        const FVector& Extent
        ) -> UBoxComponent*
        {
            UBoxComponent* Box =
                CreateDefaultSubobject<UBoxComponent>(*Name);

            Box->SetupAttachment(Parent);
            Box->SetRelativeLocation(Location);
            Box->InitBoxExtent(Extent);

            Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Box->SetCollisionResponseToAllChannels(ECR_Ignore);
            Box->SetCollisionResponseToChannel(
                ECC_Visibility,
                ECR_Block
            );
            Box->SetGenerateOverlapEvents(false);

            return Box;
        };

    for (int32 Index = 0; Index < 4; ++Index)
    {
        const float SideOffset = (Index - 1.5f) * 20.f;

        UBoxComponent* RealityBook = CreateInteractionBox(
            FString::Printf(TEXT("RealityBook%d"), Index + 1),
            RealityInteractionBox.Get(),
            FVector(0.f, SideOffset, 20.f),
            FVector(6.f, 6.f, 18.f)
        );

        RealityBook->ComponentTags.Add(
            FName(*FString::Printf(TEXT("RealityBook%d"), Index + 1))
        );

        RealityBookBoxes.Add(RealityBook);


        UBoxComponent* MirrorBook = CreateInteractionBox(
            FString::Printf(TEXT("MirrorBook%d"), Index + 1),
            MirrorInteractionBox.Get(),
            FVector(0.f, SideOffset, 20.f),
            FVector(6.f, 6.f, 18.f)
        );

        MirrorBook->ComponentTags.Add(
            FName(*FString::Printf(TEXT("MirrorBook%d"), Index + 1))
        );

        MirrorBookBoxes.Add(MirrorBook);
    }

    const TCHAR* ButtonNames[] = {
        TEXT("MirrorButtonUp"),
        TEXT("MirrorButtonDown"),
        TEXT("MirrorButtonLeft"),
        TEXT("MirrorButtonRight")
    };

    for (int32 Index = 0; Index < 4; ++Index)
    {
        const float SideOffset = (Index - 1.5f) * 12.f;

        MirrorButtonBoxes.Add(CreateInteractionBox(
            ButtonNames[Index],
            MirrorInteractionBox.Get(),
            FVector(0.f, SideOffset, -55.f),
            FVector(5.f, 5.f, 5.f)
        ));
    }

    // 기존 개별 버튼의 충돌은 끄기
    for (UBoxComponent* Box : MirrorButtonBoxes)
    {
        Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }

    // 버튼 네 개 전체를 감싸는 입력 영역
    MirrorInputBox = CreateDefaultSubobject<UBoxComponent>(
        TEXT("MirrorInputBox")
    );
    MirrorInputBox->SetupAttachment(MirrorInteractionBox);

    MirrorInputBox->SetRelativeLocation(FVector(0.f, 0.f, -55.f));
    MirrorInputBox->InitBoxExtent(FVector(6.f, 30.f, 8.f));

    MirrorInputBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    MirrorInputBox->SetCollisionResponseToAllChannels(ECR_Ignore);
    MirrorInputBox->SetCollisionResponseToChannel(
        ECC_Visibility,
        ECR_Block
    );
    MirrorInputBox->SetGenerateOverlapEvents(false);
}

void AArrowBookshelfPuzzle::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty>& OutLifetimeProps
) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(AArrowBookshelfPuzzle, bIsSolved);
}

bool AArrowBookshelfPuzzle::IsSolved() const
{
    return bIsSolved;
}

bool AArrowBookshelfPuzzle::SubmitSequence(
    const TArray<EBookshelfArrow>& Input
)
{
    if (!HasAuthority() || bIsSolved)
    {
        return false;
    }

    if (BookArrows.Num() != 4 ||
        BookOrder.Num() != 4 ||
        Input.Num() != 4)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Bookshelf puzzle requires four books and four inputs.")
        );
        return false;
    }

    TSet<int32> UsedBooks;

    for (int32 Index = 0; Index < BookOrder.Num(); ++Index)
    {
        const int32 BookNumber = BookOrder[Index];
        const int32 BookIndex = BookNumber - 1;

        if (!BookArrows.IsValidIndex(BookIndex) ||
            UsedBooks.Contains(BookNumber))
        {
            UE_LOG(
                LogTemp,
                Warning,
                TEXT("Bookshelf book order must contain 1 to 4 once each.")
            );
            return false;
        }

        UsedBooks.Add(BookNumber);
    }

    for (int32 Position = 0; Position < BookArrows.Num(); ++Position)
    {
        // 이 위치의 책에 적힌 숫자가 입력 순서를 결정
        const int32 InputIndex = BookOrder[Position] - 1;

        if (Input[InputIndex] != BookArrows[Position])
        {
            UE_LOG(
                LogTemp,
                Log,
                TEXT("Bookshelf puzzle: incorrect sequence.")
            );
            return false;
        }
    }

    bIsSolved = true;
    ForceNetUpdate();

  
    OnRep_IsSolved();

    // 보상 같은 게임 진행 처리는 서버에서 실행
    OnPuzzleSolved();

    UE_LOG(
        LogTemp,
        Log,
        TEXT("Bookshelf puzzle: solved on server.")
    );

    return true;
}

void AArrowBookshelfPuzzle::OnRep_IsSolved()
{
    if (bIsSolved)
    {
        if (RewardDrawer)
        {
            if (HasAuthority()) RewardDrawer->OpenReward();
        }
        else
        {
            OnDrawerOpened();
        }
    }
}

TArray<EBookshelfArrow> AArrowBookshelfPuzzle::GetBookArrows() const
{
    return BookArrows;
}

TArray<int32> AArrowBookshelfPuzzle::GetBookOrder() const
{
    return BookOrder;
}

UBoxComponent* AArrowBookshelfPuzzle::GetInteractionBox(
    EPlayerWorld World
) const
{
    switch (World)
    {
    case EPlayerWorld::Reality:
        return RealityInteractionBox.Get();

    case EPlayerWorld::Mirror:
        return MirrorInteractionBox.Get();

    default:
        return nullptr;
    }
}

bool AArrowBookshelfPuzzle::ProcessInteraction(
    UPrimitiveComponent* HitComponent,
    EPlayerWorld World,
    FString& OutMessage
)
{
    OutMessage.Reset();

    if (!HasAuthority() || bIsSolved || !HitComponent)
    {
        return false;
    }

    if (BookArrows.Num() != 4 || BookOrder.Num() != 4)
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("Bookshelf clue data must contain four entries.")
        );
        return false;
    }

    const TCHAR* ArrowSymbols[] = {
      TEXT("\u2191"),
      TEXT("\u2193"),
      TEXT("\u2190"),
      TEXT("\u2192")
    };

    if (World == EPlayerWorld::Reality)
    {
        for (int32 Index = 0; Index < RealityBookBoxes.Num(); ++Index)
        {
            if (RealityBookBoxes[Index].Get() != HitComponent)
            {
                continue;
            }

            if (!BookArrows.IsValidIndex(Index))
            {
                return false;
            }

            const int32 ArrowIndex =
                static_cast<int32>(BookArrows[Index]);

            if (ArrowIndex < 0 || ArrowIndex >= 4)
            {
                return false;
            }

            OutMessage = FString::Printf(
                TEXT("이 위치의 책에는 화살표 %s가 적혀 있습니다."),
                ArrowSymbols[ArrowIndex]
            );

            return true;
        }
    }
    else if (World == EPlayerWorld::Mirror)
    {
        for (int32 Index = 0; Index < MirrorBookBoxes.Num(); ++Index)
        {
            if (MirrorBookBoxes[Index].Get() != HitComponent)
            {
                continue;
            }

            if (!BookOrder.IsValidIndex(Index) ||
                BookOrder[Index] < 1 || BookOrder[Index] > 4)
            {
                return false;
            }

            OutMessage = FString::Printf(
                TEXT("이 위치의 책에는 숫자 %d가 적혀 있습니다."),
                BookOrder[Index]
            );
            return true;
        }

        for (int32 Index = 0; Index < MirrorButtonBoxes.Num(); ++Index)
        {
            if (MirrorButtonBoxes[Index].Get() != HitComponent)
            {
                continue;
            }

            if (Index >= 4)
            {
                return false;
            }

            EnteredArrows.Add(
                static_cast<EBookshelfArrow>(Index)
            );

            if (EnteredArrows.Num() == 4)
            {
                const bool bCorrect = SubmitSequence(EnteredArrows);
                EnteredArrows.Reset();

                OutMessage = bCorrect
                    ? TEXT("정답입니다. 서랍이 열렸습니다.")
                    : TEXT("순서가 틀렸습니다. 처음부터 다시 입력해 주세요.");
            }
            else
            {
                OutMessage = FString::Printf(
                    TEXT("화살표 입력 %d/4: %s"),
                    EnteredArrows.Num(),
                    ArrowSymbols[Index]
                );
            }

            return true;
        }
    }

    return false;
}

bool AArrowBookshelfPuzzle::IsInputComponent(
    const UPrimitiveComponent* Component
) const
{
    return Component && Component == MirrorInputBox.Get();
}