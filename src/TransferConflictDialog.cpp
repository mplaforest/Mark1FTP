#include "TransferConflictDialog.h"

#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

TransferConflictDialog::TransferConflictDialog(const QString &fileName, QWidget *parent)
    : QDialog(parent) {
    setWindowTitle("File Already Exists");
    setFixedWidth(420);

    auto *layout = new QVBoxLayout(this);

    auto *heading = new QLabel(
        QString("\"%1\" already exists at the destination. Overwrite it, or skip this file?")
            .arg(fileName),
        this);
    heading->setWordWrap(true);
    layout->addWidget(heading);

    auto addButton = [&](const QString &text, TransferManager::ConflictChoice choice,
                          bool isDefault) {
        auto *button = new QPushButton(text, this);
        button->setDefault(isDefault);
        connect(button, &QPushButton::clicked, this, [this, choice]() {
            m_choice = choice;
            accept();
        });
        layout->addWidget(button);
    };

    addButton("Overwrite", TransferManager::ConflictChoice::Overwrite, true);
    addButton("Skip", TransferManager::ConflictChoice::Skip, false);
    addButton("Overwrite All", TransferManager::ConflictChoice::OverwriteAll, false);
    addButton("Skip All", TransferManager::ConflictChoice::SkipAll, false);
}
