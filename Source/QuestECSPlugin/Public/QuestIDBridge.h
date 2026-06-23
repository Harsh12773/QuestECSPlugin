#pragma once

#include "CoreMinimal.h"
#include "QuestECS.h" // contains FQuestEntityID
#include "QuestIDBridge.generated.h"

// Blueprint-safe Quest ID wrapper
USTRUCT(BlueprintType)
struct FQuestID
{
	GENERATED_BODY()

private:
	// Internal ECS ID
	FQuestEntityID Internal;

public:
	FQuestID() : Internal(FQuestEntityID::Invalid()) {}
	FQuestID(FQuestEntityID InID) : Internal(InID) {}

	// Give subsystem access
	friend class UQuestSubsystem;
};
