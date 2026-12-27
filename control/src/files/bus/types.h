// What a file dialog's request carries, as D-Bus writes it (org.freedesktop.impl.portal.FileChooser)
#pragma once
#include <QDBusArgument>
#include <QList>
#include <QMetaType>
#include <QString>

struct Rule { uint kind = 0; QString text; };          // 0 a pattern of names, 1 a MIME type
struct Filter { QString name; QList<Rule> rules; };
struct Option { QString id, label; };
struct Choice { QString id, label; QList<Option> options; QString value; };          // with no options: true or false

inline QDBusArgument &operator<<(QDBusArgument &a, const Rule &r) { a.beginStructure(); a << r.kind << r.text; a.endStructure(); return a; }
inline const QDBusArgument &operator>>(const QDBusArgument &a, Rule &r) { a.beginStructure(); a >> r.kind >> r.text; a.endStructure(); return a; }
inline QDBusArgument &operator<<(QDBusArgument &a, const Filter &f) { a.beginStructure(); a << f.name << f.rules; a.endStructure(); return a; }
inline const QDBusArgument &operator>>(const QDBusArgument &a, Filter &f) { a.beginStructure(); a >> f.name >> f.rules; a.endStructure(); return a; }
inline QDBusArgument &operator<<(QDBusArgument &a, const Option &o) { a.beginStructure(); a << o.id << o.label; a.endStructure(); return a; }
inline const QDBusArgument &operator>>(const QDBusArgument &a, Option &o) { a.beginStructure(); a >> o.id >> o.label; a.endStructure(); return a; }
inline QDBusArgument &operator<<(QDBusArgument &a, const Choice &c) { a.beginStructure(); a << c.id << c.label << c.options << c.value; a.endStructure(); return a; }
inline const QDBusArgument &operator>>(const QDBusArgument &a, Choice &c) { a.beginStructure(); a >> c.id >> c.label >> c.options >> c.value; a.endStructure(); return a; }

Q_DECLARE_METATYPE(Rule)
Q_DECLARE_METATYPE(Filter)
Q_DECLARE_METATYPE(Option)
Q_DECLARE_METATYPE(Choice)
