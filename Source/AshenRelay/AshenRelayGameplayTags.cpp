// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayGameplayTags.h"

namespace AshenRelayGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "State.Dead");
	UE_DEFINE_GAMEPLAY_TAG(State_Downed, "State.Downed");
	UE_DEFINE_GAMEPLAY_TAG(State_Control_Stunned, "State.Control.Stunned");
	UE_DEFINE_GAMEPLAY_TAG(State_Combo, "State.Combo");

	UE_DEFINE_GAMEPLAY_TAG(Ability_Strike, "Ability.Strike");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Strike, "Cooldown.Strike");

	UE_DEFINE_GAMEPLAY_TAG(Effect_Respawn_Clear, "Effect.Respawn.Clear");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Respawn_Persist, "Effect.Respawn.Persist");

	UE_DEFINE_GAMEPLAY_TAG(Data_Damage, "Data.Damage");
}
