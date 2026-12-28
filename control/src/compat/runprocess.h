// Quickshell.Io's Process, StdioCollector and SplitParser: run a command (no shell), collect what it prints or read it
// line by line (not process.h: this folder is in the include path, and that name hides the C runtime's own on Windows).
// On Windows the Linux commands the shared Stores use are mapped (platformcommand.h).
#pragma once
#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QQmlParserStatus>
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

class SplitParser : public QObject {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit SplitParser(QObject *parent = nullptr) : QObject(parent) {}
    void feed(const QByteArray &bytes) {
        m_rest += bytes;
        for (qsizetype i; (i = m_rest.indexOf('\n')) >= 0;) {
            const QString line = QString::fromUtf8(m_rest.first(i));
            m_rest.remove(0, i + 1);
            emit read(line);
        }
    }
    void finish() {          // a last line with no end
        if (!m_rest.isEmpty()) emit read(QString::fromUtf8(m_rest));
        m_rest.clear();
    }

signals:
    void read(const QString &data);

private:
    QByteArray m_rest;
};

class Process : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ELEMENT
    Q_PROPERTY(QStringList command READ command WRITE setCommand NOTIFY commandChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(QObject *stdout READ out WRITE setOut NOTIFY streamsChanged)
    Q_PROPERTY(StdioCollector *stderr READ err WRITE setErr NOTIFY streamsChanged)
public:
    explicit Process(QObject *parent = nullptr);
    ~Process() override;

    // `running: true` in QML is set before `command` when that is a binding: it starts once both are there
    void classBegin() override { m_complete = false; }
    void componentComplete() override;

    QStringList command() const { return m_command; }
    void setCommand(const QStringList &command);
    bool running() const { return m_running; }
    void setRunning(bool running);
    QObject *out() const { return m_out; }          // a StdioCollector or a SplitParser
    void setOut(QObject *parser);
    StdioCollector *err() const { return m_err; }
    void setErr(StdioCollector *c) { m_err = c; emit streamsChanged(); }

signals:
    void commandChanged();
    void runningChanged();
    void streamsChanged();
    void started();
    void exited(int code, int status);

private:
    void onOutput();
    void finish(int code, int status);

    QProcess m_process;
    QStringList m_command;
    QObject *m_out = nullptr;
    StdioCollector *m_err = nullptr;
    bool m_complete = true, m_wanted = false;
    bool m_running = false;
};
