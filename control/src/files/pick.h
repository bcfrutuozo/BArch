// The window as another program's file dialog (barch-files --pick, started by bus/main.cpp): what is asked comes as JSON on
// the standard input, the answer is one line of JSON on the standard output, and closing with none is "canceled".
//   {kind: open|save|files, title, accept, app, multiple, directory, folder, name, names, filters: [{name, only}], filter,
//    choices: [{id, label, options: [[id, label]], value}]}  ->  {paths, filter, choices}
#pragma once
#include <QJSValue>
#include <QObject>
#include <QVariantMap>
#include <qqmlregistration.h>

namespace files {

class Pick : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool on READ on CONSTANT)
    Q_PROPERTY(QVariantMap ask READ ask CONSTANT)

public:
    static bool read(const QByteArray &json);          // before the window: what is asked
    static QVariantMap asked();
    bool on() const { return !asked().isEmpty(); }
    QVariantMap ask() const { return asked(); }
    Q_INVOKABLE void look(const QString &path, const QJSValue &done);          // done({kind: none|dir|file, parent, writable})
    Q_INVOKABLE void answer(const QStringList &paths, int filter, const QVariantMap &choices);
    Q_INVOKABLE void into(const QString &dir, const QVariantMap &choices);          // of `files`: names nothing there has yet
};

}  // namespace files
