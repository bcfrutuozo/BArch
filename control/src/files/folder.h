// One pane: a folder's files, or what a search under it found, with its history, order and selection. Reads only.
#pragma once
#include "background.h"
#include "core.h"

#include <QAbstractListModel>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

namespace files {

struct Entry {
    QString name, path;
    bool dir = false, link = false, hidden = false;
    qint64 size = 0;
    QDateTime modified;
    QString where, line;          // of a search: the folder it is in, and the text found
    int children = -1;            // of a folder, once counted
    qint64 room = -1;             // of a folder, everything in it, once added up
};
QList<Entry> listFolder(const QString &path, QString *error);
void sortEntries(QList<Entry> &list, const QString &key, bool descending);

class Folder : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY stateChanged)          // still looking
    Q_PROPERTY(bool results READ results NOTIFY stateChanged)              // the rows are a search's
    Q_PROPERTY(QString packed READ packed NOTIFY stateChanged)             // the archive this is inside of, or empty
    Q_PROPERTY(bool deep READ deep WRITE setDeep NOTIFY filterChanged)     // a search goes below this folder
    Q_PROPERTY(QVariantMap filter READ filter NOTIFY filterChanged)        // { type, size, when }, see core.h
    Q_PROPERTY(bool measuring READ measuring WRITE setMeasuring NOTIFY orderChanged)          // what takes room: folders with their whole size, the biggest first
    Q_PROPERTY(QStringList only READ only WRITE setOnly NOTIFY filterChanged)                 // of a file dialog: *.png, image/png
    Q_PROPERTY(bool canBack READ canBack NOTIFY pathChanged)
    Q_PROPERTY(bool canForward READ canForward NOTIFY pathChanged)
    Q_PROPERTY(bool canUp READ canUp NOTIFY pathChanged)
    Q_PROPERTY(bool hidden READ hidden WRITE setHidden NOTIFY orderChanged)
    Q_PROPERTY(QString sortKey READ sortKey NOTIFY orderChanged)
    Q_PROPERTY(bool descending READ descending NOTIFY orderChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int kept READ kept NOTIFY countChanged)          // hidden ones not shown
    Q_PROPERTY(int current READ current NOTIFY selectionChanged)
    Q_PROPERTY(QString currentPath READ currentPath NOTIFY selectionChanged)
    Q_PROPERTY(QStringList selection READ selection NOTIFY selectionChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY summaryChanged)

public:
    enum Role { Name = Qt::UserRole + 1, Path, Dir, Link, Size, Modified, Icon, Glyph, Tag, Where, Text, Kind, Stamp, Picked, Dim, Part };

    explicit Folder(QObject *parent = nullptr);
    ~Folder() override;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString path() const { return m_path; }
    QString error() const { return m_error; }
    bool loading() const { return m_loading; }
    bool searching() const { return m_searching; }
    bool results() const { return !m_query.isEmpty() || !m_filter.empty(); }
    QString packed() const { return m_packed; }
    bool deep() const { return m_deep; }
    void setDeep(bool on);
    QVariantMap filter() const { return {{"type", m_filter.type}, {"size", m_filter.size}, {"when", m_filter.when}}; }
    Q_INVOKABLE void setFilter(const QString &key, const QString &value);
    bool measuring() const { return m_measuring; }
    void setMeasuring(bool on);
    QStringList only() const { return m_only; }
    void setOnly(const QStringList &only);
    bool canBack() const { return m_at > 0; }
    bool canForward() const { return m_at + 1 < m_history.size(); }
    bool canUp() const;
    bool hidden() const { return m_hidden; }
    void setHidden(bool on);
    QString sortKey() const { return m_key; }
    bool descending() const { return m_descending; }
    int kept() const { return results() ? 0 : int(m_all.size() - m_rows.size()); }
    int count() const { return int(m_rows.size()); }
    int current() const { return m_current; }
    QString currentPath() const { return m_current >= 0 && m_current < m_rows.size() ? m_rows[m_current].path : QString(); }
    QStringList selection() const;          // in the order of the list
    Q_INVOKABLE QStringList byDate() const;          // the selection, the oldest first
    QString summary() const;

    Q_INVOKABLE void open(const QString &path);          // a file: its folder, with it selected
    Q_INVOKABLE void enter(const QString &archive);          // a zip like a folder
    Q_INVOKABLE void reveal(const QStringList &paths);          // selects these once they are in the list
    Q_INVOKABLE void back();
    Q_INVOKABLE void forward();
    Q_INVOKABLE void up();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void sortBy(const QString &key);          // name, modified, size; again: the other way round
    Q_INVOKABLE void order(const QString &key, bool descending);
    Q_INVOKABLE void search(const QString &query, bool inside);
    Q_INVOKABLE void clearSearch();
    Q_INVOKABLE QVariantMap at(int row) const;
    Q_INVOKABLE void pick(int row);
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void range(int row);          // from the last one picked alone
    Q_INVOKABLE void bandStart(bool keep);          // of a drag over nothing; keep: besides what is selected
    Q_INVOKABLE void band(int firstLine, int lastLine, int firstColumn, int lastColumn, int columns);
    Q_INVOKABLE void all();
    Q_INVOKABLE void none();
    Q_INVOKABLE int typed(const QString &letters) const;          // the next row whose name begins so, or -1

signals:
    void pathChanged();
    void stateChanged();
    void orderChanged();
    void filterChanged();
    void countChanged();
    void selectionChanged();
    void summaryChanged();

private:
    void go(const QString &path, const QString &select, bool remember);
    void load(bool again);
    void loaded(QList<Entry> list, const QString &error, bool again, bool network, const QString &packed);
    bool wanted(const Entry &e) const;
    void measure();
    void show(QList<Entry> rows);          // with as few changes as it takes, so the list stays where it is
    void rebuild();
    void countFolders(bool network);
    void readGit(bool network);
    void selected();

    QString m_path, m_error, m_select, m_query, m_key = "name", m_packed;
    Filter m_filter;
    QStringList m_only;
    qint64 m_most = 0;          // the biggest one's room
    bool m_loading = false, m_searching = false, m_hidden = false, m_descending = false, m_inside = false, m_deep = true, m_measuring = false;
    QStringList m_history;
    int m_at = -1, m_current = -1, m_anchor = -1;
    QList<Entry> m_all, m_rows, m_found;
    QSet<QString> m_picked, m_reveal, m_base;
    QHash<QString, QString> m_tags;
    QFileSystemWatcher m_watcher;
    QTimer m_changed, m_sorting;
    JobPtr m_listing, m_counting, m_git, m_looking, m_adding;
};

}  // namespace files
