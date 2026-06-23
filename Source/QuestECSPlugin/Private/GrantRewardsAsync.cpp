// GrantRewardsAsync.cpp
#include "GrantRewardsAsync.h"
#include "UQuestSubsystem.h"
#include "QuestGameplayTags.h"
#include "QuestGameplayInterface.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h" // for GEngine checks/logs
#include "EngineUtils.h"
#include "Components/ActorComponent.h"
#include "UObject/UObjectGlobals.h"

UGrantRewardsAsync* UGrantRewardsAsync::GrantRewardsAsync(UObject* WorldContextObjectIn, FGameplayTag QuestTagIn, FGameplayTag StateTagIn)
{
	UGrantRewardsAsync* Node = NewObject<UGrantRewardsAsync>();
	Node->WorldContextObject = WorldContextObjectIn;
	Node->QuestTag = QuestTagIn;
	Node->StateTag = StateTagIn;
	Node->PendingAssetCount = 0;
	Node->bRequestedLoad = false;
	Node->AddToRoot();
	return Node;
}

void UGrantRewardsAsync::Activate()
{
	UWorld* World = GEngine->GetWorldFromContextObjectChecked(WorldContextObject);
	if (!World)
	{
		OnCompleted.Broadcast(QuestTag, StateTag, false);
		RemoveFromRoot();
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	if (!GI)
	{
		OnCompleted.Broadcast(QuestTag, StateTag, false);
		RemoveFromRoot();
		return;
	}

	UQuestSubsystem* Subsystem = GI->GetSubsystem<UQuestSubsystem>();
	if (!Subsystem)
	{
		OnCompleted.Broadcast(QuestTag, StateTag, false);
		RemoveFromRoot();
		return;
	}

	// Use simplified quest data struct
	FQuestDataSimplified QuestData = Subsystem->GetQuestData(QuestTag);

	const TArray<FQuestRewardEntry>* RewardsPtr = nullptr;
	if (QuestData.States.Num() > 0)
	{
		for (const FQuestStateSimplified& S : QuestData.States)
		{
			if (S.StateTag == StateTag)
			{
				RewardsPtr = &S.Rewards;
				break;
			}
		}
	}
	// Fallback logic from original: if simple, maybe use first state?
	// Only if StateTag was not found? Or if StateTag is invalid?
	if (!RewardsPtr && QuestData.States.Num() > 0 && !StateTag.IsValid())
	{
		RewardsPtr = &QuestData.States[0].Rewards;
	}

	if (!RewardsPtr)
	{
		// nothing to do
		OnCompleted.Broadcast(QuestTag, StateTag, true);
		RemoveFromRoot();
		return;
	}

	PendingRewards = *RewardsPtr;

	// Collect item asset paths to load
	TArray<FSoftObjectPath> PathsToLoad;
	for (const FQuestRewardEntry& R : PendingRewards)
	{
		// If you added Item soft pointers to FQuestRewardEntry, add them here to PathsToLoad.
	}

	// If there are no assets to load, just apply immediately
	if (PathsToLoad.Num() == 0)
	{
		ApplyRewardsAndFinish(true);
		return;
	}

	// Async load (if any)
	FStreamableManager& Streamable = UAssetManager::GetStreamableManager();
	TArray<FSoftObjectPath> PathsCopy = PathsToLoad;
	bRequestedLoad = true;
	Streamable.RequestAsyncLoad(PathsCopy, FStreamableDelegate::CreateUObject(this, &UGrantRewardsAsync::OnAssetsLoaded));
}

void UGrantRewardsAsync::OnAssetsLoaded()
{
	ApplyRewardsAndFinish(true);
}

void UGrantRewardsAsync::ApplyRewardsAndFinish(bool bSuccess)
{
	if (!WorldContextObject)
	{
		OnCompleted.Broadcast(QuestTag, StateTag, false);
		RemoveFromRoot();
		return;
	}

	UWorld* World = GEngine->GetWorldFromContextObjectChecked(WorldContextObject);
	if (!World)
	{
		OnCompleted.Broadcast(QuestTag, StateTag, false);
		RemoveFromRoot();
		return;
	}

	UGameInstance* GI = World->GetGameInstance();
	if (!GI)
	{
		OnCompleted.Broadcast(QuestTag, StateTag, false);
		RemoveFromRoot();
		return;
	}

	UQuestSubsystem* Subsystem = GI->GetSubsystem<UQuestSubsystem>();
	if (!Subsystem)
	{
		OnCompleted.Broadcast(QuestTag, StateTag, false);
		RemoveFromRoot();
		return;
	}

	for (const FQuestRewardEntry& R : PendingRewards)
	{
		if (!R.RewardActionTag.IsValid())
		{
			// UE_LOG(LogTemp, Verbose, TEXT("[GrantRewardsAsync] Reward Tag %s has no ActionTag; skipping"), *R.RewardTag.ToString());
			continue;
		}

		if (R.ListenerClass.IsNull())
		{
			// UE_LOG(LogTemp, Verbose, TEXT("[GrantRewardsAsync] Reward Tag %s ListenerClass null; skipping"), *R.RewardTag.ToString());
			continue;
		}

		// Invoke Action via Interface
		// We implement a local helper here similar to subsystem
		ExecuteRewardActionOnListenersLocal(R.ListenerClass, R.RewardActionTag);
	}

	OnCompleted.Broadcast(QuestTag, StateTag, bSuccess);
	RemoveFromRoot();
}

// Local helper: invoke Interface on instances of ListenerClass
void UGrantRewardsAsync::ExecuteRewardActionOnListenersLocal(const TSoftClassPtr<UObject>& ListenerClass, FGameplayTag ActionTag)
{
	if (ListenerClass.IsNull() || !ActionTag.IsValid()) return;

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
