// Taking a capture (grim, slurp) and the ones already taken.
#pragma once
#include <QJSValue>
#include <QObject>
#include <QVariant>
#include <qqmlregistration.h>

#include <memory>

namespace shot {

QString folder();          // ~/Pictures/Screenshots
// waits for the area to be chosen; mode: region (a window with a click, an area by dragging), window (the focused one), screen. Empty: given up, or why in error
QString take(const QString &mode, int delay, QString *error);

class Shots : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList list READ list NOTIFY listChanged)          // the newest first
    Q_PROPERTY(QString folder READ where CONSTANT)

public:
    explicit Shots(QObject *parent = nullptr);
    ~Shots() override;
    QStringList list() const { return m_list; }
    QString where() const { return folder(); }
    Q_INVOKABLE void look();
    Q_INVOKABLE void take(const QString &mode, int delay, const QJSValue &done);          // done(path, error)
    Q_INVOKABLE void paste(const QJSValue &done);          // the picture that was copied, kept as a capture: done(path, error)
    Q_INVOKABLE void pin(const QString &path);          // over the other windows (src/pin)
    Q_INVOKABLE void throwAway(const QString &path);
    Q_INVOKABLE QString when(const QString &path) const;

signals:
    void listChanged();
    void told(const QString &text, bool bad);

private:
    QStringList m_list;
    std::shared_ptr<bool> m_gone = std::make_shared<bool>(false);
};

}  // namespace shot
