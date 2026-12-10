#include "ConfigureDialog.h"

#include "CurlFtpClient.h"
#include "SessionWidget.h"
#include "Sftp2Client.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace {

QString keysDir() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/keys";
    QDir().mkpath(dir);
    return dir;
}

// Turns pasted key text into a real file on disk so the rest of the app (Sftp2Client,
// SavedLogin::keyFilePath) never needs to know the difference between "browsed to a file"
// and "pasted the text directly" - both end up as an ordinary private-key file path.
QString writePastedKeyToFile(const QString &host, const QString &username, const QString &keyText) {
    QString safeName = (host + '_' + username);
    safeName.replace(QRegularExpression("[^A-Za-z0-9_.-]"), "_");
    QString path = keysDir() + '/' + safeName + ".pem";

    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QString text = keyText;
        if (!text.endsWith('\n'))
            text += '\n';
        file.write(text.toUtf8());
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    }
    return path;
}

} // namespace

ConfigureDialog::ConfigureDialog(SessionWidget *activeSession, QWidget *parent)
    : QDialog(parent), m_activeSession(activeSession) {
    setWindowTitle("Servers");
    setMinimumWidth(420);

    auto *layout = new QVBoxLayout(this);

    m_hostSelector = new QComboBox(this);
    connect(m_hostSelector, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &ConfigureDialog::onHostSelected);
    layout->addWidget(m_hostSelector);

    auto *form = new QFormLayout();
    m_hostEdit = new QLineEdit(this);
    form->addRow("Host:", m_hostEdit);

    m_portEdit = new QLineEdit(this);
    form->addRow("Port:", m_portEdit);

    m_usernameEdit = new QLineEdit(this);
    form->addRow("Username:", m_usernameEdit);

    auto *passwordRow = new QWidget(this);
    auto *passwordRowLayout = new QHBoxLayout(passwordRow);
    passwordRowLayout->setContentsMargins(0, 0, 0, 0);
    m_passwordEdit = new QLineEdit(this);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    passwordRowLayout->addWidget(m_passwordEdit);
    m_passwordEyeButton = new QPushButton(QString::fromUtf8("\xF0\x9F\x91\x81"), this);
    m_passwordEyeButton->setCheckable(true);
    m_passwordEyeButton->setFixedWidth(28);
    connect(m_passwordEyeButton, &QPushButton::toggled, this, &ConfigureDialog::onShowPasswordToggled);
    passwordRowLayout->addWidget(m_passwordEyeButton);
    form->addRow("Password:", passwordRow);

    m_defaultPathEdit = new QLineEdit(this);
    m_defaultPathEdit->setPlaceholderText("Leave blank to start at the server root");
    form->addRow("Default Path:", m_defaultPathEdit);

    layout->addLayout(form);

    m_sshCheckBox = new QCheckBox("Configure SSH", this);
    connect(m_sshCheckBox, &QCheckBox::toggled, this, &ConfigureDialog::updateSshSectionVisibility);
    layout->addWidget(m_sshCheckBox);

    m_sshSection = new QWidget(this);
    auto *sshLayout = new QVBoxLayout(m_sshSection);
    sshLayout->setContentsMargins(16, 4, 0, 4);

    auto *modeRow = new QWidget(m_sshSection);
    auto *modeRowLayout = new QHBoxLayout(modeRow);
    modeRowLayout->setContentsMargins(0, 0, 0, 0);
    m_keyFileRadio = new QRadioButton("Key file", modeRow);
    m_keyFileRadio->setChecked(true);
    m_pasteKeyRadio = new QRadioButton("Paste key text", modeRow);
    connect(m_keyFileRadio, &QRadioButton::toggled, this, &ConfigureDialog::updateKeyModeVisibility);
    modeRowLayout->addWidget(m_keyFileRadio);
    modeRowLayout->addWidget(m_pasteKeyRadio);
    modeRowLayout->addStretch(1);
    sshLayout->addWidget(modeRow);

    auto *keyFileRow = new QWidget(m_sshSection);
    auto *keyFileRowLayout = new QHBoxLayout(keyFileRow);
    keyFileRowLayout->setContentsMargins(0, 0, 0, 0);
    m_keyFilePathEdit = new QLineEdit(keyFileRow);
    keyFileRowLayout->addWidget(m_keyFilePathEdit);
    m_browseKeyButton = new QPushButton("Browse...", keyFileRow);
    connect(m_browseKeyButton, &QPushButton::clicked, this, &ConfigureDialog::onBrowseKeyFile);
    keyFileRowLayout->addWidget(m_browseKeyButton);
    sshLayout->addWidget(keyFileRow);

    m_pasteKeyEdit = new QPlainTextEdit(m_sshSection);
    m_pasteKeyEdit->setPlaceholderText("-----BEGIN OPENSSH PRIVATE KEY-----\n...");
    m_pasteKeyEdit->setFixedHeight(100);
    sshLayout->addWidget(m_pasteKeyEdit);

    auto *passphraseForm = new QFormLayout();
    auto *passphraseRow = new QWidget(m_sshSection);
    auto *passphraseRowLayout = new QHBoxLayout(passphraseRow);
    passphraseRowLayout->setContentsMargins(0, 0, 0, 0);
    m_passphraseEdit = new QLineEdit(passphraseRow);
    m_passphraseEdit->setEchoMode(QLineEdit::Password);
    m_passphraseEdit->setPlaceholderText("Leave blank if the key has no passphrase");
    passphraseRowLayout->addWidget(m_passphraseEdit);
    m_passphraseEyeButton = new QPushButton(QString::fromUtf8("\xF0\x9F\x91\x81"), passphraseRow);
    m_passphraseEyeButton->setCheckable(true);
    m_passphraseEyeButton->setFixedWidth(28);
    connect(m_passphraseEyeButton, &QPushButton::toggled, this,
            &ConfigureDialog::onShowPassphraseToggled);
    passphraseRowLayout->addWidget(m_passphraseEyeButton);
    passphraseForm->addRow("Passphrase:", passphraseRow);
    sshLayout->addLayout(passphraseForm);

    layout->addWidget(m_sshSection);

    m_pathErrorLabel = new QLabel(this);
    m_pathErrorLabel->setStyleSheet("color: red;");
    m_pathErrorLabel->setWordWrap(true);
    m_pathErrorLabel->hide();
    layout->addWidget(m_pathErrorLabel);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ConfigureDialog::onSave);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    populateHostSelector();
    updateSshSectionVisibility();
    updateKeyModeVisibility();
}

void ConfigureDialog::populateHostSelector() {
    m_savedLogins = CredentialStore::load();
    m_hostSelector->blockSignals(true);
    m_hostSelector->clear();
    m_hostSelector->addItem("New...");
    for (const SavedLogin &login : m_savedLogins)
        m_hostSelector->addItem(login.label());
    m_hostSelector->blockSignals(false);

    onHostSelected(0);
}

void ConfigureDialog::onHostSelected(int index) {
    m_pathErrorLabel->hide();
    if (index <= 0 || index - 1 >= m_savedLogins.size()) {
        clearFields();
        return;
    }
    loadLogin(m_savedLogins[index - 1]);
}

void ConfigureDialog::clearFields() {
    m_hostEdit->clear();
    m_portEdit->setText("21");
    m_usernameEdit->clear();
    m_passwordEdit->clear();
    m_passwordEyeButton->setChecked(false);
    m_defaultPathEdit->clear();
    m_currentAlias.clear();

    m_sshCheckBox->setChecked(false);
    m_keyFileRadio->setChecked(true);
    m_keyFilePathEdit->clear();
    m_pasteKeyEdit->clear();
    m_passphraseEdit->clear();
    m_passphraseEyeButton->setChecked(false);
}

void ConfigureDialog::loadLogin(const SavedLogin &login) {
    m_hostEdit->setText(login.host);
    m_portEdit->setText(QString::number(login.port));
    m_usernameEdit->setText(login.username);
    m_passwordEdit->setText(login.password);
    m_passwordEyeButton->setChecked(false);
    m_currentAlias = login.alias;

    // If this same site is live and connected in the tab that had focus when Servers was
    // opened, pre-fill with wherever it's actually browsing right now rather than the
    // previously-saved value - lets the user just hit Save to bookmark their current
    // location instead of having to type the path out.
    QString defaultPath = login.defaultPath;
    if (m_activeSession && m_activeSession->isConnected() &&
        m_activeSession->connectedProtocol() == login.protocol &&
        m_activeSession->connectedHost() == login.host &&
        m_activeSession->connectedPort() == login.port &&
        m_activeSession->connectedUsername() == login.username) {
        defaultPath = m_activeSession->currentRemotePath();
    }
    m_defaultPathEdit->setText(defaultPath);

    bool usesKey = login.authMethod == AuthMethod::PublicKey;
    m_sshCheckBox->setChecked(usesKey);
    m_keyFileRadio->setChecked(true); // a saved login only ever stores a file path
    m_keyFilePathEdit->setText(usesKey ? login.keyFilePath : QString());
    m_pasteKeyEdit->clear();
    m_passphraseEdit->setText(usesKey ? login.password : QString());
    m_passphraseEyeButton->setChecked(false);
}

void ConfigureDialog::updateSshSectionVisibility() {
    m_sshSection->setVisible(m_sshCheckBox->isChecked());
}

void ConfigureDialog::updateKeyModeVisibility() {
    m_keyFilePathEdit->parentWidget()->setVisible(m_keyFileRadio->isChecked());
    m_pasteKeyEdit->setVisible(!m_keyFileRadio->isChecked());
}

void ConfigureDialog::onShowPasswordToggled(bool checked) {
    m_passwordEdit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
}

void ConfigureDialog::onShowPassphraseToggled(bool checked) {
    m_passphraseEdit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
}

void ConfigureDialog::onBrowseKeyFile() {
    QString path = QFileDialog::getOpenFileName(this, "Select SSH Private Key");
    if (!path.isEmpty())
        m_keyFilePathEdit->setText(path);
}

void ConfigureDialog::onSave() {
    m_pathErrorLabel->hide();
    QString host = m_hostEdit->text().trimmed();
    int port = m_portEdit->text().toInt();
    if (host.isEmpty() || port <= 0 || port > 65535) {
        QMessageBox::warning(this, "Configure", "Enter a valid host and port.");
        return;
    }

    SavedLogin login;
    login.host = host;
    login.port = port;
    login.protocol = port == 22 ? RemoteProtocol::Sftp : RemoteProtocol::Ftp;
    login.username = m_usernameEdit->text().trimmed();
    login.defaultPath = m_defaultPathEdit->text().trimmed();
    login.alias = m_currentAlias;

    if (m_sshCheckBox->isChecked()) {
        login.authMethod = AuthMethod::PublicKey;
        if (m_keyFileRadio->isChecked()) {
            login.keyFilePath = m_keyFilePathEdit->text().trimmed();
        } else {
            QString pasted = m_pasteKeyEdit->toPlainText().trimmed();
            if (pasted.isEmpty()) {
                QMessageBox::warning(this, "Configure", "Paste the private key text, or switch to Key file.");
                return;
            }
            login.keyFilePath = writePastedKeyToFile(host, login.username, pasted);
        }
        if (login.keyFilePath.isEmpty()) {
            QMessageBox::warning(this, "Configure", "Choose a private key file.");
            return;
        }
        // Passphrase doubles as `password` for key auth, same convention as
        // ConnectParams/SavedLogin elsewhere - optional, ignored entirely by libssh2 if
        // the key does not actually need one.
        login.password = m_passphraseEdit->text();
    } else {
        login.authMethod = AuthMethod::Password;
        login.password = m_passwordEdit->text();
    }

    // Default Path is only worth checking if one was actually entered - an empty path
    // just means "start at the server root", which is always valid. Validated by actually
    // connecting and listing it, since there's no way to know a remote directory exists
    // without asking the real server. No trust callback is passed for an untrusted FTPS
    // certificate - this connection only ever checks a path and is torn right back down,
    // never used for anything else, so it silently proceeds in plain FTP rather than
    // popping a certificate prompt as a side effect of clicking Save.
    if (!login.defaultPath.isEmpty()) {
        std::unique_ptr<IRemoteClient> client = login.protocol == RemoteProtocol::Sftp
                                                     ? std::unique_ptr<IRemoteClient>(new Sftp2Client())
                                                     : std::unique_ptr<IRemoteClient>(new CurlFtpClient());
        ConnectParams params;
        params.host = login.host;
        params.port = login.port;
        params.username = login.username;
        params.password = login.password;
        params.privateKeyPath = login.keyFilePath;

        QApplication::setOverrideCursor(Qt::WaitCursor);
        QString error;
        bool connected = client->connectTo(params, error);
        std::vector<RemoteEntry> entries;
        bool pathOk = connected && client->listDirectory(login.defaultPath, entries, error);
        if (connected)
            client->disconnectFrom();
        QApplication::restoreOverrideCursor();

        if (!connected) {
            showPathError("Could not connect to verify the default path: " + error);
            return;
        }
        if (!pathOk) {
            showPathError("Invalid directory: " + login.defaultPath);
            return;
        }
    }

    CredentialStore::saveOrUpdate(login);
    accept();
}

void ConfigureDialog::showPathError(const QString &message) {
    m_pathErrorLabel->setText(message);
    m_pathErrorLabel->show();
}
