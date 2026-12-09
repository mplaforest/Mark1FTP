#pragma once

#include "CredentialStore.h"

#include <QDialog>
#include <QVector>

class QFormLayout;
class QLineEdit;
class QWidget;

// File > Book Marks - every saved host, stacked, each with an editable Alias field and a
// delete button next to it. Once an alias is assigned, the Quick Connect dropdown (and
// Servers' host selector) show that instead of the full "[FTP] user@host" identifier -
// see SavedLogin::label()/fullIdentifier().
class BookMarksDialog : public QDialog {
    Q_OBJECT
public:
    explicit BookMarksDialog(QWidget *parent = nullptr);

private slots:
    void onSave();

private:
    void addRow(const SavedLogin &login);
    void deleteRow(const SavedLogin &login, QWidget *rowContainer);

    QFormLayout *m_form;
    QVector<SavedLogin> m_logins;
    QVector<QLineEdit *> m_aliasEdits;
};
