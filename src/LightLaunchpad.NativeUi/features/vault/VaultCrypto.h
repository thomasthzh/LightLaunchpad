#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace llp::vault
{

// RAII byte buffer that always scrubs memory with SecureZeroMemory on destruction/clear.
class SecureByteBuffer
{
public:
    SecureByteBuffer() = default;
    explicit SecureByteBuffer(size_t size) : data_(size, 0) {}
    SecureByteBuffer(const uint8_t* ptr, size_t size) : data_(ptr, ptr + size) {}
    ~SecureByteBuffer() { Wipe(); }

    SecureByteBuffer(const SecureByteBuffer& other) = default;
    SecureByteBuffer& operator=(const SecureByteBuffer& other)
    {
        if (this != &other)
        {
            Wipe();
            data_ = other.data_;
        }
        return *this;
    }
    SecureByteBuffer(SecureByteBuffer&& other) noexcept : data_(std::move(other.data_)) {}
    SecureByteBuffer& operator=(SecureByteBuffer&& other) noexcept
    {
        if (this != &other)
        {
            Wipe();
            data_ = std::move(other.data_);
        }
        return *this;
    }

    void Wipe() noexcept
    {
        if (!data_.empty())
        {
            SecureZeroMemory(data_.data(), data_.size());
            data_.clear();
        }
    }

    void Resize(size_t n) { Wipe(); data_.assign(n, 0); }
    uint8_t* Data() noexcept { return data_.data(); }
    const uint8_t* Data() const noexcept { return data_.data(); }
    size_t Size() const noexcept { return data_.size(); }
    bool Empty() const noexcept { return data_.empty(); }

private:
    std::vector<uint8_t> data_;
};

// RAII wide string backed by heap vector (zero SSO inline-buffer move leak)
// that always scrubs its storage with SecureZeroMemory on destruction/move/clear.
class SecureWString
{
public:
    SecureWString() = default;
    explicit SecureWString(const std::wstring& s)
    {
        Assign(s.data(), s.size());
    }
    SecureWString(const wchar_t* ptr, size_t len)
    {
        Assign(ptr, len);
    }
    ~SecureWString() { Wipe(); }

    SecureWString(const SecureWString& other)
    {
        Assign(other.Data(), other.Size());
    }
    SecureWString& operator=(const SecureWString& other)
    {
        if (this != &other)
        {
            Wipe();
            Assign(other.Data(), other.Size());
        }
        return *this;
    }
    SecureWString(SecureWString&& other) noexcept : buf_(std::move(other.buf_)) {}
    SecureWString& operator=(SecureWString&& other) noexcept
    {
        if (this != &other)
        {
            Wipe();
            buf_ = std::move(other.buf_);
        }
        return *this;
    }

    void Assign(const wchar_t* ptr, size_t len)
    {
        Wipe();
        if (ptr && len > 0)
        {
            buf_.resize(len + 1, L'\0');
            std::memcpy(buf_.data(), ptr, len * sizeof(wchar_t));
            buf_[len] = L'\0';
        }
    }

    void Wipe() noexcept
    {
        if (!buf_.empty())
        {
            SecureZeroMemory(buf_.data(), buf_.size() * sizeof(wchar_t));
            buf_.clear();
        }
    }

    const wchar_t* Data() const noexcept { return buf_.empty() ? L"" : buf_.data(); }
    size_t Size() const noexcept { return buf_.size() > 1 ? (buf_.size() - 1) : 0; }
    bool Empty() const noexcept { return Size() == 0; }
    std::wstring CopyToWString() const { return Empty() ? std::wstring{} : std::wstring(Data(), Size()); }

private:
    std::vector<wchar_t> buf_;
};

// Cryptographic primitives built strictly on Windows CNG (bcrypt.dll) + DPAPI (crypt32.dll).
constexpr uint32_t kPbkdf2Iterations = 310000;
constexpr size_t kAes256KeyBytes = 32;
constexpr size_t kGcmNonceBytes = 12;
constexpr size_t kGcmTagBytes = 16;
constexpr size_t kSaltBytes = 32;

bool GenerateRandomBytes(uint8_t* out, size_t len);

bool DeriveKeyPbkdf2Sha256(
    const uint8_t* passwordUtf8, size_t passwordLen,
    const uint8_t* salt, size_t saltLen,
    uint32_t iterations,
    SecureByteBuffer& outKey32);

bool Aes256GcmEncrypt(
    const uint8_t* key32,
    const uint8_t* nonce12,
    const uint8_t* aad, size_t aadLen,
    const uint8_t* plaintext, size_t plaintextLen,
    std::vector<uint8_t>& outCiphertext,
    uint8_t outTag16[kGcmTagBytes]);

bool Aes256GcmDecrypt(
    const uint8_t* key32,
    const uint8_t* nonce12,
    const uint8_t* aad, size_t aadLen,
    const uint8_t* ciphertext, size_t ciphertextLen,
    const uint8_t tag16[kGcmTagBytes],
    SecureByteBuffer& outPlaintext);

bool DpapiProtect(
    const uint8_t* plaintext, size_t plaintextLen,
    const uint8_t* entropy, size_t entropyLen,
    std::vector<uint8_t>& outBlob);

bool DpapiUnprotect(
    const uint8_t* blob, size_t blobLen,
    const uint8_t* entropy, size_t entropyLen,
    SecureByteBuffer& outPlaintext);

// Same-process memory encryption (CryptProtectMemory, requires 16-byte aligned size)
bool ProtectMemoryInPlace(SecureByteBuffer& buf);
bool UnprotectMemoryInPlace(SecureByteBuffer& buf);

bool ConstantTimeEquals(const uint8_t* a, const uint8_t* b, size_t len) noexcept;

} // namespace llp::vault
