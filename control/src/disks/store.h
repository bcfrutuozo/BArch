// The disks for the window, and what is done to them through udisks, which asks for the password when it has to.
#pragma once
#include "change.h"

#include <QObject>
#include <QVariant>
#include <qqmlregistration.h>

#include <atomic>
#include <functional>
#include <memory>

class QTimer;

namespace disks {

class Store : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    Q_PROPERTY(QStringList kept MEMBER m_kept WRITE setKept NOTIFY keptChanged)          // protected by hand
    Q_PROPERTY(QVariantMap health READ health NOTIFY healthChanged)          // by name: nvme0 -> agent/disk.py's lines
    Q_PROPERTY(QStringList formats READ formats NOTIFY changed)          // what udisks can make here
    Q_PROPERTY(QVariantMap job READ job NOTIFY jobChanged)          // {what, path, stage, done, all}: one at a time; empty for none

public:
    explicit Store(QObject *parent = nullptr);
    ~Store() override;
    QVariantList list() const { return m_list; }
    QVariantMap health() const { return m_health; }
    QStringList formats() const { return m_formats; }
    QVariantMap job() const { return m_job; }
    void setKept(const QStringList &k) { if (k != m_kept) { m_kept = k; emit keptChanged(); look(); } }

    Q_INVOKABLE void look();
    Q_INVOKABLE void mount(const QString &path);
    Q_INVOKABLE void unmount(const QString &path);
    Q_INVOKABLE void eject(const QString &path);          // everything on it unmounted, and the power off
    Q_INVOKABLE void check(const QString &path);          // the file system, unmounted, only looking
    // how: {fs, label, pass, wipe}. Every one looks again before touching anything (change.h)
    Q_INVOKABLE void format(const QVariantMap &disk, const QVariantMap &how);
    Q_INVOKABLE void table(const QVariantMap &disk, const QString &type);
    Q_INVOKABLE void addPart(const QVariantMap &disk, double start, double size, const QVariantMap &how);
    Q_INVOKABLE void formatPart(const QVariantMap &disk, const QVariantMap &part, const QVariantMap &how);
    Q_INVOKABLE void removePart(const QVariantMap &disk, const QVariantMap &part);
    Q_INVOKABLE void resizePart(const QVariantMap &disk, const QVariantMap &part, double size);
    Q_INVOKABLE void rebuildPart(const QVariantMap &disk, const QVariantMap &part, const QVariantMap &how, double size, const QString &by);          // the files stay
    Q_INVOKABLE void labelPart(const QVariantMap &disk, const QVariantMap &part, const QString &label);
    Q_INVOKABLE void repairPart(const QVariantMap &disk, const QVariantMap &part);
    Q_INVOKABLE void typePart(const QVariantMap &disk, const QVariantMap &part, const QString &kind);
    Q_INVOKABLE void room(const QVariantMap &disk, const QVariantMap &part);          // answered by roomKnown
    Q_INVOKABLE QString labelFor(const QString &fs, const QString &label) const { return disks::labelFor(fs, label); }
    Q_INVOKABLE void unlock(const QString &path, const QString &pass);
    Q_INVOKABLE void lock(const QVariantMap &part);
    Q_INVOKABLE void letGo(const QString &id, bool on);          // its encrypted parts may be lost, until the window closes
    Q_INVOKABLE void attach(const QString &image, bool readOnly);
    Q_INVOKABLE void surface(const QVariantMap &disk);          // all of it read
    Q_INVOKABLE void capacity(const QVariantMap &disk, bool whole);          // written and read back: is it as big as it says
    Q_INVOKABLE void write(const QVariantMap &disk, const QString &image);
    Q_INVOKABLE void saveTo(const QVariantMap &disk, const QString &image);
    Q_INVOKABLE void measure(const QString &path, const QString &folder);
    Q_INVOKABLE void compare(const QString &image);          // its sha256, against what is beside it: answered by compared
    Q_INVOKABLE QVariantMap about(const QString &image) const;          // {name, size, plain, packed, warn, promised}
    Q_INVOKABLE void stop() { if (m_stop) *m_stop = true; }
    Q_INVOKABLE QString folder(const QStringList &mounts) const;          // a folder of ours there, to measure in, or nothing

signals:
    void changed();
    void keptChanged();
    void healthChanged();
    void jobChanged();
    void told(const QString &text, bool bad);
    void finished(const QString &what, const QString &path, bool ok, const QString &text);
    void roomKnown(const QString &path, const QVariantMap &room);          // {least, most, rebuild, why, used}
    void attached(const QString &path);
    void measured(const QString &path, const QVariantMap &speed);
    void compared(const QString &image, const QString &sha256, const QString &promised);

private:
    using Work = std::function<QString(std::atomic<bool> &stop, const std::function<void(const QString &, double, double)> &told)>;          // returns the error
    void begin(const QString &what, const QString &path, const QString &good, Work work);
    void ask(const std::function<QString()> &call, const QString &good);

    QVariantList m_list;
    QVariantMap m_health, m_job;
    QStringList m_kept, m_freed, m_formats;
    Rights rights() const { return {m_kept, m_freed}; }
    std::shared_ptr<std::atomic<bool>> m_stop;
    QTimer *m_timer;
    std::shared_ptr<bool> m_gone = std::make_shared<bool>(false);
};

}  // namespace disks
