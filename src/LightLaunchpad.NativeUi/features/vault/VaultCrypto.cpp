#include "features/vault/VaultCrypto.h"

#include <bcrypt.h>
#include <wincrypt.h>

#include <cstring>

namespace llp::vault
{

bool GenerateRandomBytes(uint8_t* out, size_t len)
{
    if (!out || len == 0) return false;
    return BCRYPT_SUCCESS(BCryptGenRandom(nullptr, out, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
}

bool DeriveKeyPbkdf2Sha256(
    const uint8_t* passwordUtf8, size_t passwordLen,
    const uint8_t* salt, size_t saltLen,
    uint32_t iterations,
    SecureByteBuffer& outKey32)
{
    if (!passwordUtf8 || passwordLen == 0 || !salt || saltLen == 0 || iterations < 1000) return false;
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG)))
        return false;

    outKey32.Resize(kAes256KeyBytes);
    const NTSTATUS st = BCryptDeriveKeyPBKDF2(
        hAlg,
        const_cast<PUCHAR>(passwordUtf8), static_cast<ULONG>(passwordLen),
        const_cast<PUCHAR>(salt), static_cast<ULONG>(saltLen),
        static_cast<ULONGLONG>(iterations),
        outKey32.Data(), static_cast<ULONG>(outKey32.Size()),
        0);
    BCryptCloseAlgorithmProvider(hAlg, 0);
    if (!BCRYPT_SUCCESS(st))
    {
        outKey32.Wipe();
        return false;
    }
    return true;
}

bool Aes256GcmEncrypt(
    const uint8_t* key32,
    const uint8_t* nonce12,
    const uint8_t* aad, size_t aadLen,
    const uint8_t* plaintext, size_t plaintextLen,
    std::vector<uint8_t>& outCiphertext,
    uint8_t outTag16[kGcmTagBytes])
{
    if (!key32 || !nonce12 || !outTag16) return false;
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_KEY_HANDLE hKey = nullptr;
    bool ok = false;

    if (BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0)))
    {
        if (BCRYPT_SUCCESS(BCryptSetProperty(
                hAlg, BCRYPT_CHAINING_MODE,
                reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
                static_cast<ULONG>(sizeof(BCRYPT_CHAIN_MODE_GCM)), 0)))
        {
            if (BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(
                    hAlg, &hKey, nullptr, 0,
                    const_cast<PUCHAR>(key32), static_cast<ULONG>(kAes256KeyBytes), 0)))
            {
                BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO authInfo;
                BCRYPT_INIT_AUTH_MODE_INFO(authInfo);
                authInfo.pbNonce = const_cast<PUCHAR>(nonce12);
                authInfo.cbNonce = static_cast<ULONG>(kGcmNonceBytes);
                authInfo.pbAuthData = (aad && aadLen > 0) ? const_cast<PUCHAR>(aad) : nullptr;
                authInfo.cbAuthData = static_cast<ULONG>(aadLen);
                authInfo.pbTag = outTag16;
                authInfo.cbTag = static_cast<ULONG>(kGcmTagBytes);

                outCiphertext.resize(plaintextLen);
                ULONG cbResult = 0;
                uint8_t dummy = 0;
                PUCHAR inPtr = (plaintext && plaintextLen > 0) ? const_cast<PUCHAR>(plaintext) : &dummy;
                PUCHAR outPtr = !outCiphertext.empty() ? outCiphertext.data() : &dummy;
                if (BCRYPT_SUCCESS(BCryptEncrypt(
                        hKey, inPtr, static_cast<ULONG>(plaintextLen),
                        &authInfo, nullptr, 0,
                        outPtr, static_cast<ULONG>(plaintextLen), &cbResult, 0)))
                {
                    outCiphertext.resize(cbResult);
                    ok = true;
                }
            }
        }
    }

    if (hKey) BCryptDestroyKey(hKey);
    if (hAlg) BCryptCloseAlgorithmProvider(hAlg, 0);
    if (!ok)
    {
        outCiphertext.clear();
        SecureZeroMemory(outTag16, kGcmTagBytes);
    }
    return ok;
}

bool Aes256GcmDecrypt(
    const uint8_t* key32,
    const uint8_t* nonce12,
    const uint8_t* aad, size_t aadLen,
    const uint8_t* ciphertext, size_t ciphertextLen,
    const uint8_t tag16[kGcmTagBytes],
    SecureByteBuffer& outPlaintext)
{
    if (!key32 || !nonce12 || !tag16) return false;
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_KEY_HANDLE hKey = nullptr;
    bool ok = false;

    if (BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0)))
    {
        if (BCRYPT_SUCCESS(BCryptSetProperty(
                hAlg, BCRYPT_CHAINING_MODE,
                reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
                static_cast<ULONG>(sizeof(BCRYPT_CHAIN_MODE_GCM)), 0)))
        {
            if (BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(
                    hAlg, &hKey, nullptr, 0,
                    const_cast<PUCHAR>(key32), static_cast<ULONG>(kAes256KeyBytes), 0)))
            {
                BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO authInfo;
                BCRYPT_INIT_AUTH_MODE_INFO(authInfo);
                authInfo.pbNonce = const_cast<PUCHAR>(nonce12);
                authInfo.cbNonce = static_cast<ULONG>(kGcmNonceBytes);
                authInfo.pbAuthData = (aad && aadLen > 0) ? const_cast<PUCHAR>(aad) : nullptr;
                authInfo.cbAuthData = static_cast<ULONG>(aadLen);
                authInfo.pbTag = const_cast<PUCHAR>(tag16);
                authInfo.cbTag = static_cast<ULONG>(kGcmTagBytes);

                outPlaintext.Resize(ciphertextLen);
                ULONG cbResult = 0;
                uint8_t dummy = 0;
                PUCHAR inPtr = (ciphertext && ciphertextLen > 0) ? const_cast<PUCHAR>(ciphertext) : &dummy;
                PUCHAR outPtr = !outPlaintext.Empty() ? outPlaintext.Data() : &dummy;
                if (BCRYPT_SUCCESS(BCryptDecrypt(
                        hKey, inPtr, static_cast<ULONG>(ciphertextLen),
                        &authInfo, nullptr, 0,
                        outPtr, static_cast<ULONG>(ciphertextLen), &cbResult, 0)))
                {
                    ok = (cbResult == ciphertextLen);
                }
            }
        }
    }

    if (hKey) BCryptDestroyKey(hKey);
    if (hAlg) BCryptCloseAlgorithmProvider(hAlg, 0);
    if (!ok) outPlaintext.Wipe();
    return ok;
}

bool DpapiProtect(
    const uint8_t* plaintext, size_t plaintextLen,
    const uint8_t* entropy, size_t entropyLen,
    std::vector<uint8_t>& outBlob)
{
    if (!plaintext || plaintextLen == 0) return false;
    DATA_BLOB inBlob{ static_cast<DWORD>(plaintextLen), const_cast<BYTE*>(plaintext) };
    DATA_BLOB entBlob{ static_cast<DWORD>(entropyLen), const_cast<BYTE*>(entropy) };
    DATA_BLOB out{};
    if (!CryptProtectData(&inBlob, L"LightLaunchpadVaultV2",
            (entropy && entropyLen > 0) ? &entBlob : nullptr,
            nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
    {
        return false;
    }
    outBlob.assign(out.pbData, out.pbData + out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return true;
}

bool DpapiUnprotect(
    const uint8_t* blob, size_t blobLen,
    const uint8_t* entropy, size_t entropyLen,
    SecureByteBuffer& outPlaintext)
{
    if (!blob || blobLen == 0) return false;
    DATA_BLOB inBlob{ static_cast<DWORD>(blobLen), const_cast<BYTE*>(blob) };
    DATA_BLOB entBlob{ static_cast<DWORD>(entropyLen), const_cast<BYTE*>(entropy) };
    DATA_BLOB out{};
    if (!CryptUnprotectData(&inBlob, nullptr,
            (entropy && entropyLen > 0) ? &entBlob : nullptr,
            nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
    {
        return false;
    }
    outPlaintext = SecureByteBuffer(out.pbData, out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return true;
}

bool ProtectMemoryInPlace(SecureByteBuffer& buf)
{
    if (buf.Empty() || (buf.Size() % CRYPTPROTECTMEMORY_BLOCK_SIZE) != 0) return false;
    return CryptProtectMemory(buf.Data(), static_cast<DWORD>(buf.Size()), CRYPTPROTECTMEMORY_SAME_PROCESS) != FALSE;
}

bool UnprotectMemoryInPlace(SecureByteBuffer& buf)
{
    if (buf.Empty() || (buf.Size() % CRYPTPROTECTMEMORY_BLOCK_SIZE) != 0) return false;
    return CryptUnprotectMemory(buf.Data(), static_cast<DWORD>(buf.Size()), CRYPTPROTECTMEMORY_SAME_PROCESS) != FALSE;
}

bool ConstantTimeEquals(const uint8_t* a, const uint8_t* b, size_t len) noexcept
{
    if (!a || !b) return false;
    volatile uint8_t diff = 0;
    for (size_t i = 0; i < len; ++i)
    {
        diff |= static_cast<uint8_t>(a[i] ^ b[i]);
    }
    return diff == 0;
}

} // namespace llp::vault
