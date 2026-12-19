// Copyright Epic Games, Inc. All Rights Reserved.

#include "AshenRelayPlayerState.h"
#include "AshenRelay.h"
#include "AshenRelayAttributeSet.h"
#include "AshenRelayCharacter.h"
#include "AshenRelayCombatStatics.h"
#include "AshenRelayGameMode.h"
#include "AshenRelayGameplayEffects.h"
#include "AshenRelayGameplayTags.h"
#include "AshenRelayStrikeAbility.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "GameplayAbilitySpec.h"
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
	StartupAbilityClass = UAshenRelayStrikeAbility::StaticClass();
}

void AAshenRelayPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Every client needs the seat. Re-sent only when the value changes; the default lifetime condition is fine.
	DOREPLIFETIME(AAshenRelayPlayerState, PlayerSlot);

	// Death is part of the replicated result every client must observe (health 0 + State.Dead tag + dead flag).
	DOREPLIFETIME(AAshenRelayPlayerState, bIsDead);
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

	if (AttributeSet)
	{
		// On clients this delegate never fires because GameplayEffects only execute on the server.
		AttributeSet->OnHealthDepleted.AddUObject(this, &AAshenRelayPlayerState::HandleHealthDepleted);
		// Bind once per persistent ASC. Resolve the current avatar at notification time.
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UAshenRelayAttributeSet::GetHealthAttribute())
			.AddWeakLambda(this, [this](const FOnAttributeChangeData& Change)
			{
				if (Change.NewValue <= 0.f || Change.NewValue >= Change.OldValue || bIsDead) return;
				auto* Avatar = Cast<AAshenRelayCharacter>(AbilitySystemComponent->GetAvatarActor());
				if (IsValid(Avatar) && Avatar->GetPlayerState() == this)
				{
					Avatar->ReactToDamage();
				}
			});
	}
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

void AAshenRelayPlayerState::OnRep_IsDead()
{
	if (AAshenRelayCharacter* Character = Cast<AAshenRelayCharacter>(GetPawn()))
	{
		Character->ApplyDeadState(bIsDead);
	}

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][OnRep_IsDead] World=%s PlayerState=%s PlayerId=%d PlayerSlot=%d Dead=%d LocalRole=%s"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), GetPlayerId(), PlayerSlot, bIsDead ? 1 : 0,
		*UEnum::GetValueAsString(GetLocalRole()));
}

void AAshenRelayPlayerState::SetDeadState(bool bNewDead)
{
	if (!HasAuthority() || bIsDead == bNewDead)
	{
		return;
	}

	bIsDead = bNewDead;

	if (AAshenRelayCharacter* Character = Cast<AAshenRelayCharacter>(GetPawn()))
	{
		Character->ApplyDeadState(bIsDead);
	}

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][SetDeadState] World=%s PlayerState=%s PlayerId=%d PlayerSlot=%d Dead=%d"),
		*GetPathNameSafe(GetWorld()), *GetNameSafe(this), GetPlayerId(), PlayerSlot, bIsDead ? 1 : 0);
}

void AAshenRelayPlayerState::HandleHealthDepleted()
{
	if (!HasAuthority() || bIsDead || !AbilitySystemComponent)
	{
		return;
	}

	SetDeadState(true);

	// State.Dead is a GAS-owned tag: abilities list it in ActivationBlockedTags and damage rejects dead targets.
	// It intentionally has no Effect.Respawn.Persist tag, so PrepareForRespawn removes it with the other temp state.
	FGameplayEffectSpecHandle DeathSpec = AbilitySystemComponent->MakeOutgoingSpec(UAshenRelayDeathStateEffect::StaticClass(), 1.f, AbilitySystemComponent->MakeEffectContext());
	if (DeathSpec.IsValid() && DeathSpec.Data.IsValid())
	{
		AbilitySystemComponent->ApplyGameplayEffectSpecToSelf(*DeathSpec.Data);
	}
	else
	{
		UE_LOG(LogAshenRelay, Warning, TEXT("[PIE Net][AAshenRelayPlayerState][Death] Failed to create death-state spec World=%s PlayerId=%d"),
			*GetPathNameSafe(GetWorld()), GetPlayerId());
	}

	// Stop any action that was still running when health reached zero.
	AbilitySystemComponent->CancelAllAbilities();

	LogAbilitySystemState(TEXT("Died"));

	// GameMode owns flow timing: schedule the authoritative respawn after RespawnDelay.
	APlayerController* OwningController = Cast<APlayerController>(GetOwner());
	UWorld* World = GetWorld();
	AAshenRelayGameMode* GameMode = World ? World->GetAuthGameMode<AAshenRelayGameMode>() : nullptr;
	if (OwningController && GameMode)
	{
		GameMode->NotifyPlayerDied(OwningController);
	}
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
	if (!HasAuthority() || !AbilitySystemComponent || !AttributeSet)
	{
		return;
	}

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][PrepareForRespawn][Begin] World=%s PlayerId=%d PlayerSlot=%d OldPawn=%s Avatar=%s Dead=%d DeadTag=%d TempTags=%d Abilities=%d ActiveEffects=%d CooldownRemaining=%.2f Health=%.1f Stamina=%.1f GrantCount=%d BindCount=%d ActivationCount=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, *GetNameSafe(OldPawn), *GetNameSafe(AbilitySystemComponent->GetAvatarActor()),
		bIsDead ? 1 : 0, HasDeadTag() ? 1 : 0, GetTemporaryStateTagCount(), GetGrantedAbilityCount(), GetActiveEffectCount(),
		GetStrikeCooldownRemaining(), AttributeSet->GetHealth(), AttributeSet->GetStamina(),
		StartupGrantCount, AbilityCallbackBindCount, AbilityActivatedCallbackCount);

	// D03 respawn policy (approved in D01-02 review):
	// 1. Stop abilities still running on the old avatar.
	AbilitySystemComponent->CancelAllAbilities();

	// 2. Active effects default to "clear on respawn"; only effects tagged Effect.Respawn.Persist survive.
	//    This clears death/downed/control/combo and temporary buffs while keeping cooldowns and their remaining time.
	int32 RemovedEffects = 0;
	int32 KeptEffects = 0;
	const TArray<FActiveGameplayEffectHandle> ActiveHandles = AbilitySystemComponent->GetActiveGameplayEffects().GetAllActiveEffectHandles();
	for (const FActiveGameplayEffectHandle& Handle : ActiveHandles)
	{
		const FActiveGameplayEffect* ActiveEffect = AbilitySystemComponent->GetActiveGameplayEffect(Handle);
		if (!ActiveEffect)
		{
			continue;
		}

		FGameplayTagContainer AssetTags;
		ActiveEffect->Spec.GetAllAssetTags(AssetTags);
		const bool bPersist = AssetTags.HasTag(AshenRelayGameplayTags::Effect_Respawn_Persist);
		UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][PrepareForRespawn][Effect] World=%s PlayerId=%d Action=%s Effect=%s AssetTags=%s Remaining=%.2f"),
			*GetPathNameSafe(GetWorld()), GetPlayerId(), bPersist ? TEXT("Keep") : TEXT("Remove"),
			*GetNameSafe(ActiveEffect->Spec.Def), *AssetTags.ToString(),
			ActiveEffect->GetTimeRemaining(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f));

		if (bPersist)
		{
			++KeptEffects;
			continue;
		}

		if (AbilitySystemComponent->RemoveActiveGameplayEffect(Handle))
		{
			++RemovedEffects;
		}
	}

	// 3. Clear the replicated dead flag and the movement lock; removing the death effect above clears State.Dead.
	SetDeadState(false);

	// 4. Restore resources after persistent effects were kept and temporary max-resource buffs were removed.
	AttributeSet->SetIncomingDamage(0.f);
	AttributeSet->SetHealth(AttributeSet->GetMaxHealth());
	AttributeSet->SetStamina(AttributeSet->GetMaxStamina());

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][PrepareForRespawn][End] World=%s PlayerId=%d PlayerSlot=%d Dead=%d DeadTag=%d TempTags=%d Abilities=%d ActiveEffects=%d RemovedEffects=%d KeptEffects=%d CooldownRemaining=%.2f Health=%.1f MaxHealth=%.1f Stamina=%.1f MaxStamina=%.1f GrantCount=%d BindCount=%d ActivationCount=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, bIsDead ? 1 : 0, HasDeadTag() ? 1 : 0,
		GetTemporaryStateTagCount(), GetGrantedAbilityCount(), GetActiveEffectCount(), RemovedEffects, KeptEffects,
		GetStrikeCooldownRemaining(), AttributeSet->GetHealth(), AttributeSet->GetMaxHealth(),
		AttributeSet->GetStamina(), AttributeSet->GetMaxStamina(),
		StartupGrantCount, AbilityCallbackBindCount, AbilityActivatedCallbackCount);

	LogAbilitySystemState(TEXT("PrepareForRespawn"));
}

bool AAshenRelayPlayerState::HasDeadTag() const
{
	return AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Dead);
}

int32 AAshenRelayPlayerState::GetTemporaryStateTagCount() const
{
	if (!AbilitySystemComponent)
	{
		return 0;
	}

	int32 Count = 0;
	if (AbilitySystemComponent->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Downed))
	{
		++Count;
	}
	if (AbilitySystemComponent->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Control_Stunned))
	{
		++Count;
	}
	if (AbilitySystemComponent->HasMatchingGameplayTag(AshenRelayGameplayTags::State_Combo))
	{
		++Count;
	}
	return Count;
}

float AAshenRelayPlayerState::GetStrikeCooldownRemaining() const
{
	if (!AbilitySystemComponent)
	{
		return 0.f;
	}

	FGameplayTagContainer CooldownTags;
	CooldownTags.AddTag(AshenRelayGameplayTags::Cooldown_Strike);
	const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(CooldownTags);
	TArray<float> RemainingTimes = AbilitySystemComponent->GetActiveEffectsTimeRemaining(Query);
	float MaxRemaining = 0.f;
	for (const float Remaining : RemainingTimes)
	{
		MaxRemaining = FMath::Max(MaxRemaining, Remaining);
	}
	return FMath::Max(0.f, MaxRemaining);
}

int32 AAshenRelayPlayerState::GetActiveEffectCount() const
{
	return AbilitySystemComponent ? AbilitySystemComponent->GetNumActiveGameplayEffects() : 0;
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
		AbilityClass = UAshenRelayStrikeAbility::StaticClass();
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

bool AAshenRelayPlayerState::ActivateStrikeForTest(AActor* Target)
{
	if (!HasAuthority() || !AbilitySystemComponent || !StartupAbilityClass)
	{
		return false;
	}

	const FGameplayAbilitySpec* Spec = AbilitySystemComponent->FindAbilitySpecFromClass(StartupAbilityClass);
	if (!Spec)
	{
		return false;
	}

	FGameplayEventData Payload;
	Payload.EventTag = AshenRelayGameplayTags::Ability_Strike;
	Payload.Instigator = GetPawn();
	Payload.Target = Target;

	const bool bActivated = AbilitySystemComponent->InternalTryActivateAbility(Spec->Handle, FPredictionKey(), nullptr, nullptr, &Payload);
	const FGameplayAbilitySpec* CurrentSpec = AbilitySystemComponent->FindAbilitySpecFromClass(StartupAbilityClass);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][ActivateStrikeForTest] World=%s PlayerId=%d PlayerSlot=%d Target=%s Result=%d Stamina=%.1f CooldownRemaining=%.2f ActivationCount=%d BindCount=%d SpecFound=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, *GetNameSafe(Target), bActivated ? 1 : 0,
		GetStaminaValue(), GetStrikeCooldownRemaining(), AbilityActivatedCallbackCount, AbilityCallbackBindCount, CurrentSpec ? 1 : 0);
	return bActivated;
}

bool AAshenRelayPlayerState::ApplyDamageToSelfForTest(float Amount)
{
	if (!HasAuthority() || !AbilitySystemComponent)
	{
		return false;
	}

	const bool bApplied = UAshenRelayCombatStatics::ApplyDamage(AbilitySystemComponent, AbilitySystemComponent, Amount);
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][ApplyDamageToSelfForTest] World=%s PlayerId=%d PlayerSlot=%d Applied=%d Amount=%.1f Health=%.1f Dead=%d DeadTag=%d"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, bApplied ? 1 : 0, Amount,
		GetHealthValue(), bIsDead ? 1 : 0, HasDeadTag() ? 1 : 0);
	return bApplied;
}

bool AAshenRelayPlayerState::ApplyTemporaryStateForTest()
{
	if (!HasAuthority() || !AbilitySystemComponent)
	{
		return false;
	}

	auto ApplyEffect = [this](TSubclassOf<UGameplayEffect> EffectClass) -> bool
	{
		FGameplayEffectSpecHandle SpecHandle = AbilitySystemComponent->MakeOutgoingSpec(EffectClass, 1.f, AbilitySystemComponent->MakeEffectContext());
		if (!SpecHandle.IsValid() || !SpecHandle.Data.IsValid())
		{
			return false;
		}
		return AbilitySystemComponent->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data).IsValid();
	};

	const bool bStateApplied = ApplyEffect(UAshenRelayTemporaryCombatStateEffect::StaticClass());
	const bool bBuffApplied = ApplyEffect(UAshenRelayTemporaryBuffEffect::StaticClass());
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][ApplyTemporaryStateForTest] World=%s PlayerId=%d PlayerSlot=%d StateApplied=%d BuffApplied=%d TempTags=%d ActiveEffects=%d Health=%.1f MaxHealth=%.1f Stamina=%.1f MaxStamina=%.1f"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, bStateApplied ? 1 : 0, bBuffApplied ? 1 : 0,
		GetTemporaryStateTagCount(), GetActiveEffectCount(), GetHealthValue(), GetMaxHealthValue(), GetStaminaValue(), GetMaxStaminaValue());
	return bStateApplied && bBuffApplied;
}

bool AAshenRelayPlayerState::SetHealthForTest(float NewHealth)
{
	if (!HasAuthority() || !AttributeSet || !AbilitySystemComponent)
	{
		return false;
	}

	// Goes through the attribute accessor -> ASC::SetNumericAttributeBase, which marks the attribute and its
	// RepNotify for replication to every client (see UAshenRelayAttributeSet::OnRep_Health). PreAttributeChange clamps.
	AttributeSet->SetHealth(NewHealth);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][SetHealthForTest] World=%s PlayerId=%d NewHealth=%.1f Current=%.1f"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), NewHealth, AttributeSet->GetHealth());
	return true;
}

bool AAshenRelayPlayerState::SetStaminaForTest(float NewStamina)
{
	if (!HasAuthority() || !AttributeSet || !AbilitySystemComponent)
	{
		return false;
	}

	AttributeSet->SetStamina(NewStamina);

	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][SetStaminaForTest] World=%s PlayerId=%d NewStamina=%.1f Current=%.1f"),
		*GetPathNameSafe(GetWorld()), GetPlayerId(), NewStamina, AttributeSet->GetStamina());
	return true;
}

void AAshenRelayPlayerState::LogAbilitySystemState(const TCHAR* Stage) const
{
	const AAshenRelayCharacter* RelayCharacter = Cast<AAshenRelayCharacter>(GetPawn());
	const UAbilitySystemComponent* PawnASC = RelayCharacter ? RelayCharacter->GetAbilitySystemComponent() : nullptr;
	const bool bSameASC = PawnASC != nullptr && PawnASC == AbilitySystemComponent;

	// SameASC compares the ASC reached through Character::GetAbilitySystemComponent() (→ PlayerState) with the
	// PlayerState's own ASC. Owner/Avatar/Pawn validate the binding; counts validate grant/delegate uniqueness.
	UE_LOG(LogAshenRelay, Log, TEXT("[PIE Net][AAshenRelayPlayerState][StateDump] Stage=%s World=%s PlayerId=%d PlayerSlot=%d PlayerState=%s Pawn=%s ASC=%s OwnerActor=%s AvatarActor=%s PawnASC=%s SameASC=%d AbilityCount=%d GrantCount=%d BindCount=%d ActivationCount=%d Health=%.1f MaxHealth=%.1f Stamina=%.1f MaxStamina=%.1f Dead=%d DeadTag=%d TempTags=%d CooldownRemaining=%.2f ActiveEffects=%d Owner=%s Connection=%d ReplicationMode=%d"),
		Stage, *GetPathNameSafe(GetWorld()), GetPlayerId(), PlayerSlot, *GetPathNameSafe(this), *GetPathNameSafe(GetPawn()),
		*GetPathNameSafe(AbilitySystemComponent), *GetPathNameSafe(AbilitySystemComponent ? AbilitySystemComponent->GetOwnerActor() : nullptr),
		*GetPathNameSafe(AbilitySystemComponent ? AbilitySystemComponent->GetAvatarActor() : nullptr), *GetPathNameSafe(PawnASC), bSameASC ? 1 : 0,
		GetGrantedAbilityCount(), StartupGrantCount, AbilityCallbackBindCount, AbilityActivatedCallbackCount,
		GetHealthValue(), GetMaxHealthValue(), GetStaminaValue(), GetMaxStaminaValue(),
		bIsDead ? 1 : 0, HasDeadTag() ? 1 : 0, GetTemporaryStateTagCount(), GetStrikeCooldownRemaining(), GetActiveEffectCount(),
		*GetPathNameSafe(GetOwner()), HasOwningConnection() ? 1 : 0,
		static_cast<int32>(AbilitySystemComponent ? AbilitySystemComponent->ReplicationMode : EGameplayEffectReplicationMode::Full));
}
