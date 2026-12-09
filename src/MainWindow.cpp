#include "MainWindow.h"

#include "AppSettings.h"
#include "BookMarksDialog.h"
#include "CertificateTrustDialog.h"
#include "ConfigureDialog.h"
#include "ConnectionLogStore.h"
#include "CredentialStore.h"
#include "CurlFtpClient.h"
#include "LocalBrowserWidget.h"
#include "LoginBarWidget.h"
#include "LogsDialog.h"
#include "RemoteBrowserWidget.h"
#include "SettingsDialog.h"
#include "Sftp2Client.h"
#include "SpeedLimitDialog.h"
#include "TransferManager.h"

#include <QActionGroup>
#include <QDateTime>
#include <QHeaderView>
#include <QMenu>
#include <QMenuBar>
#include <QProgressBar>
#include <QSplitter>
#include <QStatusBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("Mark 1 FTP v1.0.0");
    resize(1400, 900);

    // QMainWindow always renders its menu bar above the central widget (the login bar
    // lives inside that), so this satisfies "a menu bar above the connection bar" with no
    // extra layout work needed. About is still just a placeholder.
    QMenu *fileMenu = menuBar()->addMenu("File");
    QAction *serversAction = fileMenu->addAction("Servers");
    connect(serversAction, &QAction::triggered, this, [this]() {
        ConfigureDialog dialog(this);
        if (dialog.exec() == QDialog::Accepted)
            m_loginBar->populateSavedLogins();
    });
    QAction *bookMarksAction = fileMenu->addAction("Book Marks");
    connect(bookMarksAction, &QAction::triggered, this, [this]() {
        BookMarksDialog dialog(this);
        if (dialog.exec() == QDialog::Accepted)
            m_loginBar->populateSavedLogins();
    });
    QAction *settingsAction = fileMenu->addAction("Settings");
    connect(settingsAction, &QAction::triggered, this,
            [this]() { SettingsDialog(this).exec(); });

    QMenu *transferMenu = menuBar()->addMenu("Transfer");

    QMenu *transferTypeMenu = transferMenu->addMenu("Transfer Type");
    auto *transferTypeGroup = new QActionGroup(this);
    transferTypeGroup->setExclusive(true);
    struct { const char *label; AppSettings::TransferType type; } transferTypes[] = {
        {"Auto", AppSettings::TransferType::Auto},
        {"ASCII", AppSettings::TransferType::Ascii},
        {"Binary", AppSettings::TransferType::Binary},
    };
    for (const auto &entry : transferTypes) {
        QAction *action = transferTypeMenu->addAction(entry.label);
        action->setCheckable(true);
        action->setChecked(AppSettings::transferType() == entry.type);
        transferTypeGroup->addAction(action);
        connect(action, &QAction::triggered, this,
                [type = entry.type]() { AppSettings::setTransferType(type); });
    }

    QMenu *concurrentMenu = transferMenu->addMenu("Concurrent Transfers");
    auto *concurrentGroup = new QActionGroup(this);
    concurrentGroup->setExclusive(true);
    for (int i = 1; i <= 5; ++i) {
        QAction *action = concurrentMenu->addAction(QString::number(i));
        action->setCheckable(true);
        action->setChecked(AppSettings::concurrentTransfers() == i);
        concurrentGroup->addAction(action);
        connect(action, &QAction::triggered, this,
                [i]() { AppSettings::setConcurrentTransfers(i); });
    }

    QAction *speedAction = transferMenu->addAction("Speed...");
    connect(speedAction, &QAction::triggered, this, [this]() { SpeedLimitDialog(this).exec(); });

    transferMenu->addSeparator();
    QAction *logsAction = transferMenu->addAction("Logs");
    connect(logsAction, &QAction::triggered, this, [this]() { LogsDialog(this).exec(); });

    QMenu *helpMenu = menuBar()->addMenu("Help");
    helpMenu->addAction("About");

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);

    m_loginBar = new LoginBarWidget(this);
    layout->addWidget(m_loginBar);
    connect(m_loginBar, &LoginBarWidget::connectRequested, this, &MainWindow::onConnectRequested);
    connect(m_loginBar, &LoginBarWidget::disconnectRequested, this,
            &MainWindow::onDisconnectRequested);

    auto *browserSplitter = new QSplitter(Qt::Horizontal, this);
    m_localBrowser = new LocalBrowserWidget(this);
    m_remoteBrowser = new RemoteBrowserWidget(this);
    browserSplitter->addWidget(m_localBrowser);
    browserSplitter->addWidget(m_remoteBrowser);
    browserSplitter->setSizes({700, 700});

    connect(m_localBrowser, &LocalBrowserWidget::statusMessage, this, &MainWindow::onStatusMessage);
    connect(m_remoteBrowser, &RemoteBrowserWidget::statusMessage, this, &MainWindow::onStatusMessage);
    connect(m_remoteBrowser, &RemoteBrowserWidget::uploadRequested, this,
            &MainWindow::onUploadRequested);
    connect(m_remoteBrowser, &RemoteBrowserWidget::downloadRequested, this,
            &MainWindow::onDownloadRequested);

    auto *mainSplitter = new QSplitter(Qt::Vertical, this);
    mainSplitter->addWidget(browserSplitter);

    m_transferTable = new QTableWidget(0, 3, this);
    m_transferTable->setHorizontalHeaderLabels({"File", "Direction", "Status"});
    m_transferTable->horizontalHeader()->setStretchLastSection(true);
    m_transferTable->verticalHeader()->setVisible(false);
    m_transferTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // Same grid-removal fix as the browser panes (see DirectoryBrowserWidget) - plain
    // setShowGrid(false) alone doesn't suppress the native per-item border Windows styles
    // still paint. Header is untouched - only QTableWidget/::item are targeted.
    m_transferTable->setShowGrid(false);
    m_transferTable->setStyleSheet(
        "QTableWidget { gridline-color: transparent; } QTableWidget::item { padding: 1px; border: none; }");
    m_transferTable->verticalHeader()->setDefaultSectionSize(m_transferTable->fontMetrics().height() + 6);
    mainSplitter->addWidget(m_transferTable);
    mainSplitter->setSizes({780, 120});

    layout->addWidget(mainSplitter);
    setCentralWidget(central);

    m_transferManager = new TransferManager(this);
    connect(m_transferManager, &TransferManager::itemAdded, this, &MainWindow::onTransferItemAdded);
    connect(m_transferManager, &TransferManager::itemProgress, this,
            &MainWindow::onTransferItemProgress);
    connect(m_transferManager, &TransferManager::itemStatus, this, &MainWindow::onTransferItemStatus);
    connect(m_transferManager, &TransferManager::transferFinished, this,
            &MainWindow::onTransferFinished);
}

void MainWindow::onConnectRequested(const QString &host, int port, const QString &username,
                                     const QString &password, const QString &keyFilePath) {
    RemoteProtocol protocol = port == 22 ? RemoteProtocol::Sftp : RemoteProtocol::Ftp;
    std::unique_ptr<IRemoteClient> client =
        protocol == RemoteProtocol::Sftp ? std::unique_ptr<IRemoteClient>(new Sftp2Client())
                                          : std::unique_ptr<IRemoteClient>(new CurlFtpClient());

    ConnectParams params;
    params.host = host;
    params.port = port;
    params.username = username;
    params.password = password; // passphrase, when keyFilePath is set - see ConnectParams
    params.privateKeyPath = keyFilePath;

    // Only ever invoked for a certificate CertificateTrustStore hasn't already seen
    // trusted for this host - shows a modal dialog, safe here since connectTo() always
    // runs synchronously on the GUI thread for this call site (unlike TransferManager's
    // worker-thread clone() calls, which never pass a callback at all - see
    // CertificateTrustCallback's own comment).
    CertificateTrustCallback trustCallback = [this, host](const CertificateInfo &cert) {
        CertificateTrustDialog dialog(host, cert, this);
        return dialog.exec() == QDialog::Accepted;
    };

    QString error;
    if (!client->connectTo(params, error, trustCallback)) {
        QString hint;
        if (error.contains("time", Qt::CaseInsensitive))
            hint = QString(" This often means %1 isn't actually what this host/port combination "
                            "speaks - try switching to %2 instead.")
                       .arg(protocol == RemoteProtocol::Sftp ? "SFTP" : "FTP",
                            protocol == RemoteProtocol::Sftp ? "FTP" : "SFTP");
        m_loginBar->showError(error + hint);

        ConnectionLogStore::append({QDateTime::currentDateTime(), protocol, host, port, username,
                                     false, error});
        return;
    }

    ConnectionLogStore::append(
        {QDateTime::currentDateTime(), protocol, host, port, username, true, "Connected."});

    m_client = std::move(client);
    m_remoteBrowser->setClient(m_client.get());
    m_transferManager->setClient(m_client.get());
    m_loginBar->setConnected(true);
    m_loginBar->setSecure(m_client->isSecure(), protocol);
    statusBar()->showMessage("Connected to " + host + ".", 5000);

    // Every successful connection is auto-saved as a Book Mark if it's new - no more
    // "Save" checkbox. An already-saved site that connected with exactly the same
    // credentials is left untouched entirely (no re-encryption churn, no reordering in
    // the Quick Connect dropdown); one that connected with something different (e.g. a
    // changed password) is updated in place, preserving whatever alias it already had.
    SavedLogin existing;
    bool alreadySaved = CredentialStore::findMatching(protocol, host, port, username, existing);
    AuthMethod authMethod = keyFilePath.isEmpty() ? AuthMethod::Password : AuthMethod::PublicKey;
    bool identical = alreadySaved && existing.password == password &&
                      existing.authMethod == authMethod && existing.keyFilePath == keyFilePath;

    if (!identical) {
        SavedLogin login;
        login.protocol = protocol;
        login.host = host;
        login.port = port;
        login.username = username;
        login.password = password;
        login.authMethod = authMethod;
        login.keyFilePath = keyFilePath;
        login.alias = alreadySaved ? existing.alias : QString();
        CredentialStore::saveOrUpdate(login);
        m_loginBar->populateSavedLogins();
    }
}

void MainWindow::onDisconnectRequested() {
    m_remoteBrowser->setClient(nullptr);
    m_transferManager->setClient(nullptr);
    if (m_client)
        m_client->disconnectFrom();
    m_client.reset();
    m_loginBar->setConnected(false);
    m_loginBar->setSecure(false, RemoteProtocol::Ftp); // protocol is irrelevant when hiding
    statusBar()->showMessage("Disconnected.", 5000);
}

void MainWindow::onUploadRequested(const QStringList &localPaths, const QString &remoteDir) {
    for (const QString &path : localPaths)
        m_transferManager->enqueueUpload(path, remoteDir);
}

void MainWindow::onDownloadRequested(const QString &remotePath, const QString &fileName) {
    QString localPath = m_localBrowser->currentPath() + '/' + fileName;
    m_transferManager->enqueueDownload(remotePath, localPath);
}

void MainWindow::onStatusMessage(const QString &text, bool isError) {
    statusBar()->showMessage(text, isError ? 8000 : 4000);
}

void MainWindow::onTransferItemAdded(qint64 id, const QString &fileName, const QString &direction) {
    int row = m_transferTable->rowCount();
    m_transferTable->insertRow(row);
    m_transferTable->setItem(row, 0, new QTableWidgetItem(fileName));
    m_transferTable->setItem(row, 1, new QTableWidgetItem(direction));

    auto *progressBar = new QProgressBar(m_transferTable);
    progressBar->setRange(0, 100);
    progressBar->setValue(0);
    m_transferTable->setCellWidget(row, 2, progressBar);

    m_transferRowById[id] = row;
}

void MainWindow::onTransferItemProgress(qint64 id, qint64 transferred, qint64 total) {
    if (!m_transferRowById.contains(id))
        return;
    int row = m_transferRowById[id];
    auto *progressBar = qobject_cast<QProgressBar *>(m_transferTable->cellWidget(row, 2));
    if (progressBar && total > 0)
        progressBar->setValue((int)((transferred * 100) / total));
}

void MainWindow::onTransferItemStatus(qint64 id, const QString &status) {
    if (!m_transferRowById.contains(id))
        return;
    int row = m_transferRowById[id];
    // Status text replaces the progress bar in the third column once a file finishes, so
    // "Done"/"Error: ..." is readable instead of staying hidden behind a 100% bar.
    if (status == "Done" || status.startsWith("Error")) {
        m_transferTable->removeCellWidget(row, 2);
        m_transferTable->setItem(row, 2, new QTableWidgetItem(status));
    }
}

void MainWindow::onTransferFinished() {
    m_remoteBrowser->refresh();
    m_localBrowser->refresh();
}
