// What every program of BArch asks the desktop for, and what each remembers. For QML, in BArch.Kit.
#pragma once
#include <QJSValue>
#include <QObject>
#include <QVariant>
#include <qqmlregistration.h>

#include <functional>

class QImage;

namespace kit {

// runs one command, off the window's back: out, and err when it did not end well
void run(QObject *owner, const QStringList &command, std::function<void(int code, const QByteArray &out, const QByteArray &err)> done, int seconds = 60, const QByteArray &input = {});
void launch(const QStringList &command, const QString &dir = {});          // on its own, in its own scope
QString freeName(const QString &path);          // the same, or with the first number nothing has: "a (2).png"
QString toTrash(const QStringList &paths);          // empty, or why not

// slow, never in the window's thread: the words in a picture (tesseract), and what a QR or bar code in it says (zbar)
QString textIn(const QImage &image);
QString codeIn(const QImage &image);

class Sys : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;
    Q_INVOKABLE QString home() const;
    Q_INVOKABLE bool has(const QString &path) const;          // a file or folder there
    Q_INVOKABLE QVariantMap stateOf(const QString &program) const;          // what another of BArch's programs keeps: rgb, the lights
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE void open(const QString &path);          // with the program of its kind; an address too
    Q_INVOKABLE void show(const QString &path);          // in BArch Files
    Q_INVOKABLE void barch(const QStringList &command);          // a command of barch, on its own
    Q_INVOKABLE void terminal(const QStringList &command);
    Q_INVOKABLE void notify(const QString &title, const QString &text, const QString &app);
    Q_INVOKABLE void toPhone(const QStringList &paths, const QJSValue &done);          // done({ok, url, qr, error})
    Q_INVOKABLE void pick(const QVariantMap &ask, const QJSValue &done);          // BArch Files as the dialog (src/files/pick.h): done([paths])
    Q_INVOKABLE static QString size(double bytes);          // 1.2 GB
};

// ~/.local/state/barch/<program>.json
class Keep : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit Keep(QObject *parent = nullptr);
    Q_INVOKABLE QVariant get(const QString &key, const QVariant &fallback = {}) const;
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    static void name(const QString &program);          // before the window

private:
    QVariantMap m_all;
};

}  // namespace kit
