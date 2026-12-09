#include "SpeedLimitDialog.h"
#include "AppSettings.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QVBoxLayout>

SpeedLimitDialog::SpeedLimitDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Speed");
    setMinimumWidth(320);

    auto *layout = new QVBoxLayout(this);

    m_enableCheckBox = new QCheckBox("Enable speed limits", this);
    m_enableCheckBox->setChecked(AppSettings::speedLimitEnabled());
    connect(m_enableCheckBox, &QCheckBox::toggled, this, &SpeedLimitDialog::updateEnabledState);
    layout->addWidget(m_enableCheckBox);

    auto *form = new QFormLayout();
    m_downloadSpin = new QSpinBox(this);
    m_downloadSpin->setRange(0, 1000000);
    m_downloadSpin->setSuffix(" KiB/s");
    m_downloadSpin->setSpecialValueText("Unlimited");
    m_downloadSpin->setValue(AppSettings::downloadLimitKiBs());
    form->addRow("Download Limit:", m_downloadSpin);

    m_uploadSpin = new QSpinBox(this);
    m_uploadSpin->setRange(0, 1000000);
    m_uploadSpin->setSuffix(" KiB/s");
    m_uploadSpin->setSpecialValueText("Unlimited");
    m_uploadSpin->setValue(AppSettings::uploadLimitKiBs());
    form->addRow("Upload Limit:", m_uploadSpin);

    layout->addLayout(form);
    updateEnabledState();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SpeedLimitDialog::onSave);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void SpeedLimitDialog::updateEnabledState() {
    bool enabled = m_enableCheckBox->isChecked();
    m_downloadSpin->setEnabled(enabled);
    m_uploadSpin->setEnabled(enabled);
}

void SpeedLimitDialog::onSave() {
    AppSettings::setSpeedLimitEnabled(m_enableCheckBox->isChecked());
    AppSettings::setDownloadLimitKiBs(m_downloadSpin->value());
    AppSettings::setUploadLimitKiBs(m_uploadSpin->value());
    accept();
}
