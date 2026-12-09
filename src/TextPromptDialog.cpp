#include "TextPromptDialog.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>

TextPromptDialog::TextPromptDialog(const QString &title, const QString &label,
                                    const QString &initialText, QWidget *parent)
    : QDialog(parent) {
    setWindowTitle(title);
    setFixedWidth(360);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel(label, this));

    m_edit = new QLineEdit(initialText, this);
    m_edit->selectAll();
    layout->addWidget(m_edit);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    m_edit->setFocus();
}

QString TextPromptDialog::value() const {
    return m_edit->text().trimmed();
}
