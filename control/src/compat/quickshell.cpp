#include "quickshell.h"

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>

QuickshellGlobal::QuickshellGlobal(QObject *parent) : QObject(parent) {
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &QuickshellGlobal::clipboardTextChanged);
}

QVariant QuickshellGlobal::env(const QString &name) const {
    const QByteArray key = name.toLocal8Bit();
    if (qEnvironmentVariableIsSet(key.constData())) {
        const QString value = qEnvironmentVariable(key.constData());
        return name == QLatin1String("HOME") ? QDir::fromNativeSeparators(value) : value;
    }
    if (name == QLatin1String("HOME")) return QDir::homePath();
    return QVariant::fromValue(nullptr);
}

QString QuickshellGlobal::clipboardText() const { return QGuiApplication::clipboard()->text(); }
void QuickshellGlobal::setClipboardText(const QString &text) { QGuiApplication::clipboard()->setText(text); }
