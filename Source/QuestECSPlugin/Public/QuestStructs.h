#pragma once


#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "QuestStructs.generated.h"


UENUM(BlueprintType)
enum class EQuestStatus : uint8
{
	Inactive UMETA(DisplayName = "Inactive"),
	Active UMETA(DisplayName = "Active"),
	Completed UMETA(DisplayName = "Completed"),
	Failed UMETA(DisplayName = "Failed")
};


// Reward entry: Tag identifies the reward, ActionTag signals what to do.
USTRUCT(BlueprintType)
struct FQuestRewardEntry
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest|Reward", meta = (Categories = "Quest.Reward"))
	FGameplayTag RewardTag;


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest|Reward")
	FString Description;


	// The action to trigger on the listener (passed to ExecuteQuestAction)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest|Reward", meta = (Categories = "Quest.Action"))
	FGameplayTag RewardActionTag;


	// Soft class pointer to blueprint/class that will receive the reward event
	// Must implement IQuestGameplayInterface
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest|Reward")
	TSoftClassPtr<UObject> ListenerClass;
};


// State: Identified by Tag.
USTRUCT(BlueprintType)
struct FQuestStateSimplified
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest|State", meta = (Categories = "Quest.State"))
	FGameplayTag StateTag;


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest|State")
	FString StateDescription;


	// Action to trigger when entering this state (passed to ExecuteQuestAction)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest|State", meta = (Categories = "Quest.Action"))
	FGameplayTag StateActionTag;


	// Single listener class for this state
	// Must implement IQuestGameplayInterface
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest|State")
	TSoftClassPtr<UObject> StateListenerClass;


	// Rewards for completing/entering this state
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest|State")
	TArray<FQuestRewardEntry> Rewards;


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest|State")
	EQuestStatus DefaultStatus = EQuestStatus::Inactive;
};


// Top-level quest data (DataTable row)
USTRUCT(BlueprintType)
struct FQuestDataSimplified : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest", meta = (Categories = "Quest.ID"))
	FGameplayTag QuestTag;


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest")
	FString QuestName;


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest")
	FString QuestDescription;


	// You can either store states inline (array) or use a separate DataTable for states.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest")
	TArray<FQuestStateSimplified> States;


	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Quest", meta = (Categories = "Quest.State"))
	FGameplayTag StartingStateTag;
};