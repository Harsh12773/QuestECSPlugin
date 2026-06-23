#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "QuestStructs.h"
#include "GameplayTagContainer.h"
#include "GrantRewardsAsync.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FGrantRewardsAsyncDelegate, FGameplayTag, QuestTag, FGameplayTag, StateTag, bool, bSuccess);

/**
 * Async node that grants rewards for a quest-state (loads item assets async).
 * Usage (Blueprint): Call GrantRewardsAsync(WorldContextObject, QuestTag, StateTag)
 * Bind the Completed delegate to detect finish.
 */
UCLASS()
class QUESTECSPLUGIN_API UGrantRewardsAsync : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	// Blueprint callable factory
	UFUNCTION(BlueprintCallable, meta=(BlueprintInternalUseOnly="true", WorldContext="WorldContextObject"), Category="Quest|Async")
	static UGrantRewardsAsync* GrantRewardsAsync(UObject* WorldContextObject, FGameplayTag QuestTag, FGameplayTag StateTag);

	// Completed delegate
	UPROPERTY(BlueprintAssignable)
	FGrantRewardsAsyncDelegate OnCompleted;

	// UBlueprintAsyncActionBase
	virtual void Activate() override;

private:
	// params
	UPROPERTY()
	UObject* WorldContextObject = nullptr;

	FGameplayTag QuestTag;
	FGameplayTag StateTag;

	// local copy of rewards we need to grant after load
	TArray<FQuestRewardEntry> PendingRewards;

	// number of assets we expect to load (for item rewards)
	int32 PendingAssetCount = 0;

	// small helper
	void ApplyRewardsAndFinish(bool bSuccess);

	// callback for async load
	void OnAssetsLoaded();

	// internal flag if async loading was requested
	bool bRequestedLoad = false;

	// Local helper to invoke zero-arg function on instances of a soft class pointer
	void ExecuteRewardActionOnListenersLocal(const TSoftClassPtr<UObject>& ListenerClass, FGameplayTag ActionTag);
};
