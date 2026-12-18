// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"

/**
 * Native gameplay tags used by AshenRelay combat. Defining them in C++ avoids depending on tag-table entries
 * and makes the tags available to both the dedicated server and clients without extra assets.
 */
namespace AshenRelayGameplayTags
{
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Downed);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Control_Stunned);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Combo);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Strike);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Strike);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Effect_Respawn_Clear);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Effect_Respawn_Persist);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);
}
