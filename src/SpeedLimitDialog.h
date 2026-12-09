#pragma once

#include <QDialog>

class QCheckBox;
class QSpinBox;

// File > Transfer > Speed - enable/disable speed limits and set the Download/Upload caps
// (KiB/s). Applied by CurlFtpClient (native libcurl speed options) and Sftp2Client (a
// manual SpeedLimiter, since libssh2 has no native equivalent) the next time a transfer
// starts - no running transfer is interrupted to pick up a change mid-flight.
class SpeedLimitDialog : public QDialog {
    Q_OBJECT
public:
    explicit SpeedLimitDialog(QWidget *parent = nullptr);

private slots:
    void onSave();
    void updateEnabledState();

private:
    QCheckBox *m_enableCheckBox;
    QSpinBox *m_downloadSpin;
    QSpinBox *m_uploadSpin;
};
