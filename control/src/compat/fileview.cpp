#include "fileview.h"

#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

FileView::FileView(QObject *parent) : QObject(parent) {
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &FileView::onDiskEvent);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &FileView::onDiskEvent);
}

void FileView::setPath(const QString &path) {
    if (path == m_path) return;
    m_path = path;
    m_text.clear();
    m_read = false;
    emit pathChanged();
    if (!m_complete) return;
    watchPaths();
    reload();
}

void FileView::setWatchChanges(bool watch) {
    if (watch == m_watch) return;
    m_watch = watch;
    emit optionsChanged();
    if (m_complete) watchPaths();
}

void FileView::componentComplete() {
    m_complete = true;
    watchPaths();
    reload();
}

// asked for before the component is complete (a binding, another object's onCompleted): read it now,
// the signal comes later
QString FileView::text() {
    if (!m_read) {
        QFile f(m_path);
        if (f.open(QIODevice::ReadOnly)) m_text = QString::fromUtf8(f.readAll());
        m_read = true;
    }
    return m_text;
}

void FileView::reload() {
    if (m_path.isEmpty()) return;
    m_stamp = stamp();
    m_read = true;
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly)) {
        m_text.clear();
        if (m_printErrors) qWarning().noquote() << "FileView:" << m_path << f.errorString();
        emit loadFailed(static_cast<int>(f.error()));
        return;
    }
    m_text = QString::fromUtf8(f.readAll());
    emit loaded();
}

// replaced in one go; through a link the file it points to is (the configurations are links into the repo)
void FileView::setText(const QString &text) {
    const QFileInfo info(m_path);
    QSaveFile f(info.isSymLink() ? info.canonicalFilePath() : m_path);
    const QByteArray bytes = text.toUtf8();
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
        qWarning().noquote() << "FileView:" << m_path << f.errorString();
        emit saveFailed(static_cast<int>(f.error()));
        return;
    }
    m_text = text;
    m_read = true;
    watchPaths();          // the watch died with the old file; this change is ours
    emit saved();
}

// the file and its folder: writers replace the file (the watch dies with the old one), and it may
// not exist yet
void FileView::watchPaths() {
    const QStringList old = m_watcher.files() + m_watcher.directories();
    if (!old.isEmpty()) m_watcher.removePaths(old);
    if (!m_watch || m_path.isEmpty()) return;
    const QFileInfo info(m_path);
    if (info.exists()) m_watcher.addPath(m_path);
    if (QFileInfo::exists(info.absolutePath())) m_watcher.addPath(info.absolutePath());
    m_stamp = stamp();
}

void FileView::onDiskEvent() {
    if (stamp() == m_stamp) return;
    watchPaths();
    emit fileChanged();
}

QByteArray FileView::stamp() const {
    const QFileInfo info(m_path);
    if (!info.exists()) return {};
    return QByteArray::number(info.lastModified().toMSecsSinceEpoch()) + '/' + QByteArray::number(info.size());
}
