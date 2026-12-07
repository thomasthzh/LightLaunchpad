#include "features/vault/BrowserDomainResolver.h"
#include "features/vault/VaultCrypto.h"
#include "features/vault/VaultStore.h"

#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace
{
int g_pass = 0;
int g_fail = 0;

void Check(bool cond, const char* name)
{
    if (cond) ++g_pass;
    else { ++g_fail; std::cerr << "FAIL: " << name << "\n"; }
}
} // namespace

int main()
{
    using namespace llp::vault;

    // 1. AES-256-GCM encrypt/decrypt roundtrip + tamper detection (ciphertext, tag, AAD)
    {
        uint8_t key[kAes256KeyBytes]{};
        uint8_t nonce[kGcmNonceBytes]{};
        Check(GenerateRandomBytes(key, sizeof(key)) && GenerateRandomBytes(nonce, sizeof(nonce)), "CSPRNG generates key & nonce");

        const char* aad = "LLPV-v1-header";
        const char* msg = "super-secret-password-payload-2026!";
        std::vector<uint8_t> ct;
        uint8_t tag[kGcmTagBytes]{};
        Check(Aes256GcmEncrypt(key, nonce,
            reinterpret_cast<const uint8_t*>(aad), std::strlen(aad),
            reinterpret_cast<const uint8_t*>(msg), std::strlen(msg), ct, tag), "AES-256-GCM encrypt succeeds");

        SecureByteBuffer pt;
        Check(Aes256GcmDecrypt(key, nonce,
            reinterpret_cast<const uint8_t*>(aad), std::strlen(aad),
            ct.data(), ct.size(), tag, pt), "AES-256-GCM decrypt succeeds");
        Check(pt.Size() == std::strlen(msg) && std::memcmp(pt.Data(), msg, pt.Size()) == 0, "AES-256-GCM plaintext matches");

        // Tamper ciphertext
        ct[0] ^= 0x01;
        SecureByteBuffer bad1;
        Check(!Aes256GcmDecrypt(key, nonce, reinterpret_cast<const uint8_t*>(aad), std::strlen(aad),
            ct.data(), ct.size(), tag, bad1) && bad1.Empty(), "AES-256-GCM rejects tampered ciphertext");
        ct[0] ^= 0x01;

        // Tamper tag
        tag[0] ^= 0x80;
        SecureByteBuffer bad2;
        Check(!Aes256GcmDecrypt(key, nonce, reinterpret_cast<const uint8_t*>(aad), std::strlen(aad),
            ct.data(), ct.size(), tag, bad2), "AES-256-GCM rejects tampered auth tag");
        tag[0] ^= 0x80;

        // Tamper AAD
        const char* badAad = "LLPV-v2-header";
        SecureByteBuffer bad3;
        Check(!Aes256GcmDecrypt(key, nonce, reinterpret_cast<const uint8_t*>(badAad), std::strlen(badAad),
            ct.data(), ct.size(), tag, bad3), "AES-256-GCM rejects tampered AAD");
    }

    // 2. PBKDF2-HMAC-SHA256 deterministic derivation (10k for fast unit test + verify kPbkdf2Iterations == 310000)
    {
        Check(kPbkdf2Iterations == 310000, "PBKDF2 default iterations == 310000");
        const uint8_t salt[16] = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 };
        const char* pwd = "MasterPassword#2026";
        SecureByteBuffer k1, k2;
        Check(DeriveKeyPbkdf2Sha256(reinterpret_cast<const uint8_t*>(pwd), std::strlen(pwd), salt, sizeof(salt), 10000, k1), "PBKDF2 derive #1");
        Check(DeriveKeyPbkdf2Sha256(reinterpret_cast<const uint8_t*>(pwd), std::strlen(pwd), salt, sizeof(salt), 10000, k2), "PBKDF2 derive #2");
        Check(k1.Size() == 32 && ConstantTimeEquals(k1.Data(), k2.Data(), 32), "PBKDF2 deterministic & constant-time equal");
    }

    // 3. Windows DPAPI protect/unprotect roundtrip + CryptProtectMemory in-place
    {
        const uint8_t secret[32] = { 9,8,7,6,5,4,3,2,1,0,11,22,33,44,55,66,77,88,99,100,1,2,3,4,5,6,7,8,9,10,11,12 };
        const uint8_t ent[] = "unit-test-entropy";
        std::vector<uint8_t> blob;
        Check(DpapiProtect(secret, sizeof(secret), ent, sizeof(ent) - 1, blob) && !blob.empty(), "DPAPI protect succeeds");
        SecureByteBuffer out;
        Check(DpapiUnprotect(blob.data(), blob.size(), ent, sizeof(ent) - 1, out) &&
              out.Size() == sizeof(secret) && ConstantTimeEquals(out.Data(), secret, sizeof(secret)), "DPAPI unprotect roundtrip");

        SecureByteBuffer mem(secret, sizeof(secret));
        Check(ProtectMemoryInPlace(mem), "CryptProtectMemory succeeds");
        Check(!ConstantTimeEquals(mem.Data(), secret, sizeof(secret)), "Protected memory differs from plaintext");
        Check(UnprotectMemoryInPlace(mem) && ConstantTimeEquals(mem.Data(), secret, sizeof(secret)), "CryptUnprotectMemory restores plaintext");
    }

    // 4. Cross-browser eTLD+1 domain normalization & desktop app key mapping
    {
        Check(NormalizeDomain(L"https://www.github.com/login?return_to=%2F") == L"github.com", "Normalize www.github.com -> github.com");
        Check(NormalizeDomain(L"https://mail.qq.com/cgi-bin/loginpage") == L"qq.com", "Normalize mail.qq.com -> qq.com");
        Check(NormalizeDomain(L"https://sso.company.com.cn:8443/auth") == L"company.com.cn", "Normalize .com.cn multi-part suffix");
        Check(NormalizeDomain(L"https://accounts.bbc.co.uk/signin") == L"bbc.co.uk", "Normalize .co.uk multi-part suffix");
        Check(NormalizeDomain(L"https://login.yahoo.co.jp/") == L"yahoo.co.jp", "Normalize .co.jp multi-part suffix");
        Check(NormalizeDomain(L"http://localhost:3000/login") == L"localhost", "Preserve localhost");
        Check(NormalizeDomain(L"chrome://settings/passwords").empty(), "Reject chrome:// scheme");
        Check(NormalizeDomain(L"edge://newtab").empty(), "Reject edge:// scheme");
        Check(NormalizeDomain(L"file:///C:/secret.html").empty(), "Reject file:// scheme");
        Check(NormalizeDomain(L"about:blank").empty(), "Reject about: scheme");

        std::wstring label;
        Check(ResolveDesktopAppKey(L"QQ.exe", &label) == L"app:QQ" && label == L"QQ", "Desktop map QQ.exe -> app:QQ");
        Check(ResolveDesktopAppKey(L"Foxmail.exe", &label) == L"app:Foxmail", "Desktop map Foxmail.exe -> app:Foxmail");
        Check(ResolveDesktopAppKey(L"WeChat.exe") == L"app:WeChat", "Desktop map WeChat.exe -> app:WeChat");
        Check(IsSupportedBrowserProcess(L"msedge.exe") && IsSupportedBrowserProcess(L"chrome.exe") && IsSupportedBrowserProcess(L"firefox.exe"), "Recognizes Edge/Chrome/Firefox");
    }

    // 5. VaultStore end-to-end DPAPI -> MasterPassword -> Lock -> Unlock -> Delete
    {
        wchar_t tmpDir[MAX_PATH]{};
        GetTempPathW(MAX_PATH, tmpDir);
        const std::wstring vaultPath = std::wstring(tmpDir) + L"llp-vault-unit-test.dat";
        DeleteFileW(vaultPath.c_str());
        DeleteFileW((vaultPath + L".bak").c_str());

        auto& store = VaultStore::Instance();
        store.SetStoragePath(vaultPath);
        Check(store.UnlockWithDpapi() && store.IsUnlocked(), "VaultStore initializes & unlocks via DPAPI");
        Check(store.UpsertEntry(L"github.com", L"GitHub", L"alice@example.com", L"S3cr3t!Pass"), "VaultStore Upsert github.com");
        Check(store.UpsertEntry(L"app:QQ", L"QQ", L"10001", L"QQ#Pass99"), "VaultStore Upsert app:QQ");

        const auto found = store.FindByTarget(L"github.com");
        Check(found.size() == 1 && found[0].username == L"alice@example.com", "VaultStore FindByTarget matches across browsers");

        std::wstring u;
        SecureWString p;
        Check(store.GetEntrySecret(found[0].id, u, p) && p.CopyToWString() == L"S3cr3t!Pass", "VaultStore GetEntrySecret returns decrypted password");

        // Switch to master password mode, lock, verify wrong password fails, right password succeeds
        Check(store.SetMasterPassword(L"MyMaster#2026"), "VaultStore SetMasterPassword");
        store.Lock();
        Check(!store.IsUnlocked() && store.EntryCount() == 0, "VaultStore Lock scrubs RAM entries");
        Check(store.HasEntryForTarget(L"github.com") && !store.HasEntryForTarget(L"unseen.org"), "VaultStore HasEntryForTarget dedups while locked");
        Check(store.RequiresMasterPassword(), "VaultStore reports RequiresMasterPassword");
        Check(!store.UnlockWithMasterPassword(L"WrongPassword"), "VaultStore rejects wrong master password");
        Check(store.UnlockWithMasterPassword(L"MyMaster#2026") && store.EntryCount() == 2, "VaultStore unlocks with correct master password");

        // Verify .bak recovery preserves master-password requirement and allows subsequent Upsert/Persist
        store.Lock();
        DeleteFileW(vaultPath.c_str());
        Check(store.RequiresMasterPassword(), "RequiresMasterPassword inspects .bak when primary is missing");
        Check(store.UnlockWithMasterPassword(L"MyMaster#2026") && store.EntryCount() == 2, "VaultStore recovers from .bak with master password");
        Check(store.UpsertEntry(L"qq.com", L"QQ Mail", L"user@qq.com", L"Mail#Pass1"), "PersistLocked succeeds after .bak recovery using cached wrapped DEK");

        store.Lock();
        DeleteFileW(vaultPath.c_str());
        DeleteFileW((vaultPath + L".bak").c_str());
    }

    std::cout << "Vault tests: " << g_pass << "/" << (g_pass + g_fail) << " passed\n";
    return g_fail == 0 ? 0 : 1;
}
