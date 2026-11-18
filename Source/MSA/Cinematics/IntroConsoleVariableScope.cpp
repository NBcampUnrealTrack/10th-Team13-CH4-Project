#include "IntroConsoleVariableScope.h"

#include "HAL/IConsoleManager.h"
#include "UObject/Object.h"
#include "UObject/ObjectKey.h"
#include "UObject/WeakObjectPtrTemplates.h"

DEFINE_LOG_CATEGORY_STATIC(LogIntroConsoleVariableScope, Log, All);

namespace
{
struct FIntroConsoleVariableSnapshot
{
    FString Value;
    EConsoleVariableFlags SetBy = ECVF_SetByConstructor;
    int32 ReferenceCount = 0;
};

struct FIntroConsoleVariableOwner
{
    TWeakObjectPtr<const UObject> Owner;
    TSet<FName> Names;
};

struct FIntroConsoleVariableState
{
    TMap<FObjectKey, FIntroConsoleVariableOwner> Owners;
    TMap<FName, FIntroConsoleVariableSnapshot> Variables;
};

FIntroConsoleVariableState& GetScopeState()
{
    // CVars are process-wide, including when several PIE worlds share a process.
    // Weak owner records never keep an actor or its world alive.
    static FIntroConsoleVariableState State;
    return State;
}

void RestoreVariable(FName Name, const FIntroConsoleVariableSnapshot& Snapshot)
{
    IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Name.ToString());
    if (!Variable || Variable->TestFlags(ECVF_Unregistered))
    {
        UE_LOG(LogIntroConsoleVariableScope, Warning,
            TEXT("Cannot restore intro CVar '%s': it is no longer registered."), *Name.ToString());
        return;
    }

    // UE 5.6 rejects Set() from a lower SetBy priority. Remove only that mask,
    // preserving registration, render-thread and other non-priority flags.
    // Normal Set() updates the typed value and its render-thread shadow, tracks
    // the restored priority value, and sends the usual change notifications.
    Variable->ClearFlags(ECVF_SetByMask);
    Variable->Set(*Snapshot.Value, Snapshot.SetBy);

    // Keep the exact original SetBy bits even if a variable implementation
    // treats an unchanged value as a no-op. Never replace its other flags.
    const uint32 CurrentFlags = static_cast<uint32>(Variable->GetFlags());
    Variable->SetFlags(static_cast<EConsoleVariableFlags>(
        (CurrentFlags & ~static_cast<uint32>(ECVF_SetByMask)) | static_cast<uint32>(Snapshot.SetBy)));

    if (Variable->GetString() != Snapshot.Value)
    {
        UE_LOG(LogIntroConsoleVariableScope, Warning,
            TEXT("Intro CVar '%s' did not retain its saved value '%s' after restoration (now '%s')."),
            *Name.ToString(), *Snapshot.Value, *Variable->GetString());
    }
}

void ReleaseOwner(FIntroConsoleVariableState& State, const FObjectKey& OwnerKey)
{
    FIntroConsoleVariableOwner Detached;
    if (!State.Owners.RemoveAndCopyValue(OwnerKey, Detached))
    {
        return;
    }

    for (const FName Name : Detached.Names)
    {
        FIntroConsoleVariableSnapshot* Snapshot = State.Variables.Find(Name);
        if (!ensureMsgf(Snapshot && Snapshot->ReferenceCount > 0,
            TEXT("Intro CVar '%s' has inconsistent scope ownership."), *Name.ToString()))
        {
            continue;
        }

        if (--Snapshot->ReferenceCount == 0)
        {
            const FIntroConsoleVariableSnapshot Saved = MoveTemp(*Snapshot);
            // Remove the entry before Set() broadcasts callbacks, so a callback
            // that acquires a fresh scope cannot reuse an already-ending entry.
            State.Variables.Remove(Name);
            RestoreVariable(Name, Saved);
        }
    }
}

void PruneExpiredOwners(FIntroConsoleVariableState& State)
{
    TArray<FObjectKey> Expired;
    for (const TPair<FObjectKey, FIntroConsoleVariableOwner>& Pair : State.Owners)
    {
        if (!Pair.Value.Owner.IsValid())
        {
            Expired.Add(Pair.Key);
        }
    }
    for (const FObjectKey& Key : Expired)
    {
        ReleaseOwner(State, Key);
    }
}
}

void FIntroConsoleVariableScope::Acquire(const UObject* Owner, const TArray<FName>& Names)
{
    if (!ensureMsgf(IsInGameThread(), TEXT("Intro CVar scopes must be acquired on the game thread.")))
    {
        return;
    }

    FIntroConsoleVariableState& State = GetScopeState();
    PruneExpiredOwners(State);
    if (!IsValid(Owner))
    {
        UE_LOG(LogIntroConsoleVariableScope, Warning, TEXT("Cannot acquire intro CVar scope for an invalid owner."));
        return;
    }

    FIntroConsoleVariableOwner& Scope = State.Owners.FindOrAdd(FObjectKey(Owner));
    Scope.Owner = Owner;
    for (const FName Name : Names)
    {
        // Repeated Acquire calls or duplicate section names are idempotent for
        // this owner, while another world's owner increments the shared count.
        if (Scope.Names.Contains(Name))
        {
            continue;
        }
        IConsoleVariable* Variable = Name.IsNone() ? nullptr
            : IConsoleManager::Get().FindConsoleVariable(*Name.ToString());
        if (!Variable || Variable->TestFlags(ECVF_Unregistered))
        {
            UE_LOG(LogIntroConsoleVariableScope, Warning,
                TEXT("Cannot snapshot undefined intro CVar '%s'."), *Name.ToString());
            continue;
        }

        FIntroConsoleVariableSnapshot& Snapshot = State.Variables.FindOrAdd(Name);
        if (Snapshot.ReferenceCount == 0)
        {
            Snapshot.Value = Variable->GetString();
            Snapshot.SetBy = static_cast<EConsoleVariableFlags>(
                static_cast<uint32>(Variable->GetFlags()) & static_cast<uint32>(ECVF_SetByMask));
        }
        ++Snapshot.ReferenceCount;
        Scope.Names.Add(Name);
    }
}

void FIntroConsoleVariableScope::Release(const UObject* Owner)
{
    if (!ensureMsgf(IsInGameThread(), TEXT("Intro CVar scopes must be released on the game thread.")))
    {
        return;
    }

    FIntroConsoleVariableState& State = GetScopeState();
    PruneExpiredOwners(State);
    if (Owner)
    {
        // It is safe to release during EndPlay/teardown; the key remains stable
        // even if the owner's weak reference has already become invalid.
        ReleaseOwner(State, FObjectKey(Owner));
    }
}
