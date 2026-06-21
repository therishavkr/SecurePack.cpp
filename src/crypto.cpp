#include "crypto.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <stdexcept>
#include <vector>
#include <cstring>

// Link against bcrypt.dll (available on all Windows Vista+)
#pragma comment(lib, "bcrypt.lib")

static constexpr int KEY_LEN     = 16;   // AES-128
static constexpr int IV_LEN      = 16;   // AES block size
static constexpr int SALT_LEN    = 16;
static constexpr int PBKDF2_ITER = 100000;
static constexpr int BLOCK_LEN   = 16;

static void check(NTSTATUS s, const char* msg) {
    if (!BCRYPT_SUCCESS(s))
        throw std::runtime_error(std::string("crypto: ") + msg);
}

// ---------------------------------------------------------------------------
// Crypto random bytes via BCryptGenRandom
// ---------------------------------------------------------------------------
static void rand_bytes(uint8_t* buf, size_t len) {
    BCRYPT_ALG_HANDLE h = nullptr;
    check(BCryptOpenAlgorithmProvider(&h, BCRYPT_RNG_ALGORITHM, nullptr, 0),
          "BCryptOpenAlgorithmProvider(RNG)");
    NTSTATUS s = BCryptGenRandom(h, buf, static_cast<ULONG>(len), 0);
    BCryptCloseAlgorithmProvider(h, 0);
    check(s, "BCryptGenRandom");
}

// ---------------------------------------------------------------------------
// PBKDF2-HMAC-SHA256 key derivation
// ---------------------------------------------------------------------------
static void derive_key(const std::string& password,
                       const uint8_t salt[SALT_LEN],
                       uint8_t key[KEY_LEN]) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    check(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr,
                                      BCRYPT_ALG_HANDLE_HMAC_FLAG),
          "BCryptOpenAlgorithmProvider(SHA256-HMAC)");

    auto cleanup = [&]{ BCryptCloseAlgorithmProvider(hAlg, 0); };

    // BCryptDeriveKeyPBKDF2 takes the password as bytes
    NTSTATUS s = BCryptDeriveKeyPBKDF2(
        hAlg,
        reinterpret_cast<PUCHAR>(const_cast<char*>(password.data())),
        static_cast<ULONG>(password.size()),
        const_cast<PUCHAR>(salt), SALT_LEN,
        PBKDF2_ITER,
        key, KEY_LEN,
        0);
    cleanup();
    check(s, "BCryptDeriveKeyPBKDF2");
}

// ---------------------------------------------------------------------------
// AES-128-CBC helpers (PKCS#7 padding handled by BCrypt)
// ---------------------------------------------------------------------------

// Returns number of bytes needed for AES-CBC PKCS#7 padded output.
static size_t aes_encrypted_len(size_t plain_len) {
    return ((plain_len / BLOCK_LEN) + 1) * BLOCK_LEN;
}

static std::vector<uint8_t> aes_cbc_encrypt(const uint8_t key[KEY_LEN],
                                             const uint8_t iv[IV_LEN],
                                             const std::vector<uint8_t>& plain) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    check(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0),
          "BCryptOpenAlgorithmProvider(AES)");

    check(BCryptSetProperty(hAlg, BCRYPT_CHAINING_MODE,
                            reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_CBC)),
                            sizeof(BCRYPT_CHAIN_MODE_CBC), 0),
          "BCryptSetProperty(CBC)");

    BCRYPT_KEY_HANDLE hKey = nullptr;
    check(BCryptGenerateSymmetricKey(hAlg, &hKey, nullptr, 0,
                                     const_cast<PUCHAR>(key), KEY_LEN, 0),
          "BCryptGenerateSymmetricKey");

    // BCrypt modifies the IV in-place; give it a copy.
    uint8_t iv_copy[IV_LEN];
    std::memcpy(iv_copy, iv, IV_LEN);

    ULONG ct_len = 0;
    size_t out_size = aes_encrypted_len(plain.size());
    std::vector<uint8_t> ct(out_size);

    NTSTATUS s = BCryptEncrypt(hKey,
                               const_cast<PUCHAR>(plain.data()),
                               static_cast<ULONG>(plain.size()),
                               nullptr, iv_copy, IV_LEN,
                               ct.data(), static_cast<ULONG>(ct.size()),
                               &ct_len,
                               BCRYPT_BLOCK_PADDING);

    BCryptDestroyKey(hKey);
    BCryptCloseAlgorithmProvider(hAlg, 0);
    check(s, "BCryptEncrypt");
    ct.resize(ct_len);
    return ct;
}

static std::vector<uint8_t> aes_cbc_decrypt(const uint8_t key[KEY_LEN],
                                             const uint8_t iv[IV_LEN],
                                             const uint8_t* ct, size_t ct_len) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    check(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0),
          "BCryptOpenAlgorithmProvider(AES)");

    check(BCryptSetProperty(hAlg, BCRYPT_CHAINING_MODE,
                            reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_CBC)),
                            sizeof(BCRYPT_CHAIN_MODE_CBC), 0),
          "BCryptSetProperty(CBC)");

    BCRYPT_KEY_HANDLE hKey = nullptr;
    check(BCryptGenerateSymmetricKey(hAlg, &hKey, nullptr, 0,
                                     const_cast<PUCHAR>(key), KEY_LEN, 0),
          "BCryptGenerateSymmetricKey");

    uint8_t iv_copy[IV_LEN];
    std::memcpy(iv_copy, iv, IV_LEN);

    ULONG pt_len = 0;
    std::vector<uint8_t> pt(ct_len);

    NTSTATUS s = BCryptDecrypt(hKey,
                               const_cast<PUCHAR>(ct),
                               static_cast<ULONG>(ct_len),
                               nullptr, iv_copy, IV_LEN,
                               pt.data(), static_cast<ULONG>(pt.size()),
                               &pt_len,
                               BCRYPT_BLOCK_PADDING);

    BCryptDestroyKey(hKey);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    if (!BCRYPT_SUCCESS(s))
        throw std::runtime_error("crypto: decryption failed — wrong password or corrupt archive");

    pt.resize(pt_len);
    return pt;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

std::vector<uint8_t> crypto_encrypt(const std::vector<uint8_t>& plaintext,
                                    const std::string& password) {
    uint8_t iv  [IV_LEN];
    uint8_t salt[SALT_LEN];
    uint8_t key [KEY_LEN];

    rand_bytes(iv,   IV_LEN);
    rand_bytes(salt, SALT_LEN);
    derive_key(password, salt, key);

    auto ct = aes_cbc_encrypt(key, iv, plaintext);

    // Layout: IV || ciphertext || salt
    std::vector<uint8_t> result;
    result.reserve(IV_LEN + ct.size() + SALT_LEN);
    result.insert(result.end(), iv,         iv         + IV_LEN);
    result.insert(result.end(), ct.begin(), ct.end());
    result.insert(result.end(), salt,       salt       + SALT_LEN);
    return result;
}

std::vector<uint8_t> crypto_decrypt(const std::vector<uint8_t>& blob,
                                    const std::string& password) {
    if (blob.size() < static_cast<size_t>(IV_LEN + BLOCK_LEN + SALT_LEN))
        throw std::runtime_error("crypto: blob too short to decrypt");

    const uint8_t* iv   = blob.data();
    const uint8_t* salt = blob.data() + blob.size() - SALT_LEN;
    const uint8_t* ct   = blob.data() + IV_LEN;
    size_t         ct_len = blob.size() - IV_LEN - SALT_LEN;

    uint8_t key[KEY_LEN];
    derive_key(password, salt, key);

    return aes_cbc_decrypt(key, iv, ct, ct_len);
}
