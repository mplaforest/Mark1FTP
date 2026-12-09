#pragma once

#include "RemoteClient.h"

#include <QMainWindow>
#include <QMap>

#include <memory>

class LocalBrowserWidget;
class LoginBarWidget;
class QProgressBar;
class QTableWidget;
class RemoteBrowserWidget;
class TransferManager;

// Mark 1 FTP's main window - the FTP feature set lifted out of ExifBatchEditor into its
// own cross-platform app: a login bar, a local file browser, a remote FTP/SFTP browser,
// and a transfer-progress list, with drag-from-local-to-remote upload and a
// Download... context menu action for the reverse direction.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void onConnectRequested(const QString &host, int port, const QString &username,
                             const QString &password, const QString &keyFilePath, bool remember);
    void onDisconnectRequested();
    void onUploadRequested(const QStringList &localPaths, const QString &remoteDir);
    void onDownloadRequested(const QString &remotePath, const QString &fileName);
    void onStatusMessage(const QString &text, bool isError);

    void onTransferItemAdded(qint64 id, const QString &fileName, const QString &direction);
    void onTransferItemProgress(qint64 id, qint64 transferred, qint64 total);
    void onTransferItemStatus(qint64 id, const QString &status);
    void onTransferFinished();

private:
    LoginBarWidget *m_loginBar;
    LocalBrowserWidget *m_localBrowser;
    RemoteBrowserWidget *m_remoteBrowser;
    TransferManager *m_transferManager;
    QTableWidget *m_transferTable;

    std::unique_ptr<IRemoteClient> m_client;
    QMap<qint64, int> m_transferRowById;
};
