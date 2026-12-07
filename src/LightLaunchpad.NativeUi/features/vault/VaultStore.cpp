#include "features/vault/VaultStore.h"
#include "Persistence.h"

#include <nlohmann/json.hpp>
#include <shlobj.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cwctype>

namespace llp::vault
{
namespace
{

constexpr uint8_t kVaultMagic[4] = { 'L', 'L', 'P', 'V' };
constexpr uint32_t kVaultVersion = 1;
constexpr uint32_t kFlagMasterPassword = 0x00000001u;
constexpr uint8_t kDpapiEntropy[] = "LightLaunchpad.Vault.DPAPI.v2";

int64_t NowUnixSeconds()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

std::wstring LowerW(const std::wstring& s)
{
    std::wstring out = s;
    for (wchar_t& ch : out) ch = static_cast<wchar_t>(std::towlower(ch));
    return out;
}

void WipeStdString(std::string& s) noexcept
{
    if (!s.empty())
    {
        SecureZeroMemory(&s[0], s.size());
        s.clear();
    }
}

void WipeStdWString(std::wstring& s) noexcept
{
    if (!s.empty())
    {
        SecureZeroMemory(&s[0], s.size() * sizeof(wchar_t));
        s.clear();
    }
}

void ScrubJsonPasswords(nlohmann::json& root) noexcept
{
    if (!root.is_object() || !root.contains("entries") || !root["entries"].is_array()) return;
    for (auto& item : root["entries"])
    {
        if (item.is_object() && item.contains("password") && item["password"].is_string())
        {
            auto& ref = item["password"].get_ref<std::string&>();
            WipeStdString(ref);
        }
    }
}

std::wstring GenerateHexId()
{
    uint8_t bytes[16]{};
    GenerateRandomBytes(bytes, sizeof(bytes));
    wchar_t hex[33]{};
    for (int i = 0; i < 16; ++i) std::swprintf(hex + i * 2, 3, L"%02x", bytes[i]);
    return std::wstring(hex, 32);
}

std::wstring DefaultVaultFilePath()
{
    wchar_t localAppData[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, localAppData)))
    {
        std::wstring dir = std::wstring(localAppData) + L"\\LightLaunchpad";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\vault.dat";
    }
    return L"vault.dat";
}

bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& out)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 32LL * 1024 * 1024)
    {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    DWORD read = 0;
    const bool ok = ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &read, nullptr) && read == out.size();
    CloseHandle(h);
    if (!ok) out.clear();
    return ok;
}

bool WriteFileAtomicWithBackup(const std::wstring& path, const std::vector<uint8_t>& bytes)
{
    const std::wstring tmpPath = path + L".tmp";
    const std::wstring bakPath = path + L".bak";

    HANDLE h = CreateFileW(tmpPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool writeOk = WriteFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)
        && written == bytes.size()
        && FlushFileBuffers(h);
    CloseHandle(h);
    if (!writeOk)
    {
        DeleteFileW(tmpPath.c_str());
        return false;
    }

    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        CopyFileW(path.c_str(), bakPath.c_str(), FALSE);
    }
    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

void AppendU32(std::vector<uint8_t>& v, uint32_t x)
{
    v.push_back(static_cast<uint8_t>(x & 0xFF));
    v.push_back(static_cast<uint8_t>((x >> 8) & 0xFF));
    v.push_back(static_cast<uint8_t>((x >> 16) & 0xFF));
    v.push_back(static_cast<uint8_t>((x >> 24) & 0xFF));
}

bool ReadU32(const std::vector<uint8_t>& v, size_t& off, uint32_t& out)
{
    if (off + 4 > v.size()) return false;
    out = static_cast<uint32_t>(v[off])
        | (static_cast<uint32_t>(v[off + 1]) << 8)
        | (static_cast<uint32_t>(v[off + 2]) << 16)
        | (static_cast<uint32_t>(v[off + 3]) << 24);
    off += 4;
    return true;
}

bool InspectHeaderFlags(const std::wstring& path, uint32_t& outFlags)
{
    std::vector<uint8_t> raw;
    if (!ReadFileBytes(path, raw) || raw.size() < 12) return false;
    if (std::memcmp(raw.data(), kVaultMagic, 4) != 0) return false;
    size_t off = 4;
    uint32_t ver = 0;
    if (!ReadU32(raw, off, ver) || ver != kVaultVersion) return false;
    return ReadU32(raw, off, outFlags);
}

} // namespace

VaultStore& VaultStore::Instance()
{
    static VaultStore inst;
    return inst;
}

VaultStore::VaultStore()
    : filePath_(DefaultVaultFilePath())
{
}

void VaultStore::SetStoragePath(const std::wstring& filePath)
{
    std::lock_guard<std::mutex> lock(mutex_);
    ClearInMemoryLocked();
    knownTargetKeysLower_.clear();
    filePath_ = filePath.empty() ? DefaultVaultFilePath() : filePath;
}

std::wstring VaultStore::StoragePath() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return filePath_;
}

bool VaultStore::HasVaultFile() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return GetFileAttributesW(filePath_.c_str()) != INVALID_FILE_ATTRIBUTES
        || GetFileAttributesW((filePath_ + L".bak").c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool VaultStore::RequiresMasterPassword() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (unlocked_) return hasMasterPassword_;
    uint32_t flags = 0;
    if (InspectHeaderFlags(filePath_, flags))
    {
        return (flags & kFlagMasterPassword) != 0;
    }
    if (InspectHeaderFlags(filePath_ + L".bak", flags))
    {
        return (flags & kFlagMasterPassword) != 0;
    }
    return false;
}

bool VaultStore::IsUnlocked() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return unlocked_;
}

size_t VaultStore::EntryCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return entries_.size();
}

void VaultStore::RefreshKnownTargetsLocked()
{
    knownTargetKeysLower_.clear();
    for (const auto& e : entries_)
    {
        knownTargetKeysLower_.insert(LowerW(e.targetKey));
    }
}

void VaultStore::ClearInMemoryLocked()
{
    for (auto& e : entries_) e.password.Wipe();
    entries_.clear();
    protectedDek_.Wipe();
    masterWrappedDek_.clear();
    unlocked_ = false;
}

void VaultStore::Lock()
{
    std::lock_guard<std::mutex> lock(mutex_);
    ClearInMemoryLocked();
}

void VaultStore::TouchActivity()
{
    std::lock_guard<std::mutex> lock(mutex_);
    lastActivitySec_ = NowUnixSeconds();
}

void VaultStore::CheckIdleAutoLock(int idleMinutes)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!unlocked_ || idleMinutes <= 0) return;
    if (lastActivitySec_ > 0 && (NowUnixSeconds() - lastActivitySec_) >= static_cast<int64_t>(idleMinutes) * 60)
    {
        ClearInMemoryLocked();
    }
}

bool VaultStore::HasEntryForTarget(const std::wstring& targetKey)
{
    if (targetKey.empty()) return false;
    const std::wstring needle = LowerW(targetKey);
    std::lock_guard<std::mutex> lock(mutex_);
    if (unlocked_)
    {
        return knownTargetKeysLower_.find(needle) != knownTargetKeysLower_.end();
    }
    if (knownTargetKeysLower_.find(needle) != knownTargetKeysLower_.end())
    {
        return true;
    }
    // In DPAPI-only mode when vault hasn't been unlocked yet in this session,
    // perform a one-shot read to populate non-sensitive target keys and immediately re-lock RAM secrets.
    uint32_t flags = 0;
    const bool hasHeader = InspectHeaderFlags(filePath_, flags) || InspectHeaderFlags(filePath_ + L".bak", flags);
    if (hasHeader && (flags & kFlagMasterPassword) == 0)
    {
        if (LoadFromDiskLocked(filePath_, nullptr) || LoadFromDiskLocked(filePath_ + L".bak", nullptr))
        {
            const bool found = knownTargetKeysLower_.find(needle) != knownTargetKeysLower_.end();
            ClearInMemoryLocked();
            return found;
        }
    }
    return false;
}

bool VaultStore::UnwrapDekLocked(
    const std::vector<uint8_t>& raw,
    const std::wstring* masterPassword,
    SecureByteBuffer& outDek,
    uint32_t& outFlags,
    std::vector<uint8_t>& outSalt,
    std::vector<uint8_t>& outWrappedDek,
    size_t& outPayloadOffset)
{
    if (raw.size() < 16 || std::memcmp(raw.data(), kVaultMagic, 4) != 0) return false;
    size_t off = 4;
    uint32_t version = 0;
    if (!ReadU32(raw, off, version) || version != kVaultVersion) return false;
    if (!ReadU32(raw, off, outFlags)) return false;

    uint32_t saltLen = 0;
    if (!ReadU32(raw, off, saltLen) || off + saltLen > raw.size()) return false;
    outSalt.assign(raw.begin() + static_cast<ptrdiff_t>(off), raw.begin() + static_cast<ptrdiff_t>(off + saltLen));
    off += saltLen;

    uint32_t wrappedLen = 0;
    if (!ReadU32(raw, off, wrappedLen) || wrappedLen == 0 || off + wrappedLen > raw.size()) return false;
    const uint8_t* wrappedPtr = raw.data() + off;
    outWrappedDek.assign(wrappedPtr, wrappedPtr + wrappedLen);
    off += wrappedLen;
    outPayloadOffset = off;

    if ((outFlags & kFlagMasterPassword) != 0)
    {
        if (!masterPassword || masterPassword->empty() || outSalt.size() != kSaltBytes) return false;
        if (wrappedLen != kGcmNonceBytes + kGcmTagBytes + kAes256KeyBytes) return false;

        std::string pwdUtf8 = llp::persistence::WideToUtf8(*masterPassword);
        SecureByteBuffer kek;
        const bool kdfOk = DeriveKeyPbkdf2Sha256(
            reinterpret_cast<const uint8_t*>(pwdUtf8.data()), pwdUtf8.size(),
            outSalt.data(), outSalt.size(),
            kPbkdf2Iterations, kek);
        WipeStdString(pwdUtf8);
        if (!kdfOk) return false;

        const uint8_t* nonce = wrappedPtr;
        const uint8_t* tag = wrappedPtr + kGcmNonceBytes;
        const uint8_t* ct = wrappedPtr + kGcmNonceBytes + kGcmTagBytes;
        return Aes256GcmDecrypt(kek.Data(), nonce, raw.data(), 12, ct, kAes256KeyBytes, tag, outDek);
    }

    // Security invariant: never downgrade a master-password unlock request to DPAPI-only fallback!
    if (masterPassword != nullptr) return false;

    return DpapiUnprotect(wrappedPtr, wrappedLen, kDpapiEntropy, sizeof(kDpapiEntropy) - 1, outDek)
        && outDek.Size() == kAes256KeyBytes;
}

bool VaultStore::LoadFromDiskLocked(const std::wstring& path, const std::wstring* masterPassword)
{
    std::vector<uint8_t> raw;
    if (!ReadFileBytes(path, raw)) return false;

    SecureByteBuffer dek;
    uint32_t flags = 0;
    std::vector<uint8_t> salt;
    std::vector<uint8_t> wrappedDek;
    size_t off = 0;
    if (!UnwrapDekLocked(raw, masterPassword, dek, flags, salt, wrappedDek, off)) return false;

    if (off + kGcmNonceBytes + kGcmTagBytes + 4 > raw.size()) return false;
    const uint8_t* pNonce = raw.data() + off; off += kGcmNonceBytes;
    const uint8_t* pTag = raw.data() + off; off += kGcmTagBytes;
    uint32_t ctLen = 0;
    if (!ReadU32(raw, off, ctLen) || off + ctLen != raw.size()) return false;

    SecureByteBuffer plainJson;
    if (!Aes256GcmDecrypt(dek.Data(), pNonce, raw.data(), 12, raw.data() + off, ctLen, pTag, plainJson))
        return false;

    nlohmann::json root;
    try
    {
        // Parse directly from SecureByteBuffer iterators (no unscrubbed intermediate std::string copy)
        const auto* beginPtr = reinterpret_cast<const char*>(plainJson.Data());
        const auto* endPtr = beginPtr + plainJson.Size();
        root = nlohmann::json::parse(beginPtr, endPtr);
        plainJson.Wipe();

        std::vector<VaultEntry> loaded;
        if (root.contains("entries") && root["entries"].is_array())
        {
            for (auto& item : root["entries"])
            {
                VaultEntry e;
                e.id = llp::persistence::Utf8ToWide(item.value("id", ""));
                e.targetKey = llp::persistence::Utf8ToWide(item.value("targetKey", ""));
                e.displayName = llp::persistence::Utf8ToWide(item.value("displayName", ""));
                e.username = llp::persistence::Utf8ToWide(item.value("username", ""));
                if (item.contains("password") && item["password"].is_string())
                {
                    auto& pwdUtf8 = item["password"].get_ref<std::string&>();
                    std::wstring pwdWide = llp::persistence::Utf8ToWide(pwdUtf8);
                    e.password = SecureWString(pwdWide.data(), pwdWide.size());
                    WipeStdWString(pwdWide);
                    WipeStdString(pwdUtf8);
                }
                e.notes = llp::persistence::Utf8ToWide(item.value("notes", ""));
                e.createdAt = item.value("createdAt", int64_t{ 0 });
                e.updatedAt = item.value("updatedAt", int64_t{ 0 });
                e.lastUsedAt = item.value("lastUsedAt", int64_t{ 0 });
                if (!e.id.empty() && !e.targetKey.empty()) loaded.push_back(std::move(e));
            }
        }
        ScrubJsonPasswords(root);

        ClearInMemoryLocked();
        entries_ = std::move(loaded);
        RefreshKnownTargetsLocked();
        hasMasterPassword_ = (flags & kFlagMasterPassword) != 0;
        masterSalt_ = std::move(salt);
        masterWrappedDek_ = hasMasterPassword_ ? std::move(wrappedDek) : std::vector<uint8_t>{};
        protectedDek_ = std::move(dek);
        if (!ProtectMemoryInPlace(protectedDek_))
        {
            ClearInMemoryLocked();
            return false;
        }
        unlocked_ = true;
        lastActivitySec_ = NowUnixSeconds();
        return true;
    }
    catch (...)
    {
        ScrubJsonPasswords(root);
        plainJson.Wipe();
        return false;
    }
}

bool VaultStore::UnlockWithDpapi()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (unlocked_)
    {
        lastActivitySec_ = NowUnixSeconds();
        return true;
    }

    if (GetFileAttributesW(filePath_.c_str()) == INVALID_FILE_ATTRIBUTES &&
        GetFileAttributesW((filePath_ + L".bak").c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        // Initialize fresh DPAPI-protected vault
        SecureByteBuffer dek(kAes256KeyBytes);
        if (!GenerateRandomBytes(dek.Data(), dek.Size())) return false;
        if (!ProtectMemoryInPlace(dek)) return false;
        ClearInMemoryLocked();
        protectedDek_ = std::move(dek);
        hasMasterPassword_ = false;
        masterSalt_.clear();
        masterWrappedDek_.clear();
        unlocked_ = true;
        lastActivitySec_ = NowUnixSeconds();
        return PersistLocked(false, {}, {});
    }

    if (LoadFromDiskLocked(filePath_, nullptr)) return true;

    // Never fall back to .bak if the primary vault requires a master password
    uint32_t primaryFlags = 0;
    if (InspectHeaderFlags(filePath_, primaryFlags) && (primaryFlags & kFlagMasterPassword) != 0)
    {
        return false;
    }
    return LoadFromDiskLocked(filePath_ + L".bak", nullptr);
}

bool VaultStore::UnlockWithMasterPassword(const std::wstring& masterPassword)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (masterPassword.empty()) return false;
    if (LoadFromDiskLocked(filePath_, &masterPassword)) return true;

    // Only attempt .bak recovery if the primary vault file is missing or structurally unreadable
    uint32_t primaryFlags = 0;
    if (InspectHeaderFlags(filePath_, primaryFlags))
    {
        return false;
    }
    return LoadFromDiskLocked(filePath_ + L".bak", &masterPassword);
}

bool VaultStore::PersistLocked(bool useMasterPassword, const std::vector<uint8_t>& salt, const std::vector<uint8_t>& wrappedDek)
{
    if (!unlocked_ || protectedDek_.Size() != kAes256KeyBytes) return false;

    SecureByteBuffer dek = protectedDek_;
    if (!UnprotectMemoryInPlace(dek)) return false;

    nlohmann::json root;
    root["schema"] = 2;
    root["entries"] = nlohmann::json::array();
    for (const auto& e : entries_)
    {
        std::wstring pwCopy = e.password.CopyToWString();
        std::string pwUtf8 = llp::persistence::WideToUtf8(pwCopy);
        WipeStdWString(pwCopy);
        root["entries"].push_back({
            { "id", llp::persistence::WideToUtf8(e.id) },
            { "targetKey", llp::persistence::WideToUtf8(e.targetKey) },
            { "displayName", llp::persistence::WideToUtf8(e.displayName) },
            { "username", llp::persistence::WideToUtf8(e.username) },
            { "password", pwUtf8 },
            { "notes", llp::persistence::WideToUtf8(e.notes) },
            { "createdAt", e.createdAt },
            { "updatedAt", e.updatedAt },
            { "lastUsedAt", e.lastUsedAt }
        });
        WipeStdString(pwUtf8);
    }
    std::string plainStr = root.dump();
    ScrubJsonPasswords(root);

    std::vector<uint8_t> out;
    out.insert(out.end(), kVaultMagic, kVaultMagic + 4);
    AppendU32(out, kVaultVersion);
    const uint32_t flags = useMasterPassword ? kFlagMasterPassword : 0u;
    AppendU32(out, flags);

    if (useMasterPassword)
    {
        if (salt.size() != kSaltBytes || wrappedDek.size() != kGcmNonceBytes + kGcmTagBytes + kAes256KeyBytes)
        {
            WipeStdString(plainStr);
            return false;
        }
        AppendU32(out, static_cast<uint32_t>(salt.size()));
        out.insert(out.end(), salt.begin(), salt.end());
        AppendU32(out, static_cast<uint32_t>(wrappedDek.size()));
        out.insert(out.end(), wrappedDek.begin(), wrappedDek.end());
    }
    else
    {
        std::vector<uint8_t> dpapiBlob;
        if (!DpapiProtect(dek.Data(), dek.Size(), kDpapiEntropy, sizeof(kDpapiEntropy) - 1, dpapiBlob))
        {
            WipeStdString(plainStr);
            return false;
        }
        AppendU32(out, 0u);
        AppendU32(out, static_cast<uint32_t>(dpapiBlob.size()));
        out.insert(out.end(), dpapiBlob.begin(), dpapiBlob.end());
    }

    uint8_t pNonce[kGcmNonceBytes]{};
    uint8_t pTag[kGcmTagBytes]{};
    if (!GenerateRandomBytes(pNonce, sizeof(pNonce)))
    {
        WipeStdString(plainStr);
        return false;
    }

    std::vector<uint8_t> ct;
    const bool encOk = Aes256GcmEncrypt(
        dek.Data(), pNonce,
        out.data(), 12,
        reinterpret_cast<const uint8_t*>(plainStr.data()), plainStr.size(),
        ct, pTag);
    WipeStdString(plainStr);
    if (!encOk) return false;

    out.insert(out.end(), pNonce, pNonce + kGcmNonceBytes);
    out.insert(out.end(), pTag, pTag + kGcmTagBytes);
    AppendU32(out, static_cast<uint32_t>(ct.size()));
    out.insert(out.end(), ct.begin(), ct.end());

    return WriteFileAtomicWithBackup(filePath_, out);
}

bool VaultStore::SetMasterPassword(const std::wstring& newMasterPassword)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!unlocked_ || newMasterPassword.empty() || protectedDek_.Size() != kAes256KeyBytes) return false;

    SecureByteBuffer dek = protectedDek_;
    if (!UnprotectMemoryInPlace(dek)) return false;

    std::vector<uint8_t> salt(kSaltBytes);
    if (!GenerateRandomBytes(salt.data(), salt.size())) return false;

    std::string pwdUtf8 = llp::persistence::WideToUtf8(newMasterPassword);
    SecureByteBuffer kek;
    const bool kdfOk = DeriveKeyPbkdf2Sha256(
        reinterpret_cast<const uint8_t*>(pwdUtf8.data()), pwdUtf8.size(),
        salt.data(), salt.size(), kPbkdf2Iterations, kek);
    WipeStdString(pwdUtf8);
    if (!kdfOk) return false;

    std::vector<uint8_t> header12;
    header12.insert(header12.end(), kVaultMagic, kVaultMagic + 4);
    AppendU32(header12, kVaultVersion);
    AppendU32(header12, kFlagMasterPassword);

    uint8_t dekNonce[kGcmNonceBytes]{};
    uint8_t dekTag[kGcmTagBytes]{};
    std::vector<uint8_t> wrappedDekCt;
    if (!GenerateRandomBytes(dekNonce, sizeof(dekNonce)) ||
        !Aes256GcmEncrypt(kek.Data(), dekNonce, header12.data(), 12, dek.Data(), dek.Size(), wrappedDekCt, dekTag))
        return false;

    std::vector<uint8_t> wrappedBlob;
    wrappedBlob.insert(wrappedBlob.end(), dekNonce, dekNonce + kGcmNonceBytes);
    wrappedBlob.insert(wrappedBlob.end(), dekTag, dekTag + kGcmTagBytes);
    wrappedBlob.insert(wrappedBlob.end(), wrappedDekCt.begin(), wrappedDekCt.end());

    if (!PersistLocked(true, salt, wrappedBlob)) return false;

    // Overwrite .bak with the newly master-password-wrapped vault so no legacy DPAPI backup remains on disk
    CopyFileW(filePath_.c_str(), (filePath_ + L".bak").c_str(), FALSE);
    hasMasterPassword_ = true;
    masterSalt_ = std::move(salt);
    masterWrappedDek_ = std::move(wrappedBlob);
    lastActivitySec_ = NowUnixSeconds();
    return true;
}

bool VaultStore::RemoveMasterPassword()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!unlocked_) return false;
    // Persist DPAPI format FIRST; only commit in-memory flags after disk write succeeds
    if (!PersistLocked(false, {}, {})) return false;
    hasMasterPassword_ = false;
    masterSalt_.clear();
    masterWrappedDek_.clear();
    lastActivitySec_ = NowUnixSeconds();
    return true;
}

std::vector<VaultEntrySummary> VaultStore::ListAllSummaries() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<VaultEntrySummary> out;
    if (!unlocked_) return out;
    out.reserve(entries_.size());
    for (const auto& e : entries_)
    {
        out.push_back({ e.id, e.targetKey, e.displayName, e.username, e.updatedAt, e.lastUsedAt });
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        if (a.lastUsedAt != b.lastUsedAt) return a.lastUsedAt > b.lastUsedAt;
        return a.updatedAt > b.updatedAt;
    });
    return out;
}

std::vector<VaultEntrySummary> VaultStore::FindByTarget(const std::wstring& targetKey) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<VaultEntrySummary> out;
    if (!unlocked_ || targetKey.empty()) return out;
    const std::wstring needle = LowerW(targetKey);
    for (const auto& e : entries_)
    {
        if (LowerW(e.targetKey) == needle)
        {
            out.push_back({ e.id, e.targetKey, e.displayName, e.username, e.updatedAt, e.lastUsedAt });
        }
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return a.lastUsedAt > b.lastUsedAt;
    });
    return out;
}

std::vector<VaultEntrySummary> VaultStore::Search(const std::wstring& query, const std::wstring& activeTargetKey) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<VaultEntrySummary> out;
    if (!unlocked_) return out;
    const std::wstring q = LowerW(query);
    const std::wstring activeLower = LowerW(activeTargetKey);

    struct Scored { VaultEntrySummary s; int score; };
    std::vector<Scored> scored;
    for (const auto& e : entries_)
    {
        const std::wstring tk = LowerW(e.targetKey);
        const std::wstring dn = LowerW(e.displayName);
        const std::wstring un = LowerW(e.username);
        int sc = 0;
        if (q.empty())
        {
            sc = (!activeLower.empty() && tk == activeLower) ? 1000 : 100;
        }
        else
        {
            if (tk == q) sc += 600;
            else if (tk.find(q) != std::wstring::npos) sc += 320;
            if (dn.find(q) != std::wstring::npos) sc += 240;
            if (un.find(q) != std::wstring::npos) sc += 180;
            if (sc == 0) continue;
            if (!activeLower.empty() && tk == activeLower) sc += 500;
        }
        scored.push_back({ { e.id, e.targetKey, e.displayName, e.username, e.updatedAt, e.lastUsedAt }, sc });
    }
    std::sort(scored.begin(), scored.end(), [](const Scored& a, const Scored& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.s.lastUsedAt > b.s.lastUsedAt;
    });
    out.reserve(scored.size());
    for (auto& x : scored) out.push_back(std::move(x.s));
    return out;
}

bool VaultStore::GetEntrySecret(const std::wstring& id, std::wstring& outUsername, SecureWString& outPassword, std::wstring* outTargetKey)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!unlocked_) return false;
    lastActivitySec_ = NowUnixSeconds();
    for (const auto& e : entries_)
    {
        if (e.id == id)
        {
            outUsername = e.username;
            outPassword = e.password;
            if (outTargetKey) *outTargetKey = e.targetKey;
            return true;
        }
    }
    return false;
}

bool VaultStore::MarkEntryUsed(const std::wstring& id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!unlocked_) return false;
    for (auto& e : entries_)
    {
        if (e.id == id)
        {
            e.lastUsedAt = NowUnixSeconds();
            lastActivitySec_ = e.lastUsedAt;
            return PersistLocked(hasMasterPassword_, masterSalt_, masterWrappedDek_);
        }
    }
    return false;
}

bool VaultStore::UpsertEntry(
    const std::wstring& targetKey,
    const std::wstring& displayName,
    const std::wstring& username,
    const std::wstring& password,
    const std::wstring& notes,
    const std::wstring& existingId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!unlocked_ || targetKey.empty() || password.empty()) return false;
    const int64_t now = NowUnixSeconds();
    lastActivitySec_ = now;

    const std::wstring tkLower = LowerW(targetKey);
    const std::wstring unLower = LowerW(username);

    for (auto& e : entries_)
    {
        const bool matchId = !existingId.empty() && e.id == existingId;
        const bool matchKeyUser = existingId.empty() && LowerW(e.targetKey) == tkLower && LowerW(e.username) == unLower;
        if (matchId || matchKeyUser)
        {
            e.targetKey = targetKey;
            e.displayName = displayName.empty() ? targetKey : displayName;
            e.username = username;
            e.password = SecureWString(password);
            e.notes = notes;
            e.updatedAt = now;
            RefreshKnownTargetsLocked();
            return PersistLocked(hasMasterPassword_, masterSalt_, masterWrappedDek_);
        }
    }

    VaultEntry ne;
    ne.id = GenerateHexId();
    ne.targetKey = targetKey;
    ne.displayName = displayName.empty() ? targetKey : displayName;
    ne.username = username;
    ne.password = SecureWString(password);
    ne.notes = notes;
    ne.createdAt = now;
    ne.updatedAt = now;
    ne.lastUsedAt = now;
    entries_.push_back(std::move(ne));
    RefreshKnownTargetsLocked();
    return PersistLocked(hasMasterPassword_, masterSalt_, masterWrappedDek_);
}

bool VaultStore::DeleteEntry(const std::wstring& id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!unlocked_) return false;
    for (auto it = entries_.begin(); it != entries_.end(); ++it)
    {
        if (it->id == id)
        {
            it->password.Wipe();
            entries_.erase(it);
            RefreshKnownTargetsLocked();
            lastActivitySec_ = NowUnixSeconds();
            return PersistLocked(hasMasterPassword_, masterSalt_, masterWrappedDek_);
        }
    }
    return false;
}

} // namespace llp::vault
