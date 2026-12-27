// What a note's text says, and small changes to it: pure (tests/test_notes.cpp).
#pragma once
#include <QList>
#include <QString>
#include <QStringList>

namespace notes {

QString titleOf(const QString &text, const QString &file);          // its first heading or line, or the file's name
QString fileFor(const QString &title);          // a name every system and the cloud accept, without the ending
QString excerpt(const QString &text, const QString &query);          // what is shown under the title: where the words were found, or how it starts
QStringList tagsOf(const QString &text);          // #word, outside code
QStringList linksOf(const QString &text);          // [[Another note]]
QString relink(const QString &text, const QString &from, const QString &to);
bool found(const QString &folded, const QString &query);          // every word of it; the text already folded

struct Tasks { int done = 0, all = 0; };
Tasks tasksOf(const QString &text);

// an edit of the editor's: what replaces from..to, and where the cursor stays
struct Edit { int from = 0, to = 0; QString with; int cursor = 0; int end = -1; bool any = false; };
Edit enter(const QString &text, int cursor);          // Enter in a list goes on with it, in an empty item it ends it
Edit indent(const QString &text, int from, int to, bool back);
Edit tick(const QString &text, int cursor);          // the task of that line: done or not; a plain line becomes a task
Edit wrap(const QString &text, int from, int to, const QString &mark);          // **bold**, or no more
Edit heading(const QString &text, int cursor);          // none, #, ##, ###, none

}  // namespace notes
