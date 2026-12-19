#pragma once

#include "RemoteClient.h"

#include <QMap>
#include <QWidget>

#include <memory>

class LocalBrowserWidget;
class LoginBarWidget;
class QLabel;
class QPushButton;
class QTableWidget;
class RemoteBrowserWidget;
class TransferManager;

// One independent FTP/SFTP connection - its own login bar, local+remote browser pair, and
// transfer queue/table. MainWindow hosts several of these side by side as tabs so the user
// can be connected to multiple servers at once; this is almost exactly what used to be
// MainWindow's own central widget and connect/transfer handling before tabs existed, just
// pulled out into its own reusable unit.
class SessionWidget : public QWidget {
    Q_OBJECT
public:
    explicit SessionWidget(QWidget *parent = nullptr);

    // Re-reads CredentialStore into this session's own Quick Connect dropdown - called on
    // every open tab after Servers/Book Marks edits the saved-login list, since each tab
    // keeps an independent copy rather than sharing one LoginBarWidget.
    void refreshSavedLogins();

    // Identity of the currently connected server, if any - File > Servers uses these to
    // pre-fill Default Path with wherever this session is actually browsing right now,
    // when its selected saved site matches what's live here.
    bool isConnected() const { return m_client != nullptr; }
    RemoteProtocol connectedProtocol() const { return m_connectedProtocol; }
    QString connectedHost() const { return m_connectedHost; }
    int connectedPort() const { return m_connectedPort; }
    QString connectedUsername() const { return m_connectedUsername; }
    QString currentRemotePath() const;

signals:
    void statusMessage(const QString &text, bool isError);
    // Emitted on connect/disconnect so MainWindow can keep this session's tab label
    // showing something more useful than "Session N" once it's actually connected to a
    // host.
    void labelChanged(const QString &label);

private slots:
    void onConnectRequested(const QString &host, int port, const QString &username,
                             const QString &password, const QString &keyFilePath);
    void onDisconnectRequested();
    void onUploadRequested(const QStringList &localPaths, const QString &remoteDir);
    void onDownloadRequested(const QString &remotePath, const QString &fileName);
    void onLocalFileActivatedForUpload(const QString &localPath);
    void onRemoteFilesDroppedForDownload(const QStringList &remotePaths);

    void onTransferItemAdded(qint64 id, const QString &fileName, const QString &direction);
    void onTransferItemProgress(qint64 id, qint64 transferred, qint64 total);
    void onTransferItemStatus(qint64 id, const QString &status);
    void onTransferItemRemoved(qint64 id);
    void onBatchReset();
    void onTransferFinished();
    void onAllUploadsFinished(int succeeded, int failed);
    void onAllDownloadsFinished(int succeeded, int failed);

    void onPauseClicked();
    void onResumeClicked();
    void onStopClicked();
    void onRetryFailedClicked();
    void updateTransferButtons();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // File/Status are percentages of the transfer table's own width, recomputed on every
    // resize rather than set once - a fixed pixel width would stop matching those
    // percentages the moment the window/splitter is resized. Direction is deliberately
    // left alone here (not touched at all) - its width is whatever it already is.
    void updateTransferColumnWidths();
    // Rebuilds row's progress-bar cell widget if it isn't already showing one - needed
    // because Retry Failed moves a row back from a terminal "Error: ..." text item to
    // "Pending", which must look exactly like a freshly-added row again, bar included.
    void ensureProgressBarCell(int row);
    void updateSessionTallyLabel();

    LoginBarWidget *m_loginBar;
    LocalBrowserWidget *m_localBrowser;
    RemoteBrowserWidget *m_remoteBrowser;
    TransferManager *m_transferManager;
    QTableWidget *m_transferTable;
    QLabel *m_sessionTallyLabel;
    QPushButton *m_pauseButton;
    QPushButton *m_resumeButton;
    QPushButton *m_stopButton;
    QPushButton *m_retryFailedButton;

    std::unique_ptr<IRemoteClient> m_client;
    QMap<qint64, int> m_transferRowById;

    RemoteProtocol m_connectedProtocol = RemoteProtocol::Ftp;
    QString m_connectedHost;
    int m_connectedPort = 0;
    QString m_connectedUsername;
};
