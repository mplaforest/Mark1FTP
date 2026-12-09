#pragma once

#include "CredentialStore.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

// Connection bar - Host/Port/Username/Password(+eye+Save)/saved-logins dropdown/Connect,
// all on one row, mirroring ExifBatchEditor's v4.0.5 FTP login bar layout. Protocol is
// inferred from the port (22 = SFTP, anything else = FTP), same as the C# app - no
// separate protocol picker.
class LoginBarWidget : public QWidget {
    Q_OBJECT
public:
    explicit LoginBarWidget(QWidget *parent = nullptr);

public slots:
    void setConnected(bool connected);
    void showError(const QString &message);

signals:
    void connectRequested(const QString &host, int port, const QString &username,
                           const QString &password, bool remember);
    void disconnectRequested();

private slots:
    void onConnectClicked();
    void onShowPasswordToggled(bool checked);
    void onSavedLoginSelected(int index);

private:
    void populateSavedLogins();

    QLabel *m_statusLight;
    QLineEdit *m_hostEdit;
    QLineEdit *m_portEdit;
    QLineEdit *m_usernameEdit;
    QLineEdit *m_passwordEdit;
    QPushButton *m_eyeButton;
    QCheckBox *m_rememberCheckBox;
    QComboBox *m_savedLoginsCombo;
    QPushButton *m_connectButton;
    QLabel *m_errorLabel;

    QVector<SavedLogin> m_savedLogins;
    bool m_connected = false;
};
