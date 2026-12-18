// The part of Quickshell's core module the shared pages use: Singleton, Quickshell.env() and clipboardText.
#pragma once
#include <QList>
#include <QObject>
#include <QQmlListProperty>
#include <QVariant>
#include <qqmlintegration.h>

// the root of a singleton: an object that holds other objects (timers, file views)
class Singleton : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQmlListProperty<QObject> data READ data CONSTANT)
    Q_CLASSINFO("DefaultProperty", "data")
public:
    explicit Singleton(QObject *parent = nullptr) : QObject(parent) {}
    QQmlListProperty<QObject> data() { return {this, &m_data}; }

private:
    QList<QObject *> m_data;
};

class QuickshellGlobal : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Quickshell)
    QML_SINGLETON
    Q_PROPERTY(QString clipboardText READ clipboardText WRITE setClipboardText NOTIFY clipboardTextChanged)
public:
    explicit QuickshellGlobal(QObject *parent = nullptr);
    // null when unset, as in Quickshell; HOME always answers (Windows has none)
    Q_INVOKABLE QVariant env(const QString &name) const;
    QString clipboardText() const;
    void setClipboardText(const QString &text);

signals:
    void clipboardTextChanged();
};
