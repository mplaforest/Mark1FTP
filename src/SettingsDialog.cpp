#include "SettingsDialog.h"
#include "AppSettings.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Settings");
    setMinimumWidth(380);

    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout();

    m_themeCombo = new QComboBox(this);
    m_themeCombo->addItem("Light");
    m_themeCombo->addItem("Dark");
    m_themeCombo->setCurrentIndex(AppSettings::theme() == AppSettings::Theme::Dark ? 1 : 0);
    form->addRow("Theme:", m_themeCombo);

    QFont currentFont = AppSettings::font();

    m_fontCombo = new QFontComboBox(this);
    m_fontCombo->setCurrentFont(currentFont);
    connect(m_fontCombo, &QFontComboBox::currentFontChanged, this, &SettingsDialog::updatePreview);
    form->addRow("Font:", m_fontCombo);

    m_sizeSpin = new QSpinBox(this);
    m_sizeSpin->setRange(6, 36);
    m_sizeSpin->setValue(currentFont.pointSize() > 0 ? currentFont.pointSize() : 9);
    connect(m_sizeSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            &SettingsDialog::updatePreview);
    form->addRow("Size:", m_sizeSpin);

    layout->addLayout(form);

    m_previewLabel = new QLabel("The quick brown fox jumps over the lazy dog.", this);
    m_previewLabel->setFrameStyle(QFrame::Box);
    m_previewLabel->setMargin(10);
    m_previewLabel->setWordWrap(true);
    layout->addWidget(m_previewLabel);
    updatePreview();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::onSave);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void SettingsDialog::updatePreview() {
    QFont f = m_fontCombo->currentFont();
    f.setPointSize(m_sizeSpin->value());
    m_previewLabel->setFont(f);
}

void SettingsDialog::onSave() {
    AppSettings::setTheme(m_themeCombo->currentIndex() == 1 ? AppSettings::Theme::Dark
                                                             : AppSettings::Theme::Light);
    QFont f = m_fontCombo->currentFont();
    f.setPointSize(m_sizeSpin->value());
    AppSettings::setFont(f);
    AppSettings::applyToApplication();
    accept();
}
