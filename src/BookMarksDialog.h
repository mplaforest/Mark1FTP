#pragma once

#include "CredentialStore.h"

#include <QDialog>
#include <QVector>

class QLineEdit;

// File > Book Marks - every saved host, stacked, each with an editable Alias field next
// to it. Once an alias is assigned, the Quick Connect dropdown (and Configure's host
// selector) show that instead of the full "[FTP] user@host" identifier - see
// SavedLogin::label()/fullIdentifier().
class BookMarksDialog : public QDialog {
    Q_OBJECT
public:
    explicit BookMarksDialog(QWidget *parent = nullptr);

private slots:
    void onSave();

private:
    QVector<SavedLogin> m_logins;
    QVector<QLineEdit *> m_aliasEdits;
};
