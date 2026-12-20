// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** Result of a login or registration request; sent to the owning client as a uint8 RPC value. */
enum class ERelayLoginCode : uint8
{
	None,
	Success,
	Registered,
	BadInput,
	AccountExists,
	BadCredentials,
	AlreadyLoggedIn,
	Unavailable
};

inline const TCHAR* LoginCodeName(ERelayLoginCode Code)
{
	switch (Code)
	{
	case ERelayLoginCode::Success: return TEXT("Success");
	case ERelayLoginCode::Registered: return TEXT("Registered");
	case ERelayLoginCode::BadInput: return TEXT("BadInput");
	case ERelayLoginCode::AccountExists: return TEXT("AccountExists");
	case ERelayLoginCode::BadCredentials: return TEXT("BadCredentials");
	case ERelayLoginCode::AlreadyLoggedIn: return TEXT("AlreadyLoggedIn");
	case ERelayLoginCode::Unavailable: return TEXT("Unavailable");
	default: return TEXT("None");
	}
}

/** One persisted player account. Only the salted hash is stored; the plain password is never written. */
struct FAshenRelayAccount
{
	FString Id;
	FString Name;
	FString Salt;
	FString PasswordHash;
	FString CreatedAt;
};

/**
 *  Server-only account store persisted as JSON under Saved/AshenRelay/Accounts.json (or -AshenAccountFile=<path>).
 *  Passwords are hashed with a per-account random salt and iterated SHA-1. The implementation lives in
 *  AshenRelayGameMode.cpp so the module stays a fixed set of translation units for local manual builds.
 */
class FAshenRelayAccountStore
{
public:
	/** Loads an existing file; a missing file starts an empty store. Returns false only when a corrupt file was ignored. */
	bool Load(const FString& InFilePath);

	/** Registers a new account and persists it. Fails with BadInput or AccountExists. */
	bool Register(const FString& Name, const FString& Password, FAshenRelayAccount& OutAccount, ERelayLoginCode& OutFailure);

	/** Verifies credentials against the persisted salted hash. Fails with BadInput or BadCredentials. */
	bool Authenticate(const FString& Name, const FString& Password, FAshenRelayAccount& OutAccount, ERelayLoginCode& OutFailure) const;

	/** Names are 3-20 ASCII letters/digits, passwords 4-32 ASCII letters/digits. */
	static bool ValidateInput(const FString& Name, const FString& Password);
	static FString NormalizeName(const FString& Name);
	static FString HashPassword(const FString& Password, const FString& Salt);

	const FString& GetFilePath() const { return FilePath; }
	int32 Num() const { return Accounts.Num(); }

private:
	bool Save() const;
	const FAshenRelayAccount* FindByName(const FString& Name) const;

	TArray<FAshenRelayAccount> Accounts;
	FString FilePath;
};
