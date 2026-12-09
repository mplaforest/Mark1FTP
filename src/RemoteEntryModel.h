#pragma once

#include "EntryModel.h"
#include "RemoteClient.h"

#include <vector>

// Columns mirror ExifBatchEditor's remote GridView: Icon / Name / Size / Type / Modified /
// Permissions. The folder icon is drawn solid (see FolderIcon.h), not a font glyph.
class RemoteEntryModel : public EntryModel {
public:
    explicit RemoteEntryModel(QObject *parent = nullptr);

    // hasParent=true inserts a synthetic ".." row at the top (hidden at the remote root).
    void setEntries(const std::vector<RemoteEntry> &entries, bool hasParent);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    bool isDirectoryAt(int row) const override;
    QString nameAt(int row) const override;
    bool isParentEntryAt(int row) const override;

private:
    std::vector<RemoteEntry> m_entries;
    bool m_hasParent = false;
};
