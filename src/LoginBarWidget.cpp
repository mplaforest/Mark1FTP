#include "LoginBarWidget.h"

#include <QComboBox>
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

    m_padlockLabel = new QLabel(this);
    m_padlockLabel->setTextFormat(Qt::RichText);
    m_padlockLabel->setAlignment(Qt::AlignCenter);
    m_padlockLabel->hide();
    row->addWidget(m_padlockLabel);

    row->addWidget(new QLabel("Host:", this));
    m_hostEdit = new QLineEdit(this);
    m_hostEdit->setFixedWidth(160);
    row->addWidget(m_hostEdit);

    row->addWidget(new QLabel("Port:", this));
    m_portEdit = new QLineEdit("21", this);
    m_portEdit->setValidator(new QIntValidator(1, 65535, this));
    m_portEdit->setFixedWidth(50);
    row->addWidget(m_portEdit);

    row->addWidget(new QLabel("Username:", this));
    m_usernameEdit = new QLineEdit(this);
    m_usernameEdit->setFixedWidth(110);
    row->addWidget(m_usernameEdit);

    row->addWidget(new QLabel("Password:", this));
    m_passwordEdit = new QLineEdit(this);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setFixedWidth(110);
    row->addWidget(m_passwordEdit);

    m_eyeButton = new QPushButton(QString::fromUtf8("\xF0\x9F\x91\x81"), this); // eye emoji
    m_eyeButton->setCheckable(true);
    m_eyeButton->setFixedWidth(28);
    connect(m_eyeButton, &QPushButton::toggled, this, &LoginBarWidget::onShowPasswordToggled);
    row->addWidget(m_eyeButton);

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
    // No inline key picker in this bar anymore - key management/assignment will live in
    // the Configure dialog. A saved login that already uses key auth still carries its
    // key through to Connect, just not via anything visible here.
    m_keyFilePath = login.authMethod == AuthMethod::PublicKey ? login.keyFilePath : QString();
}

void LoginBarWidget::onShowPasswordToggled(bool checked) {
    m_passwordEdit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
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
                           m_keyFilePath);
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

void LoginBarWidget::setSecure(bool secure, RemoteProtocol protocol) {
    if (!secure) {
        m_padlockLabel->hide();
        return;
    }

    if (protocol == RemoteProtocol::Sftp) {
        // Key emoji with a small "SSH" caption underneath, so SFTP (SSH's own transport
        // encryption) reads as visually distinct from an FTPS padlock rather than reusing
        // the same icon for two different protocols' security.
        m_padlockLabel->setText(QString::fromUtf8("\xF0\x9F\x94\x91<br><span style='font-size:7pt;'>SSH</span>"));
        m_padlockLabel->setToolTip("Connection is encrypted (SFTP/SSH)");
    } else {
        m_padlockLabel->setText(QString::fromUtf8("\xF0\x9F\x94\x92")); // lock emoji
        m_padlockLabel->setToolTip("Connection is encrypted (FTPS)");
    }
    m_padlockLabel->show();
}

void LoginBarWidget::showError(const QString &message) {
    m_errorLabel->setText(message);
    m_errorLabel->show();
}
