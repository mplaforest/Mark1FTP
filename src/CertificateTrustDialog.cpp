#include "CertificateTrustDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

CertificateTrustDialog::CertificateTrustDialog(const QString &host, const CertificateInfo &cert,
                                                QWidget *parent)
    : QDialog(parent) {
    setWindowTitle("Untrusted Certificate");
    setFixedWidth(440);

    auto *layout = new QVBoxLayout(this);

    auto *heading = new QLabel(
        QString("\"%1\" is offering a secure (FTPS) connection with a certificate that "
                "hasn't been accepted before:")
            .arg(host),
        this);
    heading->setWordWrap(true);
    layout->addWidget(heading);

    auto *form = new QFormLayout();
    auto addRow = [&](const QString &label, const QString &value) {
        auto *valueLabel = new QLabel(value.isEmpty() ? "(not provided)" : value, this);
        valueLabel->setWordWrap(true);
        valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(label, valueLabel);
    };
    addRow("Subject:", cert.subject);
    addRow("Issuer:", cert.issuer);
    addRow("Valid from:", cert.validFrom);
    addRow("Valid to:", cert.validTo);
    addRow("Fingerprint:", cert.fingerprint);
    layout->addLayout(form);

    auto *note = new QLabel(
        "Accept to continue over this encrypted connection and remember this certificate "
        "for next time. Deny to fall back to a plain, unencrypted FTP connection instead.",
        this);
    note->setWordWrap(true);
    note->setStyleSheet("color: gray;");
    layout->addWidget(note);

    auto *buttons = new QDialogButtonBox(this);
    QPushButton *acceptButton = buttons->addButton("Accept", QDialogButtonBox::AcceptRole);
    buttons->addButton("Deny", QDialogButtonBox::RejectRole);
    acceptButton->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}
