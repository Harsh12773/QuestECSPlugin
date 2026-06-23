#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Engine/DataTable.h"
#include "QuestStructs.h"
#include "UQuestSubsystem.generated.h"

// Delegates for blueprints (quest + state)
// Delegates for blueprints (quest + state)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FQuestStartedStateSignature, FGameplayTag, QuestTag, FGameplayTag, StateTag);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FQuestCompletedStateSignature, FGameplayTag, QuestTag, FGameplayTag, StateTag);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FQuestEventTriggeredSignature, FGameplayTag, ActionTag);

/**
 * UQuestSubsystem
 * Uses simplified quest structs (FQuestDataSimplified / FQuestStateSimplified / FQuestRewardEntry).
 *
 * StartQuestState: invokes StateEventName on StateListenerClass instances only.
 * QuestSuccess/GrantRewardsSync: for each reward invoke Reward.EventName on Reward.ListenerClass instances only.
 */
UCLASS(Blueprintable)
class QUESTECSPLUGIN_API UQuestSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UQuestSubsystem() = default;

	// ---------------------------
	// Blueprint-visible delegates
	// ---------------------------
	// ---------------------------
	// Blueprint-visible delegates
	// ---------------------------
	UPROPERTY(BlueprintAssignable, Category = "Quest")
	FQuestStartedStateSignature OnQuestStartedState;

	UPROPERTY(BlueprintAssignable, Category = "Quest")
	FQuestCompletedStateSignature OnQuestCompletedState;

	UPROPERTY(BlueprintAssignable, Category = "Quest")
	FQuestEventTriggeredSignature OnQuestEventTriggered;

	// ---------------------------
	// Data table reference
	// ---------------------------
	/** Assign your FQuestDataSimplified DataTable here (or via SetQuestTable at runtime). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest")
	UDataTable* QuestTable = nullptr;

public:
	// Lifecycle
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// Core API (BlueprintCallable)
	UFUNCTION(BlueprintCallable, Category = "Quest")
	void StartQuest(FGameplayTag QuestTag, FGameplayTag StateTag);

	/** Start a specific state within a quest (makes quest active). Will invoke StateActionTag on StateListenerClass instances only. */
	UFUNCTION(BlueprintCallable, Category = "Quest")
	void StartQuestState(FGameplayTag QuestTag, FGameplayTag StateTag);

	UFUNCTION(BlueprintCallable, Category = "Quest")
	void CompleteQuestState(FGameplayTag QuestTag, FGameplayTag StateTag, bool bSuccess);

	UFUNCTION(BlueprintCallable, Category = "Quest")
	void CompleteQuest(FGameplayTag QuestTag);

	UFUNCTION(BlueprintCallable, Category = "Quest")
	void QuestSuccess(FGameplayTag QuestTag, FGameplayTag StateTag);

	UFUNCTION(BlueprintCallable, Category = "Quest")
	void QuestFailure(FGameplayTag QuestTag, FGameplayTag StateTag);

	/** (Global) Trigger a named quest action immediately. Uses Interface call. */
	UFUNCTION(BlueprintCallable, Category = "Quest")
	void TriggerQuestAction(FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag);

	/** Retrieve quest data row for a tag. */
	UFUNCTION(BlueprintCallable, Category = "Quest")
	FQuestDataSimplified GetQuestData(FGameplayTag QuestTag) const;

	UFUNCTION(BlueprintCallable, Category = "Quest")
	EQuestStatus GetQuestStatus(FGameplayTag QuestTag) const;

	UFUNCTION(BlueprintCallable, Category = "Quest")
	FGameplayTag GetActiveState(FGameplayTag QuestTag) const;

	UFUNCTION(BlueprintCallable, Category = "Quest")
	void ResetQuest(FGameplayTag QuestTag);

protected:
	// Runtime state
	UPROPERTY()
	TMap<FGameplayTag, EQuestStatus> QuestStatusMap;

	UPROPERTY()
	TMap<FGameplayTag, FGameplayTag> QuestActiveStateMap;

	/** Map QuestTag -> FQuestDataSimplified */
	TMap<FGameplayTag, FQuestDataSimplified> QuestDefinitionCache;

	bool bHasQuestTable = false;

	// Internal helpers

	/** Find actors of ListenerClass and call IQuestGameplayInterface::ExecuteQuestStateAction. */
	void ExecuteStateActionOnListeners(const TSoftClassPtr<UObject>& ListenerClass, FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag);

	/** Find actors of ListenerClass and call IQuestGameplayInterface::ExecuteQuestRewardAction. */
	void ExecuteRewardActionOnListeners(const TSoftClassPtr<UObject>& ListenerClass, FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag);

	/** Find actors of ListenerClass and call IQuestGameplayInterface::TerminateQuestExecution. */
	void ExecuteTerminationOnListeners(const TSoftClassPtr<UObject>& ListenerClass, FGameplayTag QuestTag, FGameplayTag StateTag);

	/** Grant rewards synchronously (fallback). Uses FQuestRewardEntry: invokes RewardActionTag on ListenerClass instances. */
	void GrantRewardsSync(FGameplayTag QuestTag, FGameplayTag StateTag);

	/** Build definition caches from QuestTable. */
	void BuildQuestDefinitionCache();

	UFUNCTION()
	void HandleGrantRewardsCompleted(FGameplayTag QuestTag, FGameplayTag StateTag, bool bSuccess);

	/** Helper: pick an available game world to spawn/listen in (first Game/PIE world). */
	UWorld* GetAnyGameWorld() const;

public:
	// Blueprint hooks (implement in Blueprint to integrate with your game systems)
	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable, Category = "Quest|Rewards")
	void BP_OnGrantXP(int32 Amount, FGameplayTag QuestTag, FGameplayTag StateTag);

	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable, Category = "Quest|Rewards")
	void BP_OnGrantGold(int32 Amount, FGameplayTag QuestTag, FGameplayTag StateTag);

	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable, Category = "Quest|Rewards")
	void BP_OnGrantItem(UObject* ItemObject, FGameplayTag QuestTag, FGameplayTag StateTag);

	// Debug / utility
	UFUNCTION(BlueprintCallable, Category = "Quest|Debug")
	void SetQuestTable(UDataTable* InTable);

	UFUNCTION(BlueprintCallable, Category = "Quest|Debug")
	bool HasQuestTable() const;

	UFUNCTION(BlueprintCallable, Category = "Quest|Debug")
	void DumpQuestRow(FGameplayTag QuestTag);

	// --- Save/Load Support ---
	const TMap<FGameplayTag, EQuestStatus>& GetQuestStatusMap() const { return QuestStatusMap; }
	const TMap<FGameplayTag, FGameplayTag>& GetQuestActiveStateMap() const { return QuestActiveStateMap; }
	
	void SetQuestStatusMap(const TMap<FGameplayTag, EQuestStatus>& InMap) { QuestStatusMap = InMap; }
	void SetQuestActiveStateMap(const TMap<FGameplayTag, FGameplayTag>& InMap) { QuestActiveStateMap = InMap; }

};
