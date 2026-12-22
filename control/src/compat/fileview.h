// Quickshell.Io's FileView: a text file, re-read when it changes on disk, and written whole.
#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlParserStatus>
#include <QString>
#include <qqmlintegration.h>

class FileView : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool blockLoading MEMBER m_blockLoading NOTIFY optionsChanged)     // loading always blocks here
    Q_PROPERTY(bool printErrors MEMBER m_printErrors NOTIFY optionsChanged)
    Q_PROPERTY(bool watchChanges READ watchChanges WRITE setWatchChanges NOTIFY optionsChanged)
public:
    explicit FileView(QObject *parent = nullptr);

    QString path() const { return m_path; }
    void setPath(const QString &path);
    bool watchChanges() const { return m_watch; }
    void setWatchChanges(bool watch);

    Q_INVOKABLE QString text();
    Q_INVOKABLE void reload();
    Q_INVOKABLE void setText(const QString &text);

    void classBegin() override {}
    void componentComplete() override;

signals:
    void pathChanged();
    void optionsChanged();
    void fileChanged();
    void loaded();
    void loadFailed(int error);
    void saved();
    void saveFailed(int error);

private:
    void watchPaths();
    void onDiskEvent();
    QByteArray stamp() const;

    QString m_path;
    QString m_text;
    QByteArray m_stamp;          // what was on disk last time, so a change of a neighbour is not one of ours
    QFileSystemWatcher m_watcher;
    bool m_blockLoading = false;
    bool m_printErrors = true;
    bool m_watch = false;
    bool m_complete = false;
    bool m_read = false;
};
