#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "GameplayTagContainer.h"
#include "QuestGameplayInterface.generated.h"

UINTERFACE(Blueprintable)
class QUESTECSPLUGIN_API UQuestGameplayInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * Interface for actors/objects that respond to Quest System events.
 */
class QUESTECSPLUGIN_API IQuestGameplayInterface
{
	GENERATED_BODY()

public:
	/**
	 * Execute a State Entry action.
	 * @param ActionTag - The specific action to perform (e.g. "Quest.Action.OpenDoor").
	 * @param QuestTag - The ID of the quest.
	 * @param StateTag - The state being entered.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Quest|Interface")
	void ExecuteQuestStateAction(FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag);

	/**
	 * Execute a Reward action.
	 * @param ActionTag - The specific reward action (e.g. "Quest.Action.GiveGold").
	 * @param QuestTag - The ID of the quest.
	 * @param StateTag - The state triggering the reward.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Quest|Interface")
	void ExecuteQuestRewardAction(FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag);

	/**
	 * Execute a Termination action.
	 * Called when a quest state is failed/terminated. Listeners should clean up any running latent actions (Delays, Timers).
	 * @param QuestTag - The ID of the quest.
	 * @param StateTag - The state being terminated.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Quest|Interface")
	void TerminateQuestExecution(FGameplayTag QuestTag, FGameplayTag StateTag);
};
