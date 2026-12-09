#pragma once

#include <QDialog>

class QComboBox;
class QFontComboBox;
class QLabel;
class QSpinBox;

// File > Settings - theme (Light/Dark, for people who do or don't like a bright
// application) and the application's font family/size, with a live preview. Applied
// immediately on Save (AppSettings::applyToApplication()) and persisted so it survives
// restarts.
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget *parent = nullptr);

private slots:
    void onSave();
    void updatePreview();

private:
    QComboBox *m_themeCombo;
    QFontComboBox *m_fontCombo;
    QSpinBox *m_sizeSpin;
    QLabel *m_previewLabel;
};
