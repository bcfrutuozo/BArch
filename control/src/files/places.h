// The sidebar: what is pinned, this machine's disks, what is plugged in and the network's shares, each with its room, live.
#pragma once
#include "background.h"
#include "core.h"

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class QSocketNotifier;

namespace files {

class Places : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList pinned READ pinned NOTIFY changed)
    Q_PROPERTY(QVariantList computer READ computer NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    Q_PROPERTY(QVariantList network READ network NOTIFY changed)
    Q_PROPERTY(QVariantMap trash READ trash NOTIFY changed)          // with `all`: [{ path, label, count }], one per disk
    Q_PROPERTY(QVariantList roots READ roots NOTIFY changed)          // the paths with a name of their own; crumbs() and label() use them
    Q_PROPERTY(QString home READ home CONSTANT)

public:
    explicit Places(QObject *parent = nullptr);
    ~Places() override;
    QVariantList pinned() const { return m_pinned; }
    QVariantList computer() const { return m_computer; }
    QVariantList devices() const { return m_devices; }
    QVariantList network() const { return m_network; }
    QVariantMap trash() const { return m_trash; }
    QVariantList roots() const { QVariantList l; for (const Root &r : m_roots) l.append(r.path); return l; }
    QString home() const;

    Q_INVOKABLE bool isPinned(const QString &path) const;
    Q_INVOKABLE void pin(const QString &path);
    Q_INVOKABLE void unpin(const QString &path);
    Q_INVOKABLE QVariantList crumbs(const QString &path) const;
    Q_INVOKABLE QString typed(const QString &text, const QString &here) const;
    Q_INVOKABLE QString label(const QString &path) const;          // of a tab
    Q_INVOKABLE QStringList complete(const QString &text, const QString &here) const;          // folders that go on from what is typed
    Q_INVOKABLE void refresh();
    // what the window remembers (~/.local/state/barch/files.json)
    Q_INVOKABLE QVariant setting(const QString &key, const QVariant &fallback) const;
    Q_INVOKABLE void set(const QString &key, const QVariant &value);

signals:
    void changed();

private:
    QVariantList basics() const;
    QStringList pins() const;

    QVariantList m_pinned, m_computer, m_devices, m_network;
    QVariantMap m_trash, m_settings;
    QList<Root> m_roots;
    QFileSystemWatcher m_disks;
    QTimer m_again, m_every;
    QSocketNotifier *m_mounts = nullptr;
    int m_mountsFd = -1;
    JobPtr m_job;
};

}  // namespace files
