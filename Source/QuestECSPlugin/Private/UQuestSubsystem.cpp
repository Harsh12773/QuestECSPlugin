// UQuestSubsystem.cpp
#include "UQuestSubsystem.h"
#include "QuestGameplayTags.h"
#include "QuestGameplayInterface.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Components/ActorComponent.h"
#include "Engine/World.h"
#include "Modules/ModuleManager.h"
#include "Engine/Blueprint.h"
#include "UObject/UObjectGlobals.h"

#include "GrantRewardsAsync.h"

// ----------------------
// Helper: GetAnyGameWorld
// ----------------------
UWorld* UQuestSubsystem::GetAnyGameWorld() const
{
	if (!GEngine) return nullptr;
	const TIndirectArray<FWorldContext>& WorldContexts = GEngine->GetWorldContexts();
	for (const FWorldContext& WC : WorldContexts)
	{
		UWorld* World = WC.World();
		if (!World) continue;
		if (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE)
			return World;
	}
	return nullptr;
}

// ----------------------
// Initialize
// ----------------------
void UQuestSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UE_LOG(LogTemp, Log, TEXT("[UQuestSubsystem] Initialize start"));

	// Initialize Native Tags - handled by macros now
	// FQuestGameplayTags::InitializeNativeGameplayTags();

	QuestDefinitionCache.Reset();
	bHasQuestTable = false;

	// --- AUTO-FIND QUEST DATA TABLE ---
	if (!QuestTable)
	{
		FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
		TArray<FAssetData> AssetList;

		FARFilter Filter;
		Filter.ClassPaths.Add(UDataTable::StaticClass()->GetClassPathName());
		Filter.bRecursivePaths = true;
		AssetRegistryModule.Get().GetAssets(Filter, AssetList);

		for (const FAssetData& Asset : AssetList)
		{
			UObject* Obj = Asset.GetAsset();
			UDataTable* DT = Cast<UDataTable>(Obj);
			if (!DT) continue;
			if (DT->GetRowStruct() == FQuestDataSimplified::StaticStruct())
			{
				QuestTable = DT;
				UE_LOG(LogTemp, Log, TEXT("[UQuestSubsystem] Auto-found QuestTable: %s"), *Asset.PackageName.ToString());
				break;
			}
		}
	}

	if (!QuestTable)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UQuestSubsystem] Initialize: QuestTable null — no caching"));
		bHasQuestTable = false;
		return;
	}

	// Build caches
	BuildQuestDefinitionCache();

	bHasQuestTable = true;
	UE_LOG(LogTemp, Log, TEXT("[UQuestSubsystem] Initialize done. Cached %d definitions."), QuestDefinitionCache.Num());
}

// ----------------------
// BuildQuestDefinitionCache
// ----------------------
void UQuestSubsystem::BuildQuestDefinitionCache()
{
	QuestDefinitionCache.Reset();

	if (!QuestTable) return;

	static const FString Context(TEXT("QuestSubsystem_CacheBuild"));
	TArray<FName> RowNames = QuestTable->GetRowNames();

	for (const FName& RN : RowNames)
	{
		const FQuestDataSimplified* RowPtr = QuestTable->FindRow<FQuestDataSimplified>(RN, Context);
		if (!RowPtr) continue;

		if (RowPtr->QuestTag.IsValid())
		{
			QuestDefinitionCache.Add(RowPtr->QuestTag, *RowPtr);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[UQuestSubsystem] BuildQuestDefinitionCache: skipping row '%s' (QuestTag invalid)"), *RN.ToString());
		}
	}
}


// ----------------------
// Core API
// ----------------------

void UQuestSubsystem::StartQuest(FGameplayTag QuestTag, FGameplayTag StateTag)
{
	if (!QuestTag.IsValid()) return;

	if (GetQuestStatus(QuestTag) == EQuestStatus::Active)
	{
		if (StateTag.IsValid()) StartQuestState(QuestTag, StateTag);
		return;
	}

	QuestStatusMap.FindOrAdd(QuestTag) = EQuestStatus::Active;
	
	// If no state provided, try to find starting state from data
	FGameplayTag StartStateToUse = StateTag;
	if (!StartStateToUse.IsValid())
	{
		FQuestDataSimplified Data = GetQuestData(QuestTag);
		StartStateToUse = Data.StartingStateTag;
	}

	QuestActiveStateMap.FindOrAdd(QuestTag) = StartStateToUse;

	UE_LOG(LogTemp, Log, TEXT("[UQuestSubsystem] StartQuest: Quest %s started at State %s"), *QuestTag.ToString(), *StartStateToUse.ToString());
	OnQuestStartedState.Broadcast(QuestTag, StartStateToUse);

	// Trigger logic for the starting state if valid
	if (StartStateToUse.IsValid())
	{
		StartQuestState(QuestTag, StartStateToUse);
	}
}

void UQuestSubsystem::StartQuestState(FGameplayTag QuestTag, FGameplayTag StateTag)
{
	if (GetQuestStatus(QuestTag) != EQuestStatus::Active)
	{
		QuestStatusMap.FindOrAdd(QuestTag) = EQuestStatus::Active;
	}
	QuestActiveStateMap.FindOrAdd(QuestTag) = StateTag;

	UE_LOG(LogTemp, Log, TEXT("[UQuestSubsystem] StartQuestState: Quest %s -> State %s"), *QuestTag.ToString(), *StateTag.ToString());
	OnQuestStartedState.Broadcast(QuestTag, StateTag);

	// Find the State Definition
	const FQuestDataSimplified* RowPtr = QuestDefinitionCache.Find(QuestTag);
	if (!RowPtr)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UQuestSubsystem] StartQuestState: no row data for Quest: %s"), *QuestTag.ToString());
		return;
	}

	const FQuestStateSimplified* FoundState = nullptr;
	for (const FQuestStateSimplified& S : RowPtr->States)
	{
		if (S.StateTag == StateTag) { FoundState = &S; break; }
	}

	if (!FoundState && RowPtr->States.Num() > 0 && !StateTag.IsValid())
	{
		// Fallback to first state if state tag invalid
		FoundState = &RowPtr->States[0];
	}

	if (!FoundState)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UQuestSubsystem] StartQuestState: state %s not found in quest %s"), *StateTag.ToString(), *QuestTag.ToString());
		return;
	}

	if (FoundState->StateActionTag.IsValid())
	{
		// Execute Action on Listener
		ExecuteStateActionOnListeners(FoundState->StateListenerClass, FoundState->StateActionTag, QuestTag, StateTag);
	}
}

void UQuestSubsystem::CompleteQuestState(FGameplayTag QuestTag, FGameplayTag StateTag, bool bSuccess)
{
	if (GetQuestStatus(QuestTag) != EQuestStatus::Active)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UQuestSubsystem] CompleteQuestState: Quest %s not active (ignored)"), *QuestTag.ToString());
		return;
	}

	FGameplayTag* ActivePtr = QuestActiveStateMap.Find(QuestTag);
	if (ActivePtr && *ActivePtr != StateTag)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UQuestSubsystem] CompleteQuestState: Quest %s active state %s differs from completed %s"), *QuestTag.ToString(), *ActivePtr->ToString(), *StateTag.ToString());
	}

	QuestActiveStateMap.Remove(QuestTag); // Or set to invalid
	OnQuestCompletedState.Broadcast(QuestTag, StateTag);

	UE_LOG(LogTemp, Log, TEXT("[UQuestSubsystem] CompleteQuestState: Quest %s State %s completed (success=%d)"), *QuestTag.ToString(), *StateTag.ToString(), (int)bSuccess);

	if (bSuccess) QuestSuccess(QuestTag, StateTag);
	else QuestFailure(QuestTag, StateTag);
}

void UQuestSubsystem::CompleteQuest(FGameplayTag QuestTag)
{
	QuestStatusMap.FindOrAdd(QuestTag) = EQuestStatus::Completed;
	QuestActiveStateMap.Remove(QuestTag);
	UE_LOG(LogTemp, Log, TEXT("[UQuestSubsystem] CompleteQuest: Quest %s marked Completed"), *QuestTag.ToString());
}

void UQuestSubsystem::QuestSuccess(FGameplayTag QuestTag, FGameplayTag StateTag)
{
	if (!QuestTable) return;

	// Try async node first (if available) - requires refactoring GrantRewardsAsync too
	if (UGrantRewardsAsync* Node = UGrantRewardsAsync::GrantRewardsAsync(this, QuestTag, StateTag))
	{
		Node->OnCompleted.AddDynamic(this, &UQuestSubsystem::HandleGrantRewardsCompleted);
		Node->Activate();
		UE_LOG(LogTemp, Verbose, TEXT("[UQuestSubsystem] QuestSuccess: started async content."));
		return;
	}

	// fallback sync
	GrantRewardsSync(QuestTag, StateTag);
	// QuestStatusMap.Add(QuestTag, EQuestStatus::Completed); // Removed: Do not auto-complete quest on state success
	OnQuestCompletedState.Broadcast(QuestTag, StateTag);
}

void UQuestSubsystem::QuestFailure(FGameplayTag QuestTag, FGameplayTag StateTag)
{
	QuestStatusMap.FindOrAdd(QuestTag) = EQuestStatus::Failed;
	QuestActiveStateMap.Remove(QuestTag);
	UE_LOG(LogTemp, Warning, TEXT("[UQuestSubsystem] QuestFailure: Quest %s State %s"), *QuestTag.ToString(), *StateTag.ToString());

	// --- TERMINATION LOGIC ---
	// Look up the definition to find the listener
	if (const FQuestDataSimplified* RowPtr = QuestDefinitionCache.Find(QuestTag))
	{
		const FQuestStateSimplified* FoundState = nullptr;
		for (const FQuestStateSimplified& S : RowPtr->States)
		{
			if (S.StateTag == StateTag) { FoundState = &S; break; }
		}

		// Fallback (matches StartQuestState logic)
		if (!FoundState && RowPtr->States.Num() > 0 && !StateTag.IsValid())
		{
			FoundState = &RowPtr->States[0];
		}

		if (FoundState && !FoundState->StateListenerClass.IsNull())
		{
			ExecuteTerminationOnListeners(FoundState->StateListenerClass, QuestTag, StateTag);
		}
	}
}

void UQuestSubsystem::TriggerQuestAction(FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag)
{
	if (!ActionTag.IsValid()) return;
	
	OnQuestEventTriggered.Broadcast(ActionTag);
	
	UE_LOG(LogTemp, Log, TEXT("[UQuestSubsystem] TriggerQuestAction: %s"), *ActionTag.ToString());
}


void UQuestSubsystem::ExecuteStateActionOnListeners(const TSoftClassPtr<UObject>& ListenerClass, FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag)
{
	if (ListenerClass.IsNull()) return;
	if (!ActionTag.IsValid()) return;

	UClass* TargetClass = ListenerClass.LoadSynchronous();
	if (!TargetClass) return;

	if (GEngine)
	{
		const TIndirectArray<FWorldContext>& WorldContexts = GEngine->GetWorldContexts();
		for (const FWorldContext& WC : WorldContexts)
		{
			UWorld* World = WC.World();
			if (!World) continue;
			if (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE) continue;

			for (TActorIterator<AActor> It(World); It; ++It)
			{
				AActor* Actor = *It;
				if (!Actor) continue;

				bool bImplements = Actor->GetClass()->ImplementsInterface(UQuestGameplayInterface::StaticClass());
				bool bIsA = Actor->IsA(TargetClass);

				if (bIsA && bImplements)
				{
					IQuestGameplayInterface::Execute_ExecuteQuestStateAction(Actor, ActionTag, QuestTag, StateTag);
				}

				// Check components
				TArray<UActorComponent*> Comps;
				Actor->GetComponents(Comps);
				for (UActorComponent* Comp : Comps)
				{
					if (Comp->IsA(TargetClass) && Comp->GetClass()->ImplementsInterface(UQuestGameplayInterface::StaticClass()))
					{
						IQuestGameplayInterface::Execute_ExecuteQuestStateAction(Comp, ActionTag, QuestTag, StateTag);
					}
				}
			}
		}
	}
}

void UQuestSubsystem::ExecuteRewardActionOnListeners(const TSoftClassPtr<UObject>& ListenerClass, FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag)
{
	if (ListenerClass.IsNull()) return;
	if (!ActionTag.IsValid()) return;

	UClass* TargetClass = ListenerClass.LoadSynchronous();
	if (!TargetClass) return;

	if (GEngine)
	{
		const TIndirectArray<FWorldContext>& WorldContexts = GEngine->GetWorldContexts();
		for (const FWorldContext& WC : WorldContexts)
		{
			UWorld* World = WC.World();
			if (!World) continue;
			if (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE) continue;

			for (TActorIterator<AActor> It(World); It; ++It)
			{
				AActor* Actor = *It;
				if (!Actor) continue;

				bool bImplements = Actor->GetClass()->ImplementsInterface(UQuestGameplayInterface::StaticClass());
				bool bIsA = Actor->IsA(TargetClass);

				if (bIsA && bImplements)
				{
					IQuestGameplayInterface::Execute_ExecuteQuestRewardAction(Actor, ActionTag, QuestTag, StateTag);
				}

				// Check components
				TArray<UActorComponent*> Comps;
				Actor->GetComponents(Comps);
				for (UActorComponent* Comp : Comps)
				{
					if (Comp->IsA(TargetClass) && Comp->GetClass()->ImplementsInterface(UQuestGameplayInterface::StaticClass()))
					{
						IQuestGameplayInterface::Execute_ExecuteQuestRewardAction(Comp, ActionTag, QuestTag, StateTag);
					}
				}
			}
		}
	}
}

void UQuestSubsystem::ExecuteTerminationOnListeners(const TSoftClassPtr<UObject>& ListenerClass, FGameplayTag QuestTag, FGameplayTag StateTag)
{
	if (ListenerClass.IsNull()) return;

	UClass* TargetClass = ListenerClass.LoadSynchronous();
	if (!TargetClass) return;

	if (GEngine)
	{
		const TIndirectArray<FWorldContext>& WorldContexts = GEngine->GetWorldContexts();
		for (const FWorldContext& WC : WorldContexts)
		{
			UWorld* World = WC.World();
			if (!World) continue;
			if (World->WorldType != EWorldType::Game && World->WorldType != EWorldType::PIE) continue;

			for (TActorIterator<AActor> It(World); It; ++It)
			{
				AActor* Actor = *It;
				if (!Actor) continue;

				bool bImplements = Actor->GetClass()->ImplementsInterface(UQuestGameplayInterface::StaticClass());
				bool bIsA = Actor->IsA(TargetClass);

				if (bIsA && bImplements)
				{
					// 1. Notify Interface
					IQuestGameplayInterface::Execute_TerminateQuestExecution(Actor, QuestTag, StateTag);

					// 2. FORCE STOP: Kill all latent actions (Delays, etc.)
					if (UWorld* WorldPtr = Actor->GetWorld())
					{
						WorldPtr->GetLatentActionManager().RemoveActionsForObject(Actor);
						WorldPtr->GetTimerManager().ClearAllTimersForObject(Actor);
					}
				}

				// Check components
				TArray<UActorComponent*> Comps;
				Actor->GetComponents(Comps);
				for (UActorComponent* Comp : Comps)
				{
					if (Comp->IsA(TargetClass) && Comp->GetClass()->ImplementsInterface(UQuestGameplayInterface::StaticClass()))
					{
						IQuestGameplayInterface::Execute_TerminateQuestExecution(Comp, QuestTag, StateTag);
						
						// Note: Components share the Owner's latent actions usually, but if they have their own,
						// we can't easily clear *just* component actions without clearing the owner's.
						// However, timers CAN be on components.
						if (UWorld* WorldPtr = Comp->GetWorld())
						{
							WorldPtr->GetTimerManager().ClearAllTimersForObject(Comp);
						}
					}
				}
			}
		}
	}
}


void UQuestSubsystem::GrantRewardsSync(FGameplayTag QuestTag, FGameplayTag StateTag)
{
	const FQuestDataSimplified* RowPtr = QuestDefinitionCache.Find(QuestTag);
	if (!RowPtr) return;

	const TArray<FQuestRewardEntry>* RewardsPtr = nullptr;
	for (const FQuestStateSimplified& S : RowPtr->States)
	{
		if (S.StateTag == StateTag) { RewardsPtr = &S.Rewards; break; }
	}
	// Fallback to first state if strict state not found
	if (!RewardsPtr && RowPtr->States.Num() > 0)
	{
		RewardsPtr = &RowPtr->States[0].Rewards;
	}

	if (!RewardsPtr) return;

	for (const FQuestRewardEntry& Reward : *RewardsPtr)
	{
		if (Reward.RewardActionTag.IsValid() && !Reward.ListenerClass.IsNull())
		{
			ExecuteRewardActionOnListeners(Reward.ListenerClass, Reward.RewardActionTag, QuestTag, StateTag);
		}
	}
}

void UQuestSubsystem::HandleGrantRewardsCompleted(FGameplayTag QuestTag, FGameplayTag StateTag, bool bSuccess)
{
	if (bSuccess)
	{
		// QuestStatusMap.Add(QuestTag, EQuestStatus::Completed); // Removed: Do not auto-complete quest
	}
	OnQuestCompletedState.Broadcast(QuestTag, StateTag);
}

FQuestDataSimplified UQuestSubsystem::GetQuestData(FGameplayTag QuestTag) const
{
	if (const FQuestDataSimplified* Ptr = QuestDefinitionCache.Find(QuestTag))
	{
		return *Ptr;
	}
	return FQuestDataSimplified();
}

EQuestStatus UQuestSubsystem::GetQuestStatus(FGameplayTag QuestTag) const
{
	if (const EQuestStatus* Ptr = QuestStatusMap.Find(QuestTag))
	{
		return *Ptr;
	}
	return EQuestStatus::Inactive;
}

FGameplayTag UQuestSubsystem::GetActiveState(FGameplayTag QuestTag) const
{
	if (const FGameplayTag* Ptr = QuestActiveStateMap.Find(QuestTag))
	{
		return *Ptr;
	}
	return FGameplayTag();
}

void UQuestSubsystem::ResetQuest(FGameplayTag QuestTag)
{
	QuestStatusMap.Remove(QuestTag);
	QuestActiveStateMap.Remove(QuestTag);
}

// Debug
void UQuestSubsystem::SetQuestTable(UDataTable* InTable)
{
	QuestTable = InTable;
	BuildQuestDefinitionCache();
	bHasQuestTable = (QuestTable != nullptr);
}

bool UQuestSubsystem::HasQuestTable() const
{
	return bHasQuestTable;
}

void UQuestSubsystem::DumpQuestRow(FGameplayTag QuestTag)
{
	UE_LOG(LogTemp, Log, TEXT("DumpQuestRow: %s"), *QuestTag.ToString());
}
