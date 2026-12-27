#include "pick.h"
#include "background.h"

#include <QDir>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QtQml>

#include <cstdio>
#include <memory>
#include <utility>

namespace files {

static QVariantMap s_asked;
static bool s_answered = false;

bool Pick::read(const QByteArray &json) {
    s_asked = QJsonDocument::fromJson(json).object().toVariantMap();
    return s_asked.contains("kind");
}
QVariantMap Pick::asked() { return s_asked; }

void Pick::look(const QString &path, const QJSValue &done) {
    // only the window's thread may copy `done` or let it go
    pool()->start([this, job = std::make_shared<Job>(), path, held = std::make_shared<QJSValue>(done)] {
        const QFileInfo f(path), up(f.path());
        // a file of its own is written over in place; a new one needs the folder
        const QVariantMap found{{"kind", f.isDir() ? "dir" : f.exists() || f.isSymLink() ? "file" : "none"}, {"parent", up.isDir()}, {"writable", f.exists() ? f.isWritable() : up.isWritable()}};
        Job::deliver(job, [this, held, found] { std::exchange(*held, {}).call({qjsEngine(this)->toScriptValue(found)}); });
    });
}

static void say(const QStringList &paths, int filter, const QVariantMap &choices) {
    if (s_answered) return;
    s_answered = true;
    const QByteArray line = QJsonDocument(QJsonObject{{"paths", QJsonArray::fromStringList(paths)}, {"filter", filter}, {"choices", QJsonObject::fromVariantMap(choices)}}).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
    std::fflush(stdout);
}
void Pick::answer(const QStringList &paths, int filter, const QVariantMap &choices) { if (!paths.isEmpty()) say(paths, filter, choices); }

void Pick::into(const QString &dir, const QVariantMap &choices) {
    QStringList paths;
    QSet<QString> used;
    for (const QVariant &v : s_asked["names"].toList()) {
        const QString name = QFileInfo(v.toString()).fileName();
        if (name.isEmpty()) continue;
        const qsizetype dot = name.lastIndexOf('.');
        const QString stem = dot > 0 ? name.left(dot) : name, end = dot > 0 ? name.mid(dot) : QString();
        QString free = name;
        for (int i = 2; used.contains(free) || QFileInfo(dir + '/' + free).exists() || QFileInfo(dir + '/' + free).isSymLink(); ++i) free = stem + " (" + QString::number(i) + ')' + end;
        used.insert(free);
        paths << QDir::cleanPath(dir + '/' + free);
    }
    if (!paths.isEmpty()) say(paths, -1, choices);
}

}  // namespace files
