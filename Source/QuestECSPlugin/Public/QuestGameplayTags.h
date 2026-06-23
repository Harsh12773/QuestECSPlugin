#pragma once

#include "NativeGameplayTags.h"

/**
 * QuestGameplayTags
 * 
 * Namespace that declares all gameplay tags used by the Quest ECS Plugin.
 */
namespace QuestGameplayTags
{
	// Root Tags
	QUESTECSPLUGIN_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_ID);
	QUESTECSPLUGIN_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_State);
	QUESTECSPLUGIN_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Action);
	QUESTECSPLUGIN_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Reward);
}
