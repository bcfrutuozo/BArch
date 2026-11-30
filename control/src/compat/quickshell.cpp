#include "quickshell.h"

#include <QDir>

QVariant QuickshellGlobal::env(const QString &name) const {
    const QByteArray key = name.toLocal8Bit();
    if (qEnvironmentVariableIsSet(key.constData())) {
        const QString value = qEnvironmentVariable(key.constData());
        return name == QLatin1String("HOME") ? QDir::fromNativeSeparators(value) : value;
    }
    if (name == QLatin1String("HOME")) return QDir::homePath();
    return QVariant::fromValue(nullptr);
}
