#include "BookMarksDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

BookMarksDialog::BookMarksDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Book Marks");
    setMinimumWidth(420);

    auto *layout = new QVBoxLayout(this);

    m_logins = CredentialStore::load();

    auto *scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    auto *inner = new QWidget(scrollArea);
    m_form = new QFormLayout(inner);

    if (m_logins.isEmpty())
        m_form->addRow(new QLabel("No saved hosts yet - connect to one to add it here.", inner));
    else
        for (const SavedLogin &login : m_logins)
            addRow(login);

    scrollArea->setWidget(inner);
    layout->addWidget(scrollArea);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &BookMarksDialog::onSave);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void BookMarksDialog::addRow(const SavedLogin &login) {
    auto *rowContainer = new QWidget(m_form->parentWidget());
    auto *rowLayout = new QHBoxLayout(rowContainer);
    rowLayout->setContentsMargins(0, 0, 0, 0);

    auto *aliasEdit = new QLineEdit(login.alias, rowContainer);
    aliasEdit->setPlaceholderText("(no alias)");
    rowLayout->addWidget(aliasEdit);

    auto *deleteButton = new QPushButton(QString::fromUtf8("\xF0\x9F\x97\x91"), rowContainer); // trash can emoji
    deleteButton->setToolTip("Delete this Book Mark");
    deleteButton->setFixedWidth(28);
    connect(deleteButton, &QPushButton::clicked, this,
            [this, login, rowContainer]() { deleteRow(login, rowContainer); });
    rowLayout->addWidget(deleteButton);

    m_form->addRow(login.fullIdentifier(), rowContainer);
    m_aliasEdits.push_back(aliasEdit);
}

void BookMarksDialog::deleteRow(const SavedLogin &login, QWidget *rowContainer) {
    auto reply = QMessageBox::question(this, "Delete Book Mark",
                                        "Delete the Book Mark for \"" + login.fullIdentifier() + "\"?",
                                        QMessageBox::Yes | QMessageBox::No);
    if (reply != QMessageBox::Yes)
        return;

    for (int i = 0; i < m_logins.size(); ++i) {
        if (m_logins[i].protocol == login.protocol && m_logins[i].host == login.host &&
            m_logins[i].port == login.port && m_logins[i].username == login.username) {
            m_logins.remove(i);
            m_aliasEdits.remove(i);
            break;
        }
    }

    CredentialStore::remove(login.protocol, login.host, login.port, login.username);

    // Deferred rather than calling removeRow() right here - rowContainer is the delete
    // button's own parent, and removeRow() deletes it immediately; doing that while still
    // inside the button's own clicked handler (still unwinding up the call stack from
    // this very click) is the kind of self-destruction Qt mostly tolerates but does not
    // actually guarantee - queuing it to run after the signal finishes emitting is the
    // safe version of the same effect.
    QMetaObject::invokeMethod(
        this, [this, rowContainer]() { m_form->removeRow(rowContainer); }, Qt::QueuedConnection);
}

void BookMarksDialog::onSave() {
    for (int i = 0; i < m_logins.size(); ++i) {
        const SavedLogin &login = m_logins[i];
        QString alias = m_aliasEdits[i]->text().trimmed();
        if (alias != login.alias)
            CredentialStore::updateAlias(login.protocol, login.host, login.port, login.username, alias);
    }
    accept();
}
