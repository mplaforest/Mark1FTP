#include "RemoteEntryModel.h"
#include "DirectoryBrowserWidget.h"
#include "FolderIcon.h"

#include <QMimeData>

namespace {
enum Column { ColIcon = 0, ColName, ColSize, ColType, ColModified, ColPermissions, ColumnCount };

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
} // namespace

RemoteEntryModel::RemoteEntryModel(QObject *parent) : EntryModel(parent) {}

void RemoteEntryModel::setEntries(const std::vector<RemoteEntry> &entries, bool hasParent) {
    beginResetModel();
    m_entries = entries;
    m_hasParent = hasParent;
    endResetModel();
}

int RemoteEntryModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid())
        return 0;
    return (int)m_entries.size() + (m_hasParent ? 1 : 0);
}

int RemoteEntryModel::columnCount(const QModelIndex &) const {
    return ColumnCount;
}

bool RemoteEntryModel::isParentEntryAt(int row) const {
    return m_hasParent && row == 0;
}

bool RemoteEntryModel::isDirectoryAt(int row) const {
    if (isParentEntryAt(row))
        return true;
    int i = row - (m_hasParent ? 1 : 0);
    return i >= 0 && i < (int)m_entries.size() && m_entries[i].isDirectory;
}

bool RemoteEntryModel::isSymlink(const QString &name) const {
    for (const RemoteEntry &entry : m_entries) {
        if (entry.name == name)
            return entry.isSymlink;
    }
    return false;
}

QString RemoteEntryModel::fullPathAt(int row) const {
    QString base = m_currentPath;
    while (base.size() > 1 && base.endsWith('/'))
        base.chop(1);
    return base + '/' + nameAt(row);
}

Qt::ItemFlags RemoteEntryModel::flags(const QModelIndex &index) const {
    Qt::ItemFlags f = EntryModel::flags(index);
    // The ".." parent row isn't a real downloadable entry - everything else is at least
    // draggable; mimeData() below is what actually decides whether a directory row (not a
    // symlink) contributes anything to the drag.
    if (!isParentEntryAt(index.row()))
        f |= Qt::ItemIsDragEnabled;
    return f;
}

QMimeData *RemoteEntryModel::mimeData(const QModelIndexList &indexes) const {
    QStringList paths;
    for (const QModelIndex &index : indexes) {
        if (index.column() != 0 || isParentEntryAt(index.row()))
            continue;
        // Directories aren't draggable-to-download (downloading is single-file only,
        // same scope as the right-click Download action) - a symlink is allowed through
        // since FTP's own isDirectory guess for one may turn out to be wrong anyway.
        if (isDirectoryAt(index.row()) && !isSymlink(nameAt(index.row())))
            continue;
        paths << fullPathAt(index.row());
    }
    paths.removeDuplicates();
    if (paths.isEmpty())
        return nullptr;

    auto *mime = new QMimeData();
    mime->setData(DirectoryBrowserWidget::kRemotePathsMimeType, paths.join('\n').toUtf8());
    return mime;
}

QString RemoteEntryModel::nameAt(int row) const {
    if (isParentEntryAt(row))
        return "..";
    int i = row - (m_hasParent ? 1 : 0);
    return (i >= 0 && i < (int)m_entries.size()) ? m_entries[i].name : QString();
}

QVariant RemoteEntryModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid())
        return {};
    int row = index.row();
    bool isParent = isParentEntryAt(row);
    int i = row - (m_hasParent ? 1 : 0);
    const RemoteEntry *entry = (!isParent && i >= 0 && i < (int)m_entries.size()) ? &m_entries[i] : nullptr;

    if (role == Qt::DecorationRole && index.column() == ColIcon)
        return isDirectoryAt(row) ? folderIcon() : fileIcon();

    if (role != Qt::DisplayRole)
        return {};

    switch (index.column()) {
    case ColName:
        return isParent ? QString("..") : (entry ? entry->name : QString());
    case ColSize:
        return (entry && !entry->isDirectory) ? formatSize(entry->size) : QString();
    case ColType:
        return isParent ? QString() : (isDirectoryAt(row) ? QString("Folder") : typeFromName(entry ? entry->name : QString()));
    case ColModified:
        return (entry && entry->modified.isValid()) ? entry->modified.toString("yyyy-MM-dd HH:mm") : QString();
    case ColPermissions:
        return (entry && !entry->permissions.isEmpty()) ? entry->permissions : (entry ? QString("-") : QString());
    default:
        return {};
    }
}

QVariant RemoteEntryModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case ColIcon: return "";
    case ColName: return "Name";
    case ColSize: return "Size";
    case ColType: return "Type";
    case ColModified: return "Modified";
    case ColPermissions: return "Permissions";
    default: return {};
    }
}
