#include "BookMarksDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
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
    auto *form = new QFormLayout(inner);

    if (m_logins.isEmpty()) {
        form->addRow(new QLabel("No saved hosts yet - connect and check Save to add one.", inner));
    } else {
        for (const SavedLogin &login : m_logins) {
            auto *aliasEdit = new QLineEdit(login.alias, inner);
            aliasEdit->setPlaceholderText("(no alias)");
            form->addRow(login.fullIdentifier(), aliasEdit);
            m_aliasEdits.push_back(aliasEdit);
        }
    }

    scrollArea->setWidget(inner);
    layout->addWidget(scrollArea);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &BookMarksDialog::onSave);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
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
