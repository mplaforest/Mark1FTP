#include "LocalEntryModel.h"
#include "FolderIcon.h"

#include <QMimeData>
#include <QSet>
#include <QUrl>

namespace {
enum Column { ColIcon = 0, ColName, ColSize, ColType, ColModified, ColumnCount };

QString formatSize(qint64 bytes) {
    static const char *units[] = {"B", "KB", "MB", "GB"};
    double size = (double)bytes;
    int unit = 0;
    while (size >= 1024 && unit < 3) {
        size /= 1024;
        unit++;
    }
    return unit == 0 ? QString("%1 %2").arg((qint64)size).arg(units[unit])
                      : QString::number(size, 'f', 1) + ' ' + units[unit];
}

QString typeFromName(const QString &name) {
    int dot = name.lastIndexOf('.');
    if (dot < 0 || dot == name.length() - 1)
        return "File";
    return name.mid(dot + 1).toUpper();
}

// QFileInfo::fileName() is empty for a drive root ("C:/" has no "name" component of its
// own) - fall back to the full path so "This PC"'s drive rows show something rather than
// a blank Name cell.
QString displayName(const QFileInfo &info) {
    QString name = info.fileName();
    return name.isEmpty() ? info.absoluteFilePath() : name;
}
} // namespace

LocalEntryModel::LocalEntryModel(QObject *parent) : EntryModel(parent) {}

void LocalEntryModel::setEntries(const QFileInfoList &entries, bool hasParent) {
    beginResetModel();
    m_entries = entries;
    m_hasParent = hasParent;
    endResetModel();
}

int LocalEntryModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid())
        return 0;
    return m_entries.size() + (m_hasParent ? 1 : 0);
}

int LocalEntryModel::columnCount(const QModelIndex &) const {
    return ColumnCount;
}

bool LocalEntryModel::isParentEntryAt(int row) const {
    return m_hasParent && row == 0;
}

bool LocalEntryModel::isDirectoryAt(int row) const {
    if (isParentEntryAt(row))
        return true;
    int i = row - (m_hasParent ? 1 : 0);
    return i >= 0 && i < m_entries.size() && m_entries[i].isDir();
}

QString LocalEntryModel::nameAt(int row) const {
    if (isParentEntryAt(row))
        return "..";
    int i = row - (m_hasParent ? 1 : 0);
    return (i >= 0 && i < m_entries.size()) ? displayName(m_entries[i]) : QString();
}

QString LocalEntryModel::absolutePathAt(int row) const {
    int i = row - (m_hasParent ? 1 : 0);
    return (i >= 0 && i < m_entries.size()) ? m_entries[i].absoluteFilePath() : QString();
}

QVariant LocalEntryModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid())
        return {};
    int row = index.row();
    bool isParent = isParentEntryAt(row);
    int i = row - (m_hasParent ? 1 : 0);
    const QFileInfo *entry = (!isParent && i >= 0 && i < m_entries.size()) ? &m_entries[i] : nullptr;

    if (role == Qt::DecorationRole && index.column() == ColIcon)
        return isDirectoryAt(row) ? folderIcon() : fileIcon();

    if (role != Qt::DisplayRole)
        return {};

    switch (index.column()) {
    case ColName:
        return isParent ? QString("..") : (entry ? displayName(*entry) : QString());
    case ColSize:
        return (entry && !entry->isDir()) ? formatSize(entry->size()) : QString();
    case ColType:
        return isParent ? QString() : (isDirectoryAt(row) ? QString("Folder") : typeFromName(entry ? displayName(*entry) : QString()));
    case ColModified:
        return entry ? entry->lastModified().toString("yyyy-MM-dd HH:mm") : QString();
    default:
        return {};
    }
}

Qt::ItemFlags LocalEntryModel::flags(const QModelIndex &index) const {
    Qt::ItemFlags f = EntryModel::flags(index);
    if (index.isValid() && !isParentEntryAt(index.row()))
        f |= Qt::ItemIsDragEnabled;
    return f;
}

QMimeData *LocalEntryModel::mimeData(const QModelIndexList &indexes) const {
    QSet<int> rows;
    for (const QModelIndex &index : indexes)
        rows.insert(index.row());

    QList<QUrl> urls;
    for (int row : rows) {
        if (!isParentEntryAt(row))
            urls << QUrl::fromLocalFile(absolutePathAt(row));
    }

    auto *data = new QMimeData();
    data->setUrls(urls);
    return data;
}

QVariant LocalEntryModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case ColIcon: return "";
    case ColName: return "Name";
    case ColSize: return "Size";
    case ColType: return "Type";
    case ColModified: return "Modified";
    default: return {};
    }
}
