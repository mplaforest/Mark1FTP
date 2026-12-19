#pragma once

#include "TransferManager.h"

#include <QDialog>

// Shown (via TransferManager::conflictPrompt, marshaled onto the GUI thread from whichever
// worker needs an answer) the first time a transfer's destination turns out to already have
// a file by that name. Overwrite/Skip apply to just this one file; Overwrite All/Skip All
// apply to the rest of the current batch too (see TransferManager::ConflictChoice).
class TransferConflictDialog : public QDialog {
    Q_OBJECT
public:
    TransferConflictDialog(const QString &fileName, QWidget *parent = nullptr);

    TransferManager::ConflictChoice result() const { return m_choice; }

private:
    TransferManager::ConflictChoice m_choice = TransferManager::ConflictChoice::Skip;
};
