// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayGameplayTags.h"

namespace AshenRelayGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "State.Dead");
	UE_DEFINE_GAMEPLAY_TAG(State_Downed, "State.Downed");
	UE_DEFINE_GAMEPLAY_TAG(State_Control_Stunned, "State.Control.Stunned");
	UE_DEFINE_GAMEPLAY_TAG(State_Combo, "State.Combo");
	UE_DEFINE_GAMEPLAY_TAG(State_EmberWard, "State.EmberWard");

	UE_DEFINE_GAMEPLAY_TAG(Ability_Strike, "Ability.Strike");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Strike, "Cooldown.Strike");

	UE_DEFINE_GAMEPLAY_TAG(Ability_Nova, "Ability.Nova");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Nova, "Cooldown.Nova");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Lance, "Ability.Lance");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Lance, "Cooldown.Lance");

	UE_DEFINE_GAMEPLAY_TAG(Ability_EmberMend, "Ability.EmberMend");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_EmberMend, "Cooldown.EmberMend");
	UE_DEFINE_GAMEPLAY_TAG(Ability_CinderFlare, "Ability.CinderFlare");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_CinderFlare, "Cooldown.CinderFlare");

	UE_DEFINE_GAMEPLAY_TAG(Ability_EmberRequiem, "Ability.EmberRequiem");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_EmberRequiem, "Cooldown.EmberRequiem");
	UE_DEFINE_GAMEPLAY_TAG(Ability_CinderCataclysm, "Ability.CinderCataclysm");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_CinderCataclysm, "Cooldown.CinderCataclysm");

	UE_DEFINE_GAMEPLAY_TAG(Effect_Respawn_Clear, "Effect.Respawn.Clear");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Respawn_Persist, "Effect.Respawn.Persist");

	UE_DEFINE_GAMEPLAY_TAG(Data_Damage, "Data.Damage");
	UE_DEFINE_GAMEPLAY_TAG(Data_Heal, "Data.Heal");
	UE_DEFINE_GAMEPLAY_TAG(Data_Energy, "Data.Energy");
}
