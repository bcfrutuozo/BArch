// The part of Quickshell's core module the shared pages use: Singleton and Quickshell.env().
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
public:
    explicit QuickshellGlobal(QObject *parent = nullptr) : QObject(parent) {}
    // null when unset, as in Quickshell; HOME always answers (Windows has none)
    Q_INVOKABLE QVariant env(const QString &name) const;
};
