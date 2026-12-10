#pragma once

#include "EntryModel.h"
#include "RemoteClient.h"

#include <vector>

class QMimeData;

// Columns mirror ExifBatchEditor's remote GridView: Icon / Name / Size / Type / Modified /
// Permissions. The folder icon is drawn solid (see FolderIcon.h), not a font glyph.
class RemoteEntryModel : public EntryModel {
public:
    explicit RemoteEntryModel(QObject *parent = nullptr);

    // hasParent=true inserts a synthetic ".." row at the top (hidden at the remote root).
    void setEntries(const std::vector<RemoteEntry> &entries, bool hasParent);
    // The directory these entries came from - needed to build full paths for drag-out
    // (see mimeData()), since entries only ever store their own bare name.
    void setCurrentPath(const QString &path) { m_currentPath = path; }

    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    bool isDirectoryAt(int row) const override;
    QString nameAt(int row) const override;
    bool isParentEntryAt(int row) const override;

    // Looked up by name rather than row - RemoteBrowserWidget::doDelete only has the
    // already-combined path at that point, not the row it came from. A symlink's isDirectory
    // reflects its (possibly guessed, see RemoteEntry) TARGET type, which is the wrong thing
    // to delete-command-select on - the link itself is always file-like regardless of what
    // it points to.
    bool isSymlink(const QString &name) const;

private:
    QString fullPathAt(int row) const;

    std::vector<RemoteEntry> m_entries;
    bool m_hasParent = false;
    QString m_currentPath;
};
