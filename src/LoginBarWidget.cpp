#include "LoginBarWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

LoginBarWidget::LoginBarWidget(QWidget *parent) : QWidget(parent) {
    auto *outer = new QVBoxLayout(this);
    auto *row = new QHBoxLayout();

    m_statusLight = new QLabel(this);
    m_statusLight->setFixedSize(14, 14);
    m_statusLight->setStyleSheet("background-color: red; border-radius: 7px;");
    row->addWidget(m_statusLight);

    row->addWidget(new QLabel("Host:", this));
    m_hostEdit = new QLineEdit(this);
    m_hostEdit->setFixedWidth(160);
    row->addWidget(m_hostEdit);

    row->addWidget(new QLabel("Port:", this));
    m_portEdit = new QLineEdit("21", this);
    m_portEdit->setValidator(new QIntValidator(1, 65535, this));
    m_portEdit->setFixedWidth(50);
    connect(m_portEdit, &QLineEdit::textChanged, this, &LoginBarWidget::onPortChanged);
    row->addWidget(m_portEdit);

    row->addWidget(new QLabel("Username:", this));
    m_usernameEdit = new QLineEdit(this);
    m_usernameEdit->setFixedWidth(110);
    row->addWidget(m_usernameEdit);

    m_passwordLabel = new QLabel("Password:", this);
    row->addWidget(m_passwordLabel);
    m_passwordEdit = new QLineEdit(this);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setFixedWidth(110);
    row->addWidget(m_passwordEdit);

    m_eyeButton = new QPushButton(QString::fromUtf8("\xF0\x9F\x91\x81"), this); // eye emoji
    m_eyeButton->setCheckable(true);
    m_eyeButton->setFixedWidth(28);
    connect(m_eyeButton, &QPushButton::toggled, this, &LoginBarWidget::onShowPasswordToggled);
    row->addWidget(m_eyeButton);

    // SSH key auth (SFTP only) - "Key..." picks a private key file, the small label shows
    // its name (or "(password)" when none is set), and the X clears it back to password
    // auth. Enabled/disabled per the current port (see updateKeyControlsEnabled) rather
    // than hidden, so the row doesn't reflow every time the user edits the port field.
    m_keyButton = new QPushButton("Key...", this);
    m_keyButton->setToolTip("Use an SSH private key instead of a password (SFTP only)");
    connect(m_keyButton, &QPushButton::clicked, this, &LoginBarWidget::onKeyButtonClicked);
    row->addWidget(m_keyButton);

    m_keyPathLabel = new QLabel("(password)", this);
    m_keyPathLabel->setFixedWidth(90);
    m_keyPathLabel->setStyleSheet("color: gray;");
    row->addWidget(m_keyPathLabel);

    m_clearKeyButton = new QPushButton(QString::fromUtf8("\xC3\x97"), this); // multiplication sign, "x"
    m_clearKeyButton->setToolTip("Clear key - use password authentication");
    m_clearKeyButton->setFixedWidth(24);
    connect(m_clearKeyButton, &QPushButton::clicked, this, &LoginBarWidget::onClearKeyClicked);
    row->addWidget(m_clearKeyButton);

    m_rememberCheckBox = new QCheckBox("Save", this);
    m_rememberCheckBox->setChecked(true);
    row->addWidget(m_rememberCheckBox);

    m_savedLoginsCombo = new QComboBox(this);
    m_savedLoginsCombo->setToolTip("Quick Connect - servers you've successfully connected to before");
    m_savedLoginsCombo->setFixedWidth(170);
    connect(m_savedLoginsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &LoginBarWidget::onSavedLoginSelected);
    row->addWidget(m_savedLoginsCombo);

    row->addStretch(1);

    m_connectButton = new QPushButton("Connect", this);
    connect(m_connectButton, &QPushButton::clicked, this, &LoginBarWidget::onConnectClicked);
    row->addWidget(m_connectButton);

    outer->addLayout(row);

    m_errorLabel = new QLabel(this);
    m_errorLabel->setStyleSheet("color: darkred;");
    m_errorLabel->setWordWrap(true);
    m_errorLabel->hide();
    outer->addWidget(m_errorLabel);

    populateSavedLogins();
    updateKeyControlsEnabled();
}

void LoginBarWidget::populateSavedLogins() {
    m_savedLogins = CredentialStore::load();
    m_savedLoginsCombo->blockSignals(true);
    m_savedLoginsCombo->clear();
    for (const SavedLogin &login : m_savedLogins)
        m_savedLoginsCombo->addItem(login.label());
    m_savedLoginsCombo->blockSignals(false);

    if (!m_savedLogins.isEmpty())
        onSavedLoginSelected(0);
}

void LoginBarWidget::onSavedLoginSelected(int index) {
    if (index < 0 || index >= m_savedLogins.size())
        return;
    const SavedLogin &login = m_savedLogins[index];
    m_hostEdit->setText(login.host);
    m_portEdit->setText(QString::number(login.port));
    m_usernameEdit->setText(login.username);
    m_passwordEdit->setText(login.password);
    setKeyFilePath(login.authMethod == AuthMethod::PublicKey ? login.keyFilePath : QString());
}

void LoginBarWidget::onShowPasswordToggled(bool checked) {
    m_passwordEdit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
}

void LoginBarWidget::onPortChanged(const QString &) {
    updateKeyControlsEnabled();
}

void LoginBarWidget::onKeyButtonClicked() {
    QString path = QFileDialog::getOpenFileName(this, "Select SSH Private Key");
    if (!path.isEmpty())
        setKeyFilePath(path);
}

void LoginBarWidget::onClearKeyClicked() {
    setKeyFilePath(QString());
}

void LoginBarWidget::setKeyFilePath(const QString &path) {
    m_keyFilePath = path;
    m_keyPathLabel->setText(path.isEmpty() ? "(password)" : QFileInfo(path).fileName());
    m_keyPathLabel->setToolTip(path);
    m_clearKeyButton->setEnabled(!path.isEmpty());
    // Password field doubles as the key's passphrase once a key is selected - relabeled
    // so that dual purpose isn't confusing (same convention as ConnectParams/SavedLogin).
    m_passwordLabel->setText(path.isEmpty() ? "Password:" : "Passphrase:");
}

void LoginBarWidget::updateKeyControlsEnabled() {
    bool isSftp = m_portEdit->text().toInt() == 22;
    m_keyButton->setEnabled(isSftp);
    m_clearKeyButton->setEnabled(isSftp && !m_keyFilePath.isEmpty());
    if (!isSftp) {
        // FTP/FTPS has no key auth at all - silently carrying a leftover key selection
        // from a previous SFTP site into an FTP connect attempt would be a confusing way
        // to fail, so clear it outright rather than just graying out the controls.
        setKeyFilePath(QString());
    }
}

void LoginBarWidget::onConnectClicked() {
    if (m_connected) {
        emit disconnectRequested();
        return;
    }

    m_errorLabel->hide();
    QString host = m_hostEdit->text().trimmed();
    int port = m_portEdit->text().toInt();
    if (host.isEmpty() || port <= 0) {
        showError("Enter a host and port.");
        return;
    }
    emit connectRequested(host, port, m_usernameEdit->text().trimmed(), m_passwordEdit->text(),
                           m_keyFilePath, m_rememberCheckBox->isChecked());
}

void LoginBarWidget::setConnected(bool connected) {
    m_connected = connected;
    m_statusLight->setStyleSheet(QString("background-color: %1; border-radius: 7px;")
                                      .arg(connected ? "limegreen" : "red"));
    m_connectButton->setText(connected ? "Disconnect" : "Connect");
    if (connected)
        m_errorLabel->hide();
    if (!connected)
        populateSavedLogins(); // pick up anything just saved by this connection
}

void LoginBarWidget::showError(const QString &message) {
    m_errorLabel->setText(message);
    m_errorLabel->show();
}
