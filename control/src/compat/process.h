// Quickshell.Io's Process and StdioCollector: run a command (no shell), collect what it prints. On Windows the
// Linux commands the shared Stores use are mapped (platformCommand).
#pragma once
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <qqmlintegration.h>

// stdio.h defines these as macros; here they are property names
#undef stdout
#undef stderr

class StdioCollector : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
public:
    explicit StdioCollector(QObject *parent = nullptr) : QObject(parent) {}
    QString text() const { return m_text; }
    void finish(const QByteArray &bytes) {
        m_text = QString::fromUtf8(bytes);
        emit textChanged();
        emit streamFinished();
    }

signals:
    void textChanged();
    void streamFinished();

private:
    QString m_text;
};

class Process : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList command READ command WRITE setCommand NOTIFY commandChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(StdioCollector *stdout READ out WRITE setOut NOTIFY streamsChanged)
    Q_PROPERTY(StdioCollector *stderr READ err WRITE setErr NOTIFY streamsChanged)
public:
    explicit Process(QObject *parent = nullptr);
    ~Process() override;

    QStringList command() const { return m_command; }
    void setCommand(const QStringList &command);
    bool running() const { return m_running; }
    void setRunning(bool running);
    StdioCollector *out() const { return m_out; }
    void setOut(StdioCollector *c) { m_out = c; emit streamsChanged(); }
    StdioCollector *err() const { return m_err; }
    void setErr(StdioCollector *c) { m_err = c; emit streamsChanged(); }
    static QStringList platformCommand(QStringList command);

signals:
    void commandChanged();
    void runningChanged();
    void streamsChanged();
    void started();
    void exited(int code, int status);

private:
    void finish(int code, int status);

    QProcess m_process;
    QStringList m_command;
    StdioCollector *m_out = nullptr;
    StdioCollector *m_err = nullptr;
    bool m_running = false;
};
