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

	/** D12-06 余烬护幕：受击伤害 -30% 的临时防御状态，由 Ember Mend 施加。 */
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_EmberWard);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Strike);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Strike);

	/** D12-01 player-role active skills: slot 0 Ember Nova, slot 1 Cinder Lance. */
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Nova);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Nova);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Lance);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Lance);

	/** D12-03 岗位第二技能（Q）：0 号 Ember Mend，1 号 Cinder Flare。 */
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_EmberMend);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_EmberMend);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_CinderFlare);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_CinderFlare);

	/** D12-09 岗位第三技能（R 终极技能，消耗余烬能量）：0 号 Ember Requiem，1 号 Cinder Cataclysm。 */
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_EmberRequiem);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_EmberRequiem);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_CinderCataclysm);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_CinderCataclysm);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Effect_Respawn_Clear);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Effect_Respawn_Persist);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Heal);

	/** D12-09 余烬能量 SetByCaller 数据标签。 */
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Energy);
}
