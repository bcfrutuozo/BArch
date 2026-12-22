#include "sealed.h"

#include <QRandomGenerator>

#include <array>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <bcrypt.h>
#else
#include <openssl/evp.h>

#include <memory>
#endif

namespace sealed {
namespace {

constexpr char kMagic[] = "BArchS1\n";
constexpr int kMagicSize = 8, kNonce = 12, kTag = 16;

const unsigned char *bytes(const QByteArray &b) { return reinterpret_cast<const unsigned char *>(b.constData()); }
unsigned char *bytes(QByteArray &b) { return reinterpret_cast<unsigned char *>(b.data()); }

// in place of `data`; the tag is written when sealing and checked when opening
#ifdef Q_OS_WIN
bool gcm(bool sealing, const QByteArray &key, const QByteArray &nonce, const QByteArray &name, QByteArray &tag, QByteArray &data) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE k = nullptr;
    bool ok = BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, nullptr, 0)) &&
              BCRYPT_SUCCESS(BCryptSetProperty(alg, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(BCRYPT_CHAIN_MODE_GCM)), sizeof BCRYPT_CHAIN_MODE_GCM, 0)) &&
              BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(alg, &k, nullptr, 0, const_cast<PUCHAR>(bytes(key)), static_cast<ULONG>(key.size()), 0));
    if (ok) {
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = const_cast<PUCHAR>(bytes(nonce));
        info.cbNonce = static_cast<ULONG>(nonce.size());
        info.pbAuthData = const_cast<PUCHAR>(bytes(name));
        info.cbAuthData = static_cast<ULONG>(name.size());
        info.pbTag = bytes(tag);
        info.cbTag = kTag;
        ULONG n = 0;
        const auto size = static_cast<ULONG>(data.size());
        ok = BCRYPT_SUCCESS(sealing ? BCryptEncrypt(k, bytes(data), size, &info, nullptr, 0, bytes(data), size, &n, 0)
                                    : BCryptDecrypt(k, bytes(data), size, &info, nullptr, 0, bytes(data), size, &n, 0)) && n == size;
    }
    if (k) BCryptDestroyKey(k);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}
#else
bool gcm(bool sealing, const QByteArray &key, const QByteArray &nonce, const QByteArray &name, QByteArray &tag, QByteArray &data) {
    const std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> c(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int n = 0;
    std::array<unsigned char, 16> rest{};
    if (!c || EVP_CipherInit_ex(c.get(), EVP_aes_256_gcm(), nullptr, bytes(key), bytes(nonce), sealing) != 1) return false;          // its nonce is 12 bytes
    if (!sealing && EVP_CIPHER_CTX_ctrl(c.get(), EVP_CTRL_GCM_SET_TAG, kTag, bytes(tag)) != 1) return false;
    if (!name.isEmpty() && EVP_CipherUpdate(c.get(), nullptr, &n, bytes(name), static_cast<int>(name.size())) != 1) return false;
    if (!data.isEmpty() && EVP_CipherUpdate(c.get(), bytes(data), &n, bytes(data), static_cast<int>(data.size())) != 1) return false;
    if (EVP_CipherFinal_ex(c.get(), rest.data(), &n) != 1) return false;
    return !sealing || EVP_CIPHER_CTX_ctrl(c.get(), EVP_CTRL_GCM_GET_TAG, kTag, bytes(tag)) == 1;
}
#endif

}  // namespace

QByteArray seal(const QByteArray &key, const QByteArray &name, const QByteArray &data) {
    if (key.size() != kKey) return {};
    std::array<quint32, kNonce / 4> random{};
    QRandomGenerator::system()->fillRange(random.data(), static_cast<qsizetype>(random.size()));
    const QByteArray nonce(reinterpret_cast<const char *>(random.data()), kNonce);
    QByteArray tag(kTag, 0), out = data;
    out.detach();
    if (!gcm(true, key, nonce, name, tag, out)) return {};
    return QByteArray(kMagic, kMagicSize) + nonce + tag + out;
}

std::optional<QByteArray> open(const QByteArray &key, const QByteArray &name, const QByteArray &file) {
    if (key.size() != kKey || file.size() < kMagicSize + kNonce + kTag || !file.startsWith(QByteArrayView(kMagic, kMagicSize))) return std::nullopt;
    QByteArray tag = file.mid(kMagicSize + kNonce, kTag), out = file.mid(kMagicSize + kNonce + kTag);
    if (!gcm(false, key, file.mid(kMagicSize, kNonce), name, tag, out)) return std::nullopt;
    return out;
}

}  // namespace sealed
