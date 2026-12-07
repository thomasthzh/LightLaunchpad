#pragma once

#include "features/vault/VaultCrypto.h"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace llp::vault
{

struct VaultEntry
{
    std::wstring id;
    std::wstring targetKey;   // Normalized eTLD+1 (e.g. "github.com") or desktop app (e.g. "app:QQ", "app:Foxmail")
    std::wstring displayName; // Friendly site/app label
    std::wstring username;
    SecureWString password;
    std::wstring notes;
    int64_t createdAt = 0;
    int64_t updatedAt = 0;
    int64_t lastUsedAt = 0;
};

struct VaultEntrySummary
{
    std::wstring id;
    std::wstring targetKey;
    std::wstring displayName;
    std::wstring username;
    int64_t updatedAt = 0;
    int64_t lastUsedAt = 0;
};

class VaultStore
{
public:
    static VaultStore& Instance();

    void SetStoragePath(const std::wstring& filePath);
    std::wstring StoragePath() const;

    bool HasVaultFile() const;
    bool RequiresMasterPassword() const;
    bool IsUnlocked() const;
    size_t EntryCount() const;

    // Unlock using Windows DPAPI user credentials (when master password is not configured).
    // Automatically initializes a fresh encrypted vault if vault.dat does not yet exist.
    bool UnlockWithDpapi();

    // Unlock using user-configured master password (PBKDF2-HMAC-SHA256 310k + AES-256-GCM).
    bool UnlockWithMasterPassword(const std::wstring& masterPassword);

    // Immediately scrubs DEK and all decrypted entries from RAM via SecureZeroMemory.
    void Lock();

    // Master password management (must be unlocked first).
    bool SetMasterPassword(const std::wstring& newMasterPassword);
    bool RemoveMasterPassword();

    // Query summaries (never copies plaintext password unless GetEntrySecret is explicitly called).
    std::vector<VaultEntrySummary> ListAllSummaries() const;
    std::vector<VaultEntrySummary> FindByTarget(const std::wstring& targetKey) const;
    std::vector<VaultEntrySummary> Search(const std::wstring& query, const std::wstring& activeTargetKey = L"") const;

    // Safe target-key existence check (works even while locked using the non-sensitive known target set,
    // and in DPAPI-only mode can perform a read-only check so LoginMonitor never re-prompts saved sites).
    bool HasEntryForTarget(const std::wstring& targetKey);

    bool GetEntrySecret(const std::wstring& id, std::wstring& outUsername, SecureWString& outPassword, std::wstring* outTargetKey = nullptr);
    bool MarkEntryUsed(const std::wstring& id);

    // Creates or updates an entry by (targetKey + username) or explicit id, then atomically persists vault.dat + .bak.
    bool UpsertEntry(
        const std::wstring& targetKey,
        const std::wstring& displayName,
        const std::wstring& username,
        const std::wstring& password,
        const std::wstring& notes = L"",
        const std::wstring& existingId = L"");

    bool DeleteEntry(const std::wstring& id);

    // Auto-lock helper: locks vault if idle for longer than idleMinutes.
    void CheckIdleAutoLock(int idleMinutes = 15);
    void TouchActivity();

private:
    VaultStore();
    bool PersistLocked(bool useMasterPassword, const std::vector<uint8_t>& salt, const std::vector<uint8_t>& wrappedDek);
    bool LoadFromDiskLocked(const std::wstring& path, const std::wstring* masterPassword);
    bool UnwrapDekLocked(const std::vector<uint8_t>& fileBytes, const std::wstring* masterPassword, SecureByteBuffer& outDek, uint32_t& outFlags, std::vector<uint8_t>& outSalt, std::vector<uint8_t>& outWrappedDek, size_t& outPayloadOffset);
    void ClearInMemoryLocked();
    void RefreshKnownTargetsLocked();

    mutable std::mutex mutex_;
    std::wstring filePath_;
    bool unlocked_ = false;
    bool hasMasterPassword_ = false;
    std::vector<uint8_t> masterSalt_;
    std::vector<uint8_t> masterWrappedDek_; // KEK-encrypted DEK blob (never plaintext), kept in RAM for safe PersistLocked after .bak recovery
    SecureByteBuffer protectedDek_; // 32-byte DEK encrypted in-process with CryptProtectMemory
    std::vector<VaultEntry> entries_;
    std::unordered_set<std::wstring> knownTargetKeysLower_; // Non-sensitive domain/app keys for deduping LoginMonitor prompts while locked
    int64_t lastActivitySec_ = 0;
};

} // namespace llp::vault
