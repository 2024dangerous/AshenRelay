// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "Abilities/GameplayAbility.h"
#include "AshenRelayPlayerState.generated.h"

class UAbilitySystemComponent;
class UAshenRelayAttributeSet;

/**
 *  Per-player state that belongs to the player, not to the pawn.
 *
 *  APlayerState is spawned by the server while the PlayerController is created and is replicated to every client.
 *  It survives pawn destruction, so identity and GAS state live here while a new pawn reconnects to the same
 *  state. D01 added the server-assigned PlayerSlot; D01-02 adds the player's AbilitySystemComponent and
 *  attribute set (owner = this PlayerState, avatar = the current Character).
 */
UCLASS()
class AAshenRelayPlayerState : public APlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AAshenRelayPlayerState();

	/** IAbilitySystemInterface: returns this player's ASC for both the PlayerState and the forwarder on Character. */
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	/** Zero-based seat assigned by AAshenRelayGameMode at PostLogin. INDEX_NONE until assigned. Server-authoritative, replicated. */
	UPROPERTY(ReplicatedUsing = OnRep_PlayerSlot, BlueprintReadOnly, Category = "AshenRelay|Identity")
	int32 PlayerSlot = INDEX_NONE;

	/** Returns the stable seat of this player; stays the same across pawn respawns. */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Identity")
	int32 GetPlayerSlot() const { return PlayerSlot; }

	/** Server only. Called by AAshenRelayGameMode before the first pawn spawns for this player. */
	void SetPlayerSlot(int32 NewSlot);

	/** D10-01: true once the server authenticated an account for this connection. Replicated for the login UI. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "AshenRelay|Identity")
	bool bLoggedIn = false;

	/** D10-01: display name of the bound account, replicated so HUD and diagnostics read the same value. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "AshenRelay|Identity")
	FString AccountName;

	/** D10-01: account binding for this player; survives pawn respawns and reservation restore. Server only. */
	void SetAccountForServer(const FString& InAccountId, const FString& InAccountName);

	UFUNCTION(BlueprintPure, Category = "AshenRelay|Identity")
	bool IsLoggedIn() const { return bLoggedIn; }

	UFUNCTION(BlueprintPure, Category = "AshenRelay|Identity")
	FString GetAccountName() const { return AccountName; }

	/** Immutable account id used to match reservations after a client process restart. Empty until logged in. */
	const FString& GetAccountId() const { return AccountId; }

	/** Player-owned ability system. Replicated as a subobject of the PlayerState; Mixed replication mode. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	/** Player-owned attributes (Health/MaxHealth/Stamina/MaxStamina + non-replicated IncomingDamage). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TObjectPtr<UAshenRelayAttributeSet> AttributeSet;

	/** True from the moment Health reaches zero until PrepareForRespawn clears the death state. Replicated to all clients. */
	UPROPERTY(ReplicatedUsing = OnRep_IsDead, BlueprintReadOnly, Category = "AshenRelay|Combat")
	bool bIsDead = false;

	/** D12-07: replicated Ember Ward state for the HUD (mirrors Ember Mark; server-time based, cleared on respawn). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "AshenRelay|Combat")
	bool bEmberWardActive = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "AshenRelay|Combat")
	double EmberWardUntil = 0.0;

	/**
	 *  Long-term starter ability granted exactly once by the server. Defaults to the D03 strike ability;
	 *  the PlayerState Blueprint can override it without touching code.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TSubclassOf<UGameplayAbility> StartupAbilityClass;

	/** D12-01: active skill granted once to seat 0 (default Ember Nova). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TSubclassOf<UGameplayAbility> Slot0SkillAbilityClass;

	/** D12-01: active skill granted once to seat 1 (default Cinder Lance). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TSubclassOf<UGameplayAbility> Slot1SkillAbilityClass;

	/** D12-03: second (Q) skill granted once to seat 0 (default Ember Mend). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TSubclassOf<UGameplayAbility> Slot0SecondSkillAbilityClass;

	/** D12-03: second (Q) skill granted once to seat 1 (default Cinder Flare). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TSubclassOf<UGameplayAbility> Slot1SecondSkillAbilityClass;

	/** D12-09: third (R ultimate) skill granted once to seat 0 (default Ember Requiem). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TSubclassOf<UGameplayAbility> Slot0UltimateAbilityClass;

	/** D12-09: third (R ultimate) skill granted once to seat 1 (default Cinder Cataclysm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TSubclassOf<UGameplayAbility> Slot1UltimateAbilityClass;

	/** D12-09: Ember Energy required (and spent) by every seat's R ultimate. */
	static constexpr float UltimateEnergyCost = 100.f;

	/**
	 *  Called by the owning Character after PossessedBy (server) or OnRep_PlayerState / OnRep_Controller (client).
	 *  Initializes AbilityActorInfo(Owner=this PlayerState, Avatar=the Character) once references exist and rebinds
	 *  on a new pawn. Repeating it for the same avatar is a no-op.
	 */
	void BindAbilitySystemToAvatar(APawn* Avatar);

	/** Clears the ASC's AvatarActor only when it still points at Pawn, so a late old-pawn cleanup cannot clear a new binding. */
	void UnbindAbilitySystemAvatar(const APawn* Pawn);

	/**
	 *  Server-only respawn cleanup entry, called by GameMode::RespawnPlayer before the old pawn is unpossessed.
	 *  D03 rules: cancel active abilities, remove active effects without Effect.Respawn.Persist (death/downed/
	 *  control/combo/temporary buffs), keep long-term abilities and remaining cooldowns, clear the dead flag and
	 *  restore Health/Stamina to their maxima.
	 */
	void PrepareForRespawn(APawn* OldPawn);

	/** Flips the replicated dead flag (authoritative call). Movement lock is applied through the current Character. */
	void SetDeadState(bool bNewDead);

	/** True while the player is dead; blocks activation and further damage until respawn cleanup. */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	bool IsDead() const { return bIsDead; }

	/** D12-07 server only: marks the Ember Ward active for Duration seconds (called by Ember Mend). */
	void ApplyEmberWard(float Duration);

	/** D12-07 server only: clears the replicated Ember Ward state (respawn cleanup). */
	void ClearEmberWard();

	/** D12-07: true while Ember Ward is active; expiry is derived from the replicated server-time deadline. */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	bool IsEmberWardActive() const;

	/** D12-07: remaining Ember Ward seconds (0 when inactive or expired). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	float GetEmberWardSeconds() const;

	/** True when the replicated State.Dead gameplay tag is currently owned (independent check of GAS tag replication). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	bool HasDeadTag() const;

	/** Number of temporary respawn-cleared state tags currently owned (Downed + Stunned + Combo), 0..3. */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	int32 GetTemporaryStateTagCount() const;

	/** Remaining cooldown seconds for Cooldown.Strike; 0 when not cooling down. */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	float GetStrikeCooldownRemaining() const;

	/** D12-01: name of this seat's active skill (seat 0 Ember Nova, seat 1 Cinder Lance, empty for spectators). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	FString GetSkillName() const;

	/** D12-01: stamina cost of this seat's active skill (matches the native cost GameplayEffect). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	float GetSkillStaminaCost() const;

	/** D12-01: remaining cooldown of this seat's skill (Cooldown.Nova / Cooldown.Lance); 0 when ready. */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	float GetSkillCooldownRemaining() const;

	/** D12-01: true when the seat skill can be activated now (seated, alive, enough stamina, not cooling down). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	bool IsSkillReady() const;

	/** D12-01 server only: activate the seat skill through the normal GAS path. */
	bool TryActivateSkillForServer();

	/** D12-03: name of this seat's second skill (seat 0 Ember Mend, seat 1 Cinder Flare, empty for spectators). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	FString GetSecondSkillName() const;

	/** D12-03: stamina cost of this seat's second skill (matches the native cost GameplayEffect). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	float GetSecondSkillStaminaCost() const;

	/** D12-03: remaining cooldown of this seat's second skill (Cooldown.EmberMend / Cooldown.CinderFlare); 0 when ready. */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	float GetSecondSkillCooldownRemaining() const;

	/** D12-03: true when the second skill can be activated now (seated, alive, enough stamina, not cooling down). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	bool IsSecondSkillReady() const;

	/** D12-03 server only: activate the seat second skill through the normal GAS path. */
	bool TryActivateSecondSkillForServer();

	/** D12-09: name of this seat's R ultimate (seat 0 Ember Requiem, seat 1 Cinder Cataclysm, empty for spectators). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	FString GetUltimateName() const;

	/** D12-09: Ember Energy cost of the R ultimate (matches the native cost GameplayEffect). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	float GetUltimateEnergyCost() const { return UltimateEnergyCost; }

	/** D12-09: remaining cooldown of this seat's R ultimate (Cooldown.EmberRequiem / Cooldown.CinderCataclysm); 0 when ready. */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	float GetUltimateCooldownRemaining() const;

	/** D12-09: true when the R ultimate can be activated now (seated, alive, full Ember Energy, not cooling down). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|Combat")
	bool IsUltimateReady() const;

	/** D12-09 server only: activate the seat R ultimate through the normal GAS path. */
	bool TryActivateUltimateForServer();

	/** Number of active GameplayEffects on the player ASC (used by D03 probes to verify respawn cleanup). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	int32 GetActiveEffectCount() const;

	// --- Read-only diagnostics used by the PIE acceptance test (and useful for later UI/debug) ---
	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	AActor* GetAbilitySystemOwnerActor() const;

	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	AActor* GetAbilitySystemAvatarActor() const;

	/** True when the PlayerState's Owner is a PlayerController with a live net connection (required for Mixed replication). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	bool HasOwningConnection() const;

	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	int32 GetGrantedAbilityCount() const;

	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	int32 GetStartupGrantCount() const { return StartupGrantCount; }

	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	int32 GetAbilityCallbackBindCount() const { return AbilityCallbackBindCount; }

	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	int32 GetAbilityActivatedCallbackCount() const { return AbilityActivatedCallbackCount; }

	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	float GetHealthValue() const;

	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	float GetMaxHealthValue() const;

	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	float GetStaminaValue() const;

	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	float GetMaxStaminaValue() const;

	/** D12-09: replicated Ember Energy (0..MaxEmberEnergy). */
	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	float GetEmberEnergyValue() const;

	UFUNCTION(BlueprintPure, Category = "AshenRelay|GAS")
	float GetMaxEmberEnergyValue() const;

	/** D12-09 probe (server only): set the Ember Energy base value to test gain/cost/replication. */
	UFUNCTION(BlueprintCallable, Category = "AshenRelay|Combat")
	bool SetEmberEnergyForTest(float NewEnergy);

	/** D03 probe (server only): trigger the granted strike ability against Target through the normal GAS activation path. */
	UFUNCTION(BlueprintCallable, Category = "AshenRelay|Combat")
	bool ActivateStrikeForTest(AActor* Target);

	/** D03 probe (server only): apply damage to this player through the damage GameplayEffect pipeline. */
	UFUNCTION(BlueprintCallable, Category = "AshenRelay|Combat")
	bool ApplyDamageToSelfForTest(float Amount);

	/** D03 probe (server only): apply temporary combat tags (Downed/Stunned/Combo) and a temporary MaxStamina buff. */
	UFUNCTION(BlueprintCallable, Category = "AshenRelay|Combat")
	bool ApplyTemporaryStateForTest();

	/** D01-02 probe (server only): set the Health base value to verify attribute replication and RepNotify. */
	UFUNCTION(BlueprintCallable, Category = "AshenRelay|GAS")
	bool SetHealthForTest(float NewHealth);

	/** D03 probe (server only): set Stamina base value to test insufficient-cost rejection and replication. */
	UFUNCTION(BlueprintCallable, Category = "AshenRelay|Combat")
	bool SetStaminaForTest(float NewStamina);

	/**
	 *  Writes a compact, comparable ASC snapshot to the log. Works on the server and on clients, so external
	 *  dedicated-server runs (separate processes/logs) can be checked without the in-process PIE snapshot tool.
	 */
	void LogAbilitySystemState(const TCHAR* Stage) const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	/** Runs on clients when the replicated slot arrives (and when it changes later). */
	UFUNCTION()
	void OnRep_PlayerSlot();

	/** Runs on clients when the death flag changes; applies the movement lock/unlock to the current pawn. */
	UFUNCTION()
	void OnRep_IsDead();

	/** Server: Health reached zero through the damage pipeline. Marks dead, applies State.Dead and schedules respawn. */
	void HandleHealthDepleted();

	/** D12-01: the skill class for the current seat, or null for a spectator. */
	TSubclassOf<UGameplayAbility> GetSkillAbilityClass() const;

	/** D12-03: the second (Q) skill class for the current seat, or null for a spectator. */
	TSubclassOf<UGameplayAbility> GetSecondSkillAbilityClass() const;

	/** D12-09: the third (R ultimate) skill class for the current seat, or null for a spectator. */
	TSubclassOf<UGameplayAbility> GetUltimateAbilityClass() const;

	/** Server only: grants StartupAbilityClass one time for this PlayerState; never re-granted after a respawn. */
	void EnsureStartupAbilitiesGranted();

	/** Binds AbilityActivatedCallbacks exactly once per ASC instance. */
	void EnsureAbilityCallbacksBound();

	/** Bound to ASC->AbilityActivatedCallbacks; counts calls so duplicate bindings would be visible. */
	void HandleAbilityActivated(UGameplayAbility* ActivatedAbility);

private:
	FString AccountId;
	bool bStartupAbilitiesGranted = false;
	bool bAbilityCallbacksBound = false;
	int32 StartupGrantCount = 0;
	int32 AbilityCallbackBindCount = 0;
	int32 AbilityActivatedCallbackCount = 0;
};
