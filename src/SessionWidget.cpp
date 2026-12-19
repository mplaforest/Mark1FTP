#include "SessionWidget.h"

#include "CertificateTrustDialog.h"
#include "ConnectionLogStore.h"
#include "CredentialStore.h"
#include "CurlFtpClient.h"
#include "LocalBrowserWidget.h"
#include "LoginBarWidget.h"
#include "RemoteBrowserWidget.h"
#include "Sftp2Client.h"
#include "TransferConflictDialog.h"
#include "TransferManager.h"

#include <QDateTime>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

SessionWidget::SessionWidget(QWidget *parent) : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_loginBar = new LoginBarWidget(this);
    layout->addWidget(m_loginBar);
    connect(m_loginBar, &LoginBarWidget::connectRequested, this, &SessionWidget::onConnectRequested);
    connect(m_loginBar, &LoginBarWidget::disconnectRequested, this,
            &SessionWidget::onDisconnectRequested);

    // Visually separates the login fields from the file navigation below, per explicit
    // request - a plain QFrame line rather than a styled border so it follows whatever
    // palette (Light/Dark) is active automatically.
    auto *separator = new QFrame(this);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Sunken);
    layout->addWidget(separator);

    auto *browserSplitter = new QSplitter(Qt::Horizontal, this);
    m_localBrowser = new LocalBrowserWidget(this);
    m_remoteBrowser = new RemoteBrowserWidget(this);
    browserSplitter->addWidget(m_localBrowser);
    browserSplitter->addWidget(m_remoteBrowser);
    browserSplitter->setSizes({700, 700});

    connect(m_localBrowser, &LocalBrowserWidget::statusMessage, this, &SessionWidget::statusMessage);
    connect(m_remoteBrowser, &RemoteBrowserWidget::statusMessage, this, &SessionWidget::statusMessage);
    connect(m_remoteBrowser, &RemoteBrowserWidget::uploadRequested, this,
            &SessionWidget::onUploadRequested);
    connect(m_remoteBrowser, &RemoteBrowserWidget::downloadRequested, this,
            &SessionWidget::onDownloadRequested);
    connect(m_localBrowser, &LocalBrowserWidget::fileActivatedForUpload, this,
            &SessionWidget::onLocalFileActivatedForUpload);
    connect(m_localBrowser, &LocalBrowserWidget::remoteDownloadRequested, this,
            &SessionWidget::onRemoteFilesDroppedForDownload);

    auto *mainSplitter = new QSplitter(Qt::Vertical, this);
    mainSplitter->addWidget(browserSplitter);

    auto *transferPane = new QWidget(this);
    auto *transferPaneLayout = new QVBoxLayout(transferPane);
    transferPaneLayout->setContentsMargins(0, 0, 0, 0);

    auto *transferButtonsLayout = new QHBoxLayout();
    m_pauseButton = new QPushButton(QString::fromUtf8("\xE2\x8F\xB8 Pause"), transferPane); // ⏸
    m_resumeButton = new QPushButton(QString::fromUtf8("\xE2\x96\xB6 Resume"), transferPane); // ▶
    m_resumeButton->setStyleSheet("color: green;");
    m_stopButton = new QPushButton(QString::fromUtf8("\xF0\x9F\x9B\x91 Stop"), transferPane); // 🛑
    m_retryFailedButton =
        new QPushButton(QString::fromUtf8("\xF0\x9F\x94\x84 Retry Failed"), transferPane); // 🔄
    for (QPushButton *button : {m_pauseButton, m_resumeButton, m_stopButton, m_retryFailedButton})
        button->setEnabled(false);
    transferButtonsLayout->addWidget(m_pauseButton);
    transferButtonsLayout->addWidget(m_resumeButton);
    transferButtonsLayout->addWidget(m_stopButton);
    transferButtonsLayout->addWidget(m_retryFailedButton);
    transferButtonsLayout->addStretch();
    transferPaneLayout->addLayout(transferButtonsLayout);

    connect(m_pauseButton, &QPushButton::clicked, this, &SessionWidget::onPauseClicked);
    connect(m_resumeButton, &QPushButton::clicked, this, &SessionWidget::onResumeClicked);
    connect(m_stopButton, &QPushButton::clicked, this, &SessionWidget::onStopClicked);
    connect(m_retryFailedButton, &QPushButton::clicked, this, &SessionWidget::onRetryFailedClicked);

    m_transferTable = new QTableWidget(0, 3, this);
    m_transferTable->setHorizontalHeaderLabels({"File", "Direction", "Status"});
    // Explicit File/Status percentages (see updateTransferColumnWidths) replace the old
    // stretch-last-section behavior, which used to let Status consume 100% of whatever
    // space was left - the whole point here is for it to stop well short of that.
    m_transferTable->horizontalHeader()->setStretchLastSection(false);
    m_transferTable->verticalHeader()->setVisible(false);
    m_transferTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // Same grid-removal fix as the browser panes (see DirectoryBrowserWidget) - plain
    // setShowGrid(false) alone doesn't suppress the native per-item border Windows styles
    // still paint. Header is untouched - only QTableWidget/::item are targeted.
    m_transferTable->setShowGrid(false);
    m_transferTable->setStyleSheet(
        "QTableWidget { gridline-color: transparent; } QTableWidget::item { padding: 1px; border: none; }");
    m_transferTable->verticalHeader()->setDefaultSectionSize(m_transferTable->fontMetrics().height() + 6);
    m_transferTable->installEventFilter(this);
    transferPaneLayout->addWidget(m_transferTable);

    m_sessionTallyLabel = new QLabel(transferPane);
    m_sessionTallyLabel->setStyleSheet("color: gray;");
    transferPaneLayout->addWidget(m_sessionTallyLabel);

    mainSplitter->addWidget(transferPane);
    mainSplitter->setSizes({780, 120});

    layout->addWidget(mainSplitter);

    m_transferManager = new TransferManager(this);
    connect(m_transferManager, &TransferManager::itemAdded, this, &SessionWidget::onTransferItemAdded);
    connect(m_transferManager, &TransferManager::itemProgress, this,
            &SessionWidget::onTransferItemProgress);
    connect(m_transferManager, &TransferManager::itemStatus, this, &SessionWidget::onTransferItemStatus);
    connect(m_transferManager, &TransferManager::itemRemoved, this,
            &SessionWidget::onTransferItemRemoved);
    connect(m_transferManager, &TransferManager::batchReset, this, &SessionWidget::onBatchReset);
    connect(m_transferManager, &TransferManager::transferFinished, this,
            &SessionWidget::onTransferFinished);
    connect(m_transferManager, &TransferManager::allUploadsFinished, this,
            &SessionWidget::onAllUploadsFinished);
    connect(m_transferManager, &TransferManager::allDownloadsFinished, this,
            &SessionWidget::onAllDownloadsFinished);
    connect(m_transferManager, &TransferManager::queueStateChanged, this,
            &SessionWidget::updateTransferButtons);

    // Shows a real Qt dialog, so must run on the GUI thread - TransferManager marshals the
    // call here via QMetaObject::invokeMethod(..., Qt::BlockingQueuedConnection) from
    // whichever worker thread needs the answer (see decideConflictChoice's own comment).
    m_transferManager->conflictPrompt = [this](const QString &fileName) {
        TransferConflictDialog dialog(fileName, this);
        dialog.exec();
        return dialog.result();
    };

    updateSessionTallyLabel();
}

bool SessionWidget::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_transferTable && event->type() == QEvent::Resize) {
        // Deferred rather than called directly - an event filter runs BEFORE the target's
        // own event handling, which for a resize means QAbstractScrollArea hasn't resized
        // the actual viewport child widget yet at this point - viewport()->width() would
        // still report the PREVIOUS size. Queuing this for the next event-loop iteration
        // lets that internal layout finish first.
        QMetaObject::invokeMethod(this, &SessionWidget::updateTransferColumnWidths,
                                   Qt::QueuedConnection);
    }
    return QWidget::eventFilter(watched, event);
}

void SessionWidget::updateTransferColumnWidths() {
    int w = m_transferTable->viewport()->width();
    if (w <= 0)
        return;
    m_transferTable->setColumnWidth(0, (int)(w * 0.40)); // File
    m_transferTable->setColumnWidth(2, (int)(w * 0.20)); // Status - the rest of the width
                                                          // (Direction's own, untouched,
                                                          // width plus whatever remains)
                                                          // is left as blank trailing space
                                                          // rather than stretched to fill.
}

void SessionWidget::refreshSavedLogins() {
    m_loginBar->populateSavedLogins();
}

QString SessionWidget::currentRemotePath() const {
    return m_remoteBrowser->currentPath();
}

void SessionWidget::onConnectRequested(const QString &host, int port, const QString &username,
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

    // Looked up once, up front, so both the initial-navigation and auto-save steps below
    // use the same snapshot rather than querying CredentialStore twice.
    SavedLogin existing;
    bool alreadySaved = CredentialStore::findMatching(protocol, host, port, username, existing);

    m_connectedProtocol = protocol;
    m_connectedHost = host;
    m_connectedPort = port;
    m_connectedUsername = username;

    m_client = std::move(client);
    m_remoteBrowser->setClient(m_client.get());
    // setClient() above already navigated to "/" - re-navigating to a configured Default
    // Path (File > Servers) overrides that with one extra listing, which is cheap and
    // keeps RemoteBrowserWidget's own public API/initialPath() untouched. A path that no
    // longer exists on the server surfaces its own clear error rather than silently
    // falling back to root.
    if (alreadySaved && !existing.defaultPath.isEmpty())
        m_remoteBrowser->navigateTo(existing.defaultPath);
    m_transferManager->setClient(m_client.get());
    // A fresh connection is a fresh FTP/SFTP session - the cumulative tally at the bottom
    // of the transfer pane starts over, rather than carrying a total across unrelated sites.
    m_transferManager->resetSessionTally();
    updateSessionTallyLabel();
    m_loginBar->setConnected(true);
    m_loginBar->setSecure(m_client->isSecure(), protocol);
    emit statusMessage("Connected to " + host + ".", false);
    emit labelChanged(host);

    // Every successful connection is auto-saved as a Book Mark if it's new - no more
    // "Save" checkbox. An already-saved site that connected with exactly the same
    // credentials is left untouched entirely (no re-encryption churn, no reordering in
    // the Quick Connect dropdown); one that connected with something different (e.g. a
    // changed password) is updated in place, preserving whatever alias/default path it
    // already had.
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
        login.defaultPath = alreadySaved ? existing.defaultPath : QString();
        CredentialStore::saveOrUpdate(login);
        m_loginBar->populateSavedLogins();
    }
}

void SessionWidget::onDisconnectRequested() {
    m_transferManager->stop();
    updateTransferButtons();
    m_remoteBrowser->setClient(nullptr);
    m_transferManager->setClient(nullptr);
    if (m_client)
        m_client->disconnectFrom();
    m_client.reset();
    m_connectedHost.clear();
    m_connectedPort = 0;
    m_connectedUsername.clear();
    m_loginBar->setConnected(false);
    m_loginBar->setSecure(false, RemoteProtocol::Ftp); // protocol is irrelevant when hiding
    emit statusMessage("Disconnected.", false);
    emit labelChanged(QString());
}

void SessionWidget::onUploadRequested(const QStringList &localPaths, const QString &remoteDir) {
    for (const QString &path : localPaths)
        m_transferManager->enqueueUpload(path, remoteDir);
}

void SessionWidget::onDownloadRequested(const QString &remotePath, const QString &fileName) {
    // Downloading while the local pane is showing "This PC" itself (not a real folder)
    // would otherwise silently combine into a bogus path (the literal sentinel string plus
    // a filename) and fail with a confusing "could not create local file" error - caught
    // here instead with a clear explanation of what to do.
    if (!m_localBrowser->isAtRealPath()) {
        emit statusMessage("Navigate to a real folder in the local pane before downloading.", true);
        return;
    }
    QString localPath = m_localBrowser->currentPath() + '/' + fileName;
    m_transferManager->enqueueDownload(remotePath, localPath);
}

void SessionWidget::onLocalFileActivatedForUpload(const QString &localPath) {
    // Double-clicking a local file has no equivalent of acceptsFileDrops() gating it on
    // "already connected" the way drag-drop upload does - checked explicitly here instead.
    if (!m_client) {
        emit statusMessage("Connect to a server before uploading.", true);
        return;
    }
    onUploadRequested({localPath}, m_remoteBrowser->currentPath());
}

void SessionWidget::onRemoteFilesDroppedForDownload(const QStringList &remotePaths) {
    // Reuses onDownloadRequested's own "This PC" guard and path-building for each file,
    // rather than duplicating that logic here for a multi-file drop.
    for (const QString &remotePath : remotePaths)
        onDownloadRequested(remotePath, remotePath.section('/', -1));
}

void SessionWidget::onTransferItemAdded(qint64 id, const QString &fileName, const QString &direction) {
    int row = m_transferTable->rowCount();
    m_transferTable->insertRow(row);
    m_transferTable->setItem(row, 0, new QTableWidgetItem(fileName));
    m_transferTable->setItem(row, 1, new QTableWidgetItem(direction));
    ensureProgressBarCell(row);

    m_transferRowById[id] = row;
}

void SessionWidget::ensureProgressBarCell(int row) {
    QWidget *existing = m_transferTable->cellWidget(row, 2);
    if (existing && existing->findChild<QProgressBar *>())
        return;

    // A cell widget set via setCellWidget is normally stretched to fill the entire row
    // height - wrapping the bar in a plain container with a centering layout is what
    // actually lets it render at its own requested (much shorter) height instead.
    auto *progressBar = new QProgressBar();
    progressBar->setRange(0, 100);
    progressBar->setValue(0);
    progressBar->setFixedHeight(qMax(1, m_transferTable->fontMetrics().height() / 2));

    auto *container = new QWidget(m_transferTable);
    auto *containerLayout = new QHBoxLayout(container);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->addWidget(progressBar, 0, Qt::AlignVCenter);
    m_transferTable->setCellWidget(row, 2, container);
}

void SessionWidget::onTransferItemProgress(qint64 id, qint64 transferred, qint64 total) {
    if (!m_transferRowById.contains(id))
        return;
    int row = m_transferRowById[id];
    // cellWidget(row, 2) is the centering container added in onTransferItemAdded, not the
    // QProgressBar itself - look it up as a child instead.
    QWidget *container = m_transferTable->cellWidget(row, 2);
    auto *progressBar = container ? container->findChild<QProgressBar *>() : nullptr;
    if (progressBar && total > 0)
        progressBar->setValue((int)((transferred * 100) / total));
}

void SessionWidget::onTransferItemStatus(qint64 id, const QString &status) {
    if (!m_transferRowById.contains(id))
        return;
    int row = m_transferRowById[id];
    // Status text replaces the progress bar in the third column once a file reaches a
    // terminal state, so "Done"/"Error: ..."/"Canceled" is readable instead of staying
    // hidden behind a 100% (or abandoned) bar.
    if (status == "Done" || status == "Canceled" || status == "Skipped" || status.startsWith("Error")) {
        m_transferTable->removeCellWidget(row, 2);
        m_transferTable->setItem(row, 2, new QTableWidgetItem(status));
    } else {
        // Pending/Uploading/Downloading/Paused all want the live progress bar visible -
        // Retry Failed moves a row from a terminal "Error: ..." text item back to
        // "Pending", which needs the bar rebuilt since it was removed above when the item
        // first failed. takeItem (rather than setItem(row, col, nullptr), whose null
        // handling isn't a reliable way to clear a cell) removes any leftover text item
        // first so it doesn't sit underneath/behind the restored bar.
        delete m_transferTable->takeItem(row, 2);
        ensureProgressBarCell(row);
    }
    if (status.startsWith("Error"))
        updateSessionTallyLabel();
}

void SessionWidget::onTransferItemRemoved(qint64 id) {
    if (!m_transferRowById.contains(id))
        return;
    int removedRow = m_transferRowById.take(id);
    m_transferTable->removeRow(removedRow);
    // Every other cached row index past the one just removed shifted up by one - fix them
    // all up now rather than ever looking one up stale later.
    for (auto it = m_transferRowById.begin(); it != m_transferRowById.end(); ++it) {
        if (it.value() > removedRow)
            --it.value();
    }
    updateSessionTallyLabel();
}

void SessionWidget::onBatchReset() {
    m_transferTable->setRowCount(0);
    m_transferRowById.clear();
}

// Cumulative across the whole connected session (see TransferManager::sessionUploadedCount
// etc. - NOT reset by a fresh batch clearing the transfer table), shown as a persistent
// line at the bottom of the transfer pane so the user can see a running total without it
// ever being cleared alongside file rows.
void SessionWidget::updateSessionTallyLabel() {
    int upOk = m_transferManager->sessionUploadedCount();
    int upFailed = m_transferManager->sessionUploadFailedCount();
    int downOk = m_transferManager->sessionDownloadedCount();
    int downFailed = m_transferManager->sessionDownloadFailedCount();
    int totalFailed = upFailed + downFailed;

    QString text = QString("Session total: %1 uploaded, %2 downloaded.").arg(upOk).arg(downOk);
    if (totalFailed > 0)
        text += QString(" %1 failed.").arg(totalFailed);
    m_sessionTallyLabel->setText(text);
}

void SessionWidget::onTransferFinished() {
    m_remoteBrowser->refresh();
    m_localBrowser->refresh();
}

// Both fire once per BATCH (TransferManager only emits once every transfer of that kind
// that was pending at some point has finished), not once per file - a popup after every
// single file in a multi-file drop/batch would be obnoxious. Uses this session's own
// widget as the dialog parent so it's clearly tied to the tab it belongs to, same as every
// other QMessageBox in this app.
void SessionWidget::onAllUploadsFinished(int succeeded, int failed) {
    QMessageBox::information(this, "Transfer Complete", "The upload is complete.");
    Q_UNUSED(succeeded);
    Q_UNUSED(failed);
}

void SessionWidget::onAllDownloadsFinished(int succeeded, int failed) {
    QMessageBox::information(this, "Transfer Complete", "The download is complete.");
    Q_UNUSED(succeeded);
    Q_UNUSED(failed);
}

void SessionWidget::onPauseClicked() {
    m_transferManager->pause();
}

void SessionWidget::onResumeClicked() {
    m_transferManager->resume();
}

void SessionWidget::onStopClicked() {
    m_transferManager->stop();
}

void SessionWidget::onRetryFailedClicked() {
    m_transferManager->retryFailed();
}

void SessionWidget::updateTransferButtons() {
    bool paused = m_transferManager->isPaused();
    bool hasWork = m_transferManager->hasOutstandingWork();
    m_pauseButton->setEnabled(hasWork && !paused);
    m_resumeButton->setEnabled(hasWork && paused);
    m_stopButton->setEnabled(hasWork);
    m_retryFailedButton->setEnabled(m_transferManager->hasFailedTasks());
}
