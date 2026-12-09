#pragma once

#include "EntryModel.h"

#include <QFileInfoList>

// Local filesystem equivalent of RemoteEntryModel - same column layout (minus
// Permissions, which isn't meaningful for a generic local browser) so the two panes look
// and behave consistently.
class LocalEntryModel : public EntryModel {
public:
    explicit LocalEntryModel(QObject *parent = nullptr);

    void setEntries(const QFileInfoList &entries, bool hasParent);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    bool isDirectoryAt(int row) const override;
    QString nameAt(int row) const override;
    bool isParentEntryAt(int row) const override;
    QString absolutePathAt(int row) const;

    // Drag source support (local pane drags real file paths onto the remote pane to
    // upload - see DirectoryBrowserWidget::acceptsFileDrops).
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;

private:
    QFileInfoList m_entries;
    bool m_hasParent = false;
};
