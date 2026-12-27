// What the window asks of the desktop: open a file, the programs for it, the clipboard, a disk's eject, the iPhone, a file's
// earlier versions, and emptying the trash (trash.h). What copies, moves and renames is Ops (ops.h).
#pragma once
#include <QJSValue>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <functional>

namespace files {

class Desk : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool linuxHere READ linuxHere CONSTANT)

public:
    using QObject::QObject;
#ifdef Q_OS_WIN
    bool linuxHere() const { return false; }
#else
    bool linuxHere() const { return true; }
#endif
    Q_INVOKABLE void open(const QString &path);
    Q_INVOKABLE void openWith(const QString &app, const QStringList &paths);          // an app of apps()
    Q_INVOKABLE void apps(const QString &path, const QJSValue &done);                 // [{ id, name }], the default first
    Q_INVOKABLE void choose(const QString &path);                                     // Windows' own "Open with"
    Q_INVOKABLE void terminal(const QString &dir);
    Q_INVOKABLE void edit(const QString &path);                                       // in Neovim
    Q_INVOKABLE void editAsRoot(const QString &path);                                 // the same through sudoedit, which asks for the password
    Q_INVOKABLE void editable(const QString &path, const QJSValue &done);             // done(is it a text)
    Q_INVOKABLE void notify(const QString &title, const QString &text);                // through the bar
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE QString uris(const QStringList &paths) const;                         // of a drag, text/uri-list
    Q_INVOKABLE void mount(const QString &device, const QJSValue &done);              // done(error)
    Q_INVOKABLE void eject(const QString &device, const QJSValue &done);
    Q_INVOKABLE void toPhone(const QStringList &paths, const QJSValue &done);         // done({ ok, url, qr, error })
    Q_INVOKABLE void details(const QString &what, const QString &path, const QJSValue &done);          // agent/fileinfo.py show, size or hash
    // deletes for good, only what is directly in a trash of the user's; the window asks first. done(how many, what failed and why)
    Q_INVOKABLE void purge(const QStringList &paths, const QJSValue &done);          // .../Trash/files/name
    Q_INVOKABLE void trashed(const QJSValue &done);                                    // done(paths), of every disk's
    Q_INVOKABLE void versions(const QString &path, bool backup, const QJSValue &done);          // done([{ kind, id, time, what }])
    Q_INVOKABLE void versionFile(const QString &path, const QString &kind, const QString &id, const QJSValue &done);          // done(file, error)
    // the lines that changed from one text to the other: done([{ kind: "+" "-" " " "@", text, a, b }], error)
    Q_INVOKABLE void compare(const QString &old, const QString &now, const QJSValue &done);
    Q_INVOKABLE void openVersion(const QString &path, const QString &kind, const QString &id, const QJSValue &done);          // done(error)

private:
    void run(const QStringList &command, std::function<void(int, const QByteArray &, const QByteArray &)> done, int seconds = 60);
    static void start(const QStringList &command, const QString &dir = {});          // on its own, in its own scope
    static QStringList python(const QString &script);
};

}  // namespace files
