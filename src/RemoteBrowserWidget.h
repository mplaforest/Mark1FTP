#pragma once

#include "DirectoryBrowserWidget.h"
#include "RemoteClient.h"
#include "RemoteEntryModel.h"

// Remote FTP/SFTP browser pane - drop target for uploads (drag from the local pane),
// "Download..." context-menu action for the reverse direction (single files only -
// dragging/recursively uploading or downloading whole folders is out of scope for now).
class RemoteBrowserWidget : public DirectoryBrowserWidget {
    Q_OBJECT
public:
    explicit RemoteBrowserWidget(QWidget *parent = nullptr);

    // Not owned - MainWindow owns the connected IRemoteClient and keeps it alive at least
    // as long as this widget is showing it. Pass nullptr on disconnect (clears the
    // listing and breadcrumb rather than leaving the last-connected directory showing).
    void setClient(IRemoteClient *client);
    void clearView();
    bool isConnected() const { return m_client != nullptr; }

    bool acceptsFileDrops() const override { return m_client != nullptr; }

signals:
    void uploadRequested(const QStringList &localPaths, const QString &remoteDir);
    void downloadRequested(const QString &remotePath, const QString &fileName);

protected:
    bool doListEntries(const QString &path, QString &error) override;
    bool doCreateFolder(const QString &path, QString &error) override;
    bool doRename(const QString &path, const QString &newName, QString &error) override;
    bool doDelete(const QString &path, bool isDirectory, QString &error) override;
    QString initialPath() const override { return "/"; }
    void handleDroppedLocalFiles(const QStringList &paths) override;
    // Double-clicking a remote file downloads it, same as the right-click Download action -
    // reuses the same downloadRequested signal, so SessionWidget only has one handler.
    void onFileActivated(const QString &path) override;
    void populateExtraContextMenuActions(QMenu &menu, const QModelIndex &index,
                                          bool hasSelection) override;

private:
    IRemoteClient *m_client = nullptr;
    RemoteEntryModel *m_model;
};
