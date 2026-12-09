#pragma once

#include "CredentialStore.h"

#include <QWidget>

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
    // Shows/hides the security indicator between the status light and "Host:" - a
    // padlock for FTPS with a trusted certificate, a key+"SSH" for SFTP (always
    // encrypted), hidden for plain FTP or while disconnected.
    void setSecure(bool secure, RemoteProtocol protocol);
    void showError(const QString &message);
    // Re-reads CredentialStore into the Quick Connect dropdown - called after Configure
    // adds/edits a saved site, so it shows up without needing to restart the app.
    void populateSavedLogins();

signals:
    // password is reinterpreted as the key's passphrase when keyFilePath is non-empty -
    // same dual-purpose convention as ConnectParams/SavedLogin. Every connection is now
    // auto-saved as a Book Mark if it's new (no more "Save" checkbox - MainWindow decides
    // this by checking CredentialStore itself, not anything this bar tracks).
    void connectRequested(const QString &host, int port, const QString &username,
                           const QString &password, const QString &keyFilePath);
    void disconnectRequested();

private slots:
    void onConnectClicked();
    void onShowPasswordToggled(bool checked);
    void onSavedLoginSelected(int index);

private:
    QLabel *m_statusLight;
    QLabel *m_padlockLabel;
    QLineEdit *m_hostEdit;
    QLineEdit *m_portEdit;
    QLineEdit *m_usernameEdit;
    QLineEdit *m_passwordEdit;
    QPushButton *m_eyeButton;
    QComboBox *m_savedLoginsCombo;
    QPushButton *m_connectButton;
    QLabel *m_errorLabel;

    QVector<SavedLogin> m_savedLogins;
    // Not exposed as its own control in this bar - set only when a saved login that uses
    // key auth is picked from the dropdown (see onSavedLoginSelected). Choosing/managing
    // keys will live in the upcoming Configure dialog, not here.
    QString m_keyFilePath;
    bool m_connected = false;
};
