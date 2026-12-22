#include "quickshell.h"

#include "platformcommand.h"

#include <QClipboard>
#include <QDebug>
#include <QDir>
#include <QGuiApplication>
#include <QProcess>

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

void QuickshellGlobal::execDetached(const QStringList &command) const {
    if (command.isEmpty()) return;
    const QStringList c = platformCommand(command);
    QProcess p;
    p.setProgram(c.first());
    p.setArguments(c.mid(1));
    p.setStandardInputFile(QProcess::nullDevice());
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    if (!p.startDetached()) qWarning() << "could not start" << c.first();
}

QString QuickshellGlobal::clipboardText() const { return QGuiApplication::clipboard()->text(); }
void QuickshellGlobal::setClipboardText(const QString &text) { QGuiApplication::clipboard()->setText(text); }
