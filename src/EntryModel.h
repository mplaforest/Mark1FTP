#pragma once

#include <QAbstractTableModel>

// Common surface DirectoryBrowserWidget needs from either LocalEntryModel or
// RemoteEntryModel, so one browser widget implementation can drive either without caring
// which. No Q_OBJECT here (no signals/slots of its own) - just an abstract extension of
// QAbstractTableModel.
class EntryModel : public QAbstractTableModel {
public:
    using QAbstractTableModel::QAbstractTableModel;

    virtual bool isDirectoryAt(int row) const = 0;
    virtual QString nameAt(int row) const = 0;
    // True only for the synthetic ".." parent-directory row (not a real entry - can't be
    // renamed/deleted, and "size/type/modified" columns should stay blank for it).
    virtual bool isParentEntryAt(int row) const { return false; }
};
