// AES-256-GCM through the system's own library (OpenSSL on Linux, CNG on Windows): what is left on a disk that is not
// encrypted. A sealed file is "BArchS1\n", 12 random bytes, the 16 of the tag, the data; its name goes into the tag,
// so one cannot stand in for another. Covered by tests/test_settingsync.cpp.
#pragma once
#include <QByteArray>

#include <optional>

namespace sealed {

inline constexpr int kKey = 32;

QByteArray seal(const QByteArray &key, const QByteArray &name, const QByteArray &data);                          // empty: it failed
std::optional<QByteArray> open(const QByteArray &key, const QByteArray &name, const QByteArray &file);          // nullopt: another key, or touched

}  // namespace sealed
