#pragma once
#include "types.h"

#include <QDBusAbstractAdaptor>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QVariantMap>

#include <functional>

// one dialog open: the window of barch-files that asks, and the call that waits for it
class Dialog : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")

public:
    Dialog(const QString &handle, const QDBusMessage &call, const QJsonObject &ask, const QList<Filter> &filters, const QString &program);
    ~Dialog() override;

public slots:
    Q_SCRIPTABLE void Close();          // the program that asked gave up

private:
    void reply(uint response, const QVariantMap &results);
    QString m_handle;
    QDBusMessage m_call;
    QJsonObject m_ask;
    QList<Filter> m_filters;
    QProcess m_window;
    QByteArray m_said;
    bool m_done = false;
};

// at /org/freedesktop/portal/desktop
class Chooser : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")

public:
    using QObject::QObject;

public slots:
    Q_SCRIPTABLE uint OpenFile(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &options, QVariantMap &results);
    Q_SCRIPTABLE uint SaveFile(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &options, QVariantMap &results);
    Q_SCRIPTABLE uint SaveFiles(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &options, QVariantMap &results);

private:
    uint start(const QString &kind, const QDBusObjectPath &handle, const QString &app, const QString &title, const QVariantMap &options);
};

// at /org/freedesktop/FileManager1: "show in folder"
class Manager : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")

public:
    using QObject::QObject;

public slots:
    Q_SCRIPTABLE void ShowFolders(const QStringList &uris, const QString &startup);
    Q_SCRIPTABLE void ShowItems(const QStringList &uris, const QString &startup);
    Q_SCRIPTABLE void ShowItemProperties(const QStringList &uris, const QString &startup);

private:
    void open(const QStringList &uris);
};
