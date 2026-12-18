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

	/** Player-owned ability system. Replicated as a subobject of the PlayerState; Mixed replication mode. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	/** Player-owned attributes (Health/MaxHealth/Stamina/MaxStamina for now), registered as a spawned attribute set. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TObjectPtr<UAshenRelayAttributeSet> AttributeSet;

	/**
	 *  Long-term starter ability granted exactly once by the server. Defaults to the native D01-02 probe;
	 *  the PlayerState Blueprint can override it without touching code.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AshenRelay|GAS")
	TSubclassOf<UGameplayAbility> StartupAbilityClass;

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
	 *  D01-02 reserves the hook and stops active abilities on the old avatar; D03 owns the concrete rules for
	 *  keeping long-term abilities/cooldowns, clearing death/downed/control/combo state and restoring resources.
	 */
	void PrepareForRespawn(APawn* OldPawn);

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

	/** D01-02 probe (server only): activate the granted starter ability once. */
	UFUNCTION(BlueprintCallable, Category = "AshenRelay|GAS")
	bool ActivateStarterAbilityForTest();

	/** D01-02 probe (server only): set the Health base value to verify attribute replication and RepNotify. */
	UFUNCTION(BlueprintCallable, Category = "AshenRelay|GAS")
	bool SetHealthForTest(float NewHealth);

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

	/** Server only: grants StartupAbilityClass one time for this PlayerState; never re-granted after a respawn. */
	void EnsureStartupAbilitiesGranted();

	/** Binds AbilityActivatedCallbacks exactly once per ASC instance. */
	void EnsureAbilityCallbacksBound();

	/** Bound to ASC->AbilityActivatedCallbacks; counts calls so duplicate bindings would be visible. */
	void HandleAbilityActivated(UGameplayAbility* ActivatedAbility);

private:
	bool bStartupAbilitiesGranted = false;
	bool bAbilityCallbacksBound = false;
	int32 StartupGrantCount = 0;
	int32 AbilityCallbackBindCount = 0;
	int32 AbilityActivatedCallbackCount = 0;
};
