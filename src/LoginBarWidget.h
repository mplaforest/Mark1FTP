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
    // password is reinterpreted as the key's passphrase when keyFilePath is non-empty -
    // same dual-purpose convention as ConnectParams/SavedLogin.
    void connectRequested(const QString &host, int port, const QString &username,
                           const QString &password, const QString &keyFilePath, bool remember);
    void disconnectRequested();

private slots:
    void onConnectClicked();
    void onShowPasswordToggled(bool checked);
    void onSavedLoginSelected(int index);
    void onKeyButtonClicked();
    void onClearKeyClicked();
    void onPortChanged(const QString &text);

private:
    void populateSavedLogins();
    void setKeyFilePath(const QString &path);
    void updateKeyControlsEnabled();

    QLabel *m_statusLight;
    QLineEdit *m_hostEdit;
    QLineEdit *m_portEdit;
    QLineEdit *m_usernameEdit;
    QLabel *m_passwordLabel;
    QLineEdit *m_passwordEdit;
    QPushButton *m_eyeButton;
    QPushButton *m_keyButton;
    QLabel *m_keyPathLabel;
    QPushButton *m_clearKeyButton;
    QCheckBox *m_rememberCheckBox;
    QComboBox *m_savedLoginsCombo;
    QPushButton *m_connectButton;
    QLabel *m_errorLabel;

    QVector<SavedLogin> m_savedLogins;
    QString m_keyFilePath;
    bool m_connected = false;
};
