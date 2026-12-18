// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayPlayerState.h"
#include "AshenRelay.h"
#include "AshenRelayAttributeSet.h"
#include "AshenRelayCharacter.h"
#include "AshenRelayStarterAbility.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

AAshenRelayPlayerState::AAshenRelayPlayerState()
{
	PlayerSlot = INDEX_NONE;

	// Player-owned ASC: logically owned by this PlayerState, physically acting through the current Character.
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);

	// Mixed: full GameplayEffect data to the owning client, minimal data to simulated proxies. Mixed requires
	// the OwnerActor chain to reach the owning PlayerController; see HasOwningConnection() and BindAbilitySystemToAvatar.
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	AttributeSet = CreateDefaultSubobject<UAshenRelayAttributeSet>(TEXT("AshenRelayAttributeSet"));
	AbilitySystemComponent->AddAttributeSetSubobject(AttributeSet.Get());

	// Native default keeps the C++-only case working; the PlayerState Blueprint may override it.
	StartupAbilityClass = UAshenRelayStarterAbility::StaticClass();
}

void AAshenRelayPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Every client needs the seat. Re-sent only when the value changes; the default lifetime condition is fine.
	DOREPLIFETIME(AAshenRelayPlayerState, PlayerSlot);
}

UAbilitySystemComponent* AAshenRelayPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AAshenRelayPlayerState::BeginPlay()
{
	Super::BeginPlay();

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][BeginPlay] World=%s PlayerState=%s PlayerId=%d PlayerName=%s PlayerSlot=%d LocalRole=%s Owner=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), GetPlayerId(), *GetPlayerName(), PlayerSlot,
		*UEnum::GetValueAsString(GetLocalRole()), *GetNameSafe(GetOwner()));

	// The ASC exists as a default subobject in every world. Bind the GAS activation callback once here; the
	// guard makes later BindAbilitySystemToAvatar calls (respawn, duplicate OnRep) harmless.
	EnsureAbilityCallbacksBound();
}

void AAshenRelayPlayerState::SetPlayerSlot(int32 NewSlot)
{
	// Seat assignment is a server rule. A client call is ignored instead of overwriting replicated state locally.
	if (!HasAuthority() || NewSlot < 0 || PlayerSlot == NewSlot)
	{
		return;
	}

	PlayerSlot = NewSlot;

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][SetPlayerSlot] World=%s PlayerState=%s PlayerId=%d PlayerSlot=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), GetPlayerId(), PlayerSlot);
}

void AAshenRelayPlayerState::OnRep_PlayerSlot()
{
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][OnRep_PlayerSlot] World=%s PlayerState=%s PlayerId=%d PlayerSlot=%d LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), GetPlayerId(), PlayerSlot,
		*UEnum::GetValueAsString(GetLocalRole()));
}

void AAshenRelayPlayerState::BindAbilitySystemToAvatar(APawn* Avatar)
{
	if (!AbilitySystemComponent || !Avatar)
	{
		return;
	}

	// Only the Character that actually carries this PlayerState may bind it. This protects against a stale
	// OnRep/cleanup from an old pawn touching the state after a new pawn already owns it.
	if (Avatar->GetPlayerState<APlayerState>() != this)
	{
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][BindAbilitySystem][Skipped] World=%s PlayerId=%d Avatar=%s AvatarPlayerId=%d"),
			*GetPathNameSafe(GetWorld()), GetPlayerId(), *GetNameSafe(Avatar),
			Avatar->GetPlayerState<APlayerState>() ? Avatar->GetPlayerState<APlayerState>()->GetPlayerId() : INDEX_NONE);
		return;
	}

	const bool bAlreadyBound = AbilitySystemComponent->GetOwnerActor() == this && AbilitySystemComponent->GetAvatarActor() == Avatar;
	if (!bAlreadyBound)
	{
		// Owner stays this PlayerState; Avatar switches to the current Character on every (re)possession.
		// InitAbilityActorInfo resolves the PlayerController by walking PlayerState->GetOwner().
		AbilitySystemComponent->InitAbilityActorInfo(this, Avatar);

		const APlayerController* OwningPC = Cast<APlayerController>(GetOwner());
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][BindAbilitySystem] World=%s PlayerId=%d PlayerSlot=%d OwnerActor=%s AvatarActor=%s PSOwner=%s Connection=%d ReplicationMode=%d"),
			*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, *GetNameSafe(this), *GetNameSafe(Avatar),
			*GetNameSafe(OwningPC), (OwningPC && OwningPC->GetNetConnection()) ? 1 : 0,
			static_cast<int32>(AbilitySystemComponent->ReplicationMode));
	}
	else
	{
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][BindAbilitySystem][AlreadyBound] World=%s PlayerId=%d AvatarActor=%s"),
			*GetPathNameSafe(GetWorld()), GetPlayerId(), *GetNameSafe(Avatar));
	}

	EnsureAbilityCallbacksBound();

	if (HasAuthority())
	{
		// Abilities are server-authoritative and only granted once; clients receive the replicated ability specs.
		EnsureStartupAbilitiesGranted();
	}

	LogAbilitySystemState(TEXT("Bind"));
}

void AAshenRelayPlayerState::UnbindAbilitySystemAvatar(const APawn* Pawn)
{
	if (!AbilitySystemComponent || !Pawn)
	{
		return;
	}

	// The old pawn's cleanup may run after a new pawn has already bound the ASC (e.g. delayed EndPlay).
	// Only clear the avatar if it is still this pawn; otherwise the new binding must be preserved.
	if (AbilitySystemComponent->GetAvatarActor() != Pawn)
	{
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][UnbindAbilitySystem][Skipped] World=%s PlayerId=%d Pawn=%s CurrentAvatar=%s"),
			*GetPathNameSafe(GetWorld()), GetPlayerId(), *GetNameSafe(Pawn), *GetNameSafe(AbilitySystemComponent->GetAvatarActor()));
		return;
	}

	// Keep the OwnerActor (PlayerState) and its abilities; only remove the physical avatar. A new pawn will call
	// InitAbilityActorInfo(PlayerState, NewPawn) and rebind the same ASC instance.
	AbilitySystemComponent->InitAbilityActorInfo(this, nullptr);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][UnbindAbilitySystem] World=%s PlayerId=%d PlayerSlot=%d ClearedAvatar=%s Abilities=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, *GetNameSafe(Pawn), GetGrantedAbilityCount());
}

void AAshenRelayPlayerState::PrepareForRespawn(APawn* OldPawn)
{
	if (!HasAuthority() || !AbilitySystemComponent)
	{
		return;
	}

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][PrepareForRespawn][Begin] World=%s PlayerId=%d PlayerSlot=%d OldPawn=%s Avatar=%s Abilities=%d ActiveEffects=%d GrantCount=%d BindCount=%d ActivationCount=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, *GetNameSafe(OldPawn), *GetNameSafe(AbilitySystemComponent->GetAvatarActor()),
		GetGrantedAbilityCount(), AbilitySystemComponent->GetNumActiveGameplayEffects(),
		StartupGrantCount, AbilityCallbackBindCount, AbilityActivatedCallbackCount);

	// D01-02 reserves the respawn cleanup entry. The only rule implemented now is one that is safe without
	// any combat tags/effects: stop abilities still running on the old avatar. D03 extends this with the
	// reviewed policy: keep long-term abilities and remaining cooldowns, clear death/downed/control/combo
	// state, restore health/stamina per rules, and decide temporary buffs per effect configuration.
	AbilitySystemComponent->CancelAllAbilities();

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][PrepareForRespawn][End] World=%s PlayerId=%d PlayerSlot=%d Abilities=%d ActiveEffects=%d GrantCount=%d BindCount=%d ActivationCount=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot,
		GetGrantedAbilityCount(), AbilitySystemComponent->GetNumActiveGameplayEffects(),
		StartupGrantCount, AbilityCallbackBindCount, AbilityActivatedCallbackCount);

	LogAbilitySystemState(TEXT("PrepareForRespawn"));
}

void AAshenRelayPlayerState::EnsureStartupAbilitiesGranted()
{
	if (!HasAuthority() || !AbilitySystemComponent || bStartupAbilitiesGranted)
	{
		return;
	}

	// Set the guard before giving the ability: the flag means "grant path already executed", so any repeated
	// Possess/OnRep/Bind call for this PlayerState can never add a second copy of a long-term ability.
	bStartupAbilitiesGranted = true;

	TSubclassOf<UGameplayAbility> AbilityClass = StartupAbilityClass;
	if (!AbilityClass)
	{
		AbilityClass = UAshenRelayStarterAbility::StaticClass();
	}

	// SourceObject = this PlayerState so the granted spec has a stable source across pawn respawns.
	AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, this));
	++StartupGrantCount;

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][GrantStartupAbilities] World=%s PlayerId=%d PlayerSlot=%d Ability=%s AbilityCount=%d GrantCount=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, *GetNameSafe(AbilityClass.Get()), GetGrantedAbilityCount(), StartupGrantCount);
}

void AAshenRelayPlayerState::EnsureAbilityCallbacksBound()
{
	if (bAbilityCallbacksBound || !AbilitySystemComponent)
	{
		return;
	}

	bAbilityCallbacksBound = true;
	AbilitySystemComponent->AbilityActivatedCallbacks.AddUObject(this, &AAshenRelayPlayerState::HandleAbilityActivated);
	++AbilityCallbackBindCount;

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][BindAbilityCallbacks] World=%s PlayerId=%d PlayerSlot=%d BindCount=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, AbilityCallbackBindCount);
}

void AAshenRelayPlayerState::HandleAbilityActivated(UGameplayAbility* ActivatedAbility)
{
	++AbilityActivatedCallbackCount;

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][AbilityActivatedCallback] World=%s PlayerId=%d PlayerSlot=%d Ability=%s Count=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, *GetNameSafe(ActivatedAbility), AbilityActivatedCallbackCount);
}

AActor* AAshenRelayPlayerState::GetAbilitySystemOwnerActor() const
{
	return AbilitySystemComponent ? AbilitySystemComponent->GetOwnerActor() : nullptr;
}

AActor* AAshenRelayPlayerState::GetAbilitySystemAvatarActor() const
{
	return AbilitySystemComponent ? AbilitySystemComponent->GetAvatarActor() : nullptr;
}

bool AAshenRelayPlayerState::HasOwningConnection() const
{
	const APlayerController* OwningPC = Cast<APlayerController>(GetOwner());
	return OwningPC != nullptr && OwningPC->GetNetConnection() != nullptr;
}

int32 AAshenRelayPlayerState::GetGrantedAbilityCount() const
{
	return AbilitySystemComponent ? AbilitySystemComponent->GetActivatableAbilities().Num() : 0;
}

float AAshenRelayPlayerState::GetHealthValue() const
{
	return AttributeSet ? AttributeSet->GetHealth() : 0.f;
}

float AAshenRelayPlayerState::GetMaxHealthValue() const
{
	return AttributeSet ? AttributeSet->GetMaxHealth() : 0.f;
}

float AAshenRelayPlayerState::GetStaminaValue() const
{
	return AttributeSet ? AttributeSet->GetStamina() : 0.f;
}

float AAshenRelayPlayerState::GetMaxStaminaValue() const
{
	return AttributeSet ? AttributeSet->GetMaxStamina() : 0.f;
}

bool AAshenRelayPlayerState::ActivateStarterAbilityForTest()
{
	if (!HasAuthority() || !AbilitySystemComponent || !StartupAbilityClass)
	{
		return false;
	}

	// Direct server-side activation (no player input yet). The probe ability ends in the same frame, so the
	// activation callback count increases by exactly one per call; duplicate delegate bindings would show up as +2.
	const bool bActivated = AbilitySystemComponent->TryActivateAbilityByClass(StartupAbilityClass, true);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][ActivateStarterAbilityForTest] World=%s PlayerId=%d Result=%d ActivationCount=%d BindCount=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), bActivated ? 1 : 0, AbilityActivatedCallbackCount, AbilityCallbackBindCount);
	return bActivated;
}

bool AAshenRelayPlayerState::SetHealthForTest(float NewHealth)
{
	if (!HasAuthority() || !AttributeSet || !AbilitySystemComponent)
	{
		return false;
	}

	// Goes through the attribute accessor -> ASC::SetNumericAttributeBase, which marks the attribute and its
	// RepNotify for replication to every client (see UAshenRelayAttributeSet::OnRep_Health).
	AttributeSet->SetHealth(NewHealth);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][SetHealthForTest] World=%s PlayerId=%d NewHealth=%.1f Current=%.1f"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), NewHealth, AttributeSet->GetHealth());
	return true;
}

void AAshenRelayPlayerState::LogAbilitySystemState(const TCHAR* Stage) const
{
	const AAshenRelayCharacter* RelayCharacter = Cast<AAshenRelayCharacter>(GetPawn());
	const UAbilitySystemComponent* PawnASC = RelayCharacter ? RelayCharacter->GetAbilitySystemComponent() : nullptr;
	const bool bSameASC = PawnASC != nullptr && PawnASC == AbilitySystemComponent;

	// SameASC compares the ASC reached through Character::GetAbilitySystemComponent() (→ PlayerState) with the
	// PlayerState's own ASC. Owner/Avatar/Pawn validate the binding; counts validate grant/delegate uniqueness.
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][StateDump] Stage=%s World=%s PlayerId=%d PlayerSlot=%d PlayerState=%s Pawn=%s ASC=%s OwnerActor=%s AvatarActor=%s PawnASC=%s SameASC=%d AbilityCount=%d GrantCount=%d BindCount=%d ActivationCount=%d Health=%.1f MaxHealth=%.1f Stamina=%.1f Owner=%s Connection=%d ReplicationMode=%d"),
		Stage, *GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, *GetPathNameSafe(this), *GetPathNameSafe(GetPawn()),
		*GetPathNameSafe(AbilitySystemComponent), *GetPathNameSafe(AbilitySystemComponent ? AbilitySystemComponent->GetOwnerActor() : nullptr),
		*GetPathNameSafe(AbilitySystemComponent ? AbilitySystemComponent->GetAvatarActor() : nullptr), *GetPathNameSafe(PawnASC), bSameASC ? 1 : 0,
		GetGrantedAbilityCount(), StartupGrantCount, AbilityCallbackBindCount, AbilityActivatedCallbackCount,
		GetHealthValue(), GetMaxHealthValue(), GetStaminaValue(), *GetPathNameSafe(GetOwner()), HasOwningConnection() ? 1 : 0,
		static_cast<int32>(AbilitySystemComponent ? AbilitySystemComponent->ReplicationMode : EGameplayEffectReplicationMode::Full));
}
